#include "Wire.h"
#include <stdio.h>
#include <strings.h>
#include <utility>
#include <ctype.h>

namespace Nostr {
using namespace detail;
bool RelayPool::add(const char *s, bool backup) {
    Endpoint e;
    if (!e.parse(s) || (backup ? b : n) == 3)
        return false;
    for (unsigned i = 0; i < n; ++i)
        if (!strcmp(s, active[i]))
            return false;
    for (unsigned i = 0; i < b; ++i)
        if (!strcmp(s, spare[i]))
            return false;
    strcpy(backup ? spare[b++] : active[n++], s);
    return true;
}
bool RelayPool::primary(const char *s) { return add(s, false); }
bool RelayPool::backup(const char *s) { return add(s, true); }

namespace detail {
bool Endpoint::parse(const char *s) {
    if (!s || strncmp(s, "wss://", 6) || strlen(s) > 192)
        return false;
    for (const char *p = s; *p; p++)
        if (*p < 33 || *p > 126 || *p == '#' || *p == '\\')
            return false;
    const char *h = s + 6;
    size_t n = strcspn(h, ":/?");
    if (!n || n >= sizeof host)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!isalnum(h[i]) && h[i] != '.' && h[i] != '-')
            return false;
    memcpy(host, h, n);
    host[n] = 0;
    h += n;
    port = 443;
    if (*h == ':') {
        unsigned v = 0;
        ++h;
        while (isdigit(*h)) {
            v = 10 * v + *h++ - '0';
            if (v > 65535)
                return false;
        }
        if (!v)
            return false;
        port = v;
    }
    if (*h && *h != '/' && *h != '?')
        return false;
    snprintf(path, sizeof path, "%s%s", *h == '/' ? "" : "/", h);
    return true;
}
bool Pool::init(const Config &c) {
    cap = c.maxMessage;
    count = c.profile == Profile::Psram ? 3 : 1;
    if (cap < 512 || cap > 262144)
        return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!buffers[i].resize(cap, count == 3))
            return false;
        stats.reservedRx += cap;
    }
    return true;
}
int Pool::acquire() {
    for (unsigned i = 0; i < count; i++)
        if (!taken[i]) {
            taken[i] = true;
            return i;
        }
    return -1;
}
void Reader::clear(Pool &pool) {
    if (loan >= 0)
        pool.taken[loan] = false;
    pool.stats.liveRx -= used;
    used = 0;
    loan = -1;
    drop = false;
    fragment = false;
}
void Reader::skip(Pool &pool, Sink &sink, unsigned i, Error e) {
    if (drop)
        return;
    clear(pool);
    drop = true;
    fragment = true;
    if (e == Error::Oversize)
        ++pool.stats.oversize;
    if (e == Error::PoolFull)
        ++pool.stats.exhausted;
    sink.error(i, e);
}
// Consume arbitrary TLS read boundaries. Skipped data is drained to FIN without allocating.
bool Reader::feed(Pool &pool, Sink &sink, unsigned i, uint32_t now, const uint8_t *p, size_t n) {
    while (n) {
        if (have < need) {
            if (!have && !fragment)
                start = now;
            header[have++] = *p++;
            --n;
            if (have == 2) {
                if ((header[0] & 0x70) || (header[1] & 0x80))
                    return false;
                if (header[1] >= 126)
                    need = header[1] == 126 ? 4 : 10;
            }
            if (have < need)
                continue;
            left = need == 2 ? header[1] : 0;
            for (size_t k = 2; k < need; k++)
                left = left * 256 + header[k];
            if ((need == 4 && left < 126) || (need == 10 && (left <= 65535 || header[2] >= 128)))
                return false;
            unsigned op = header[0] & 15;
            if (op >= 8) {
                if (!(header[0] & 128) || left > 125 || op == 8 || op > 10)
                    return false;
                if (op == 9) {
                    // RFC 6455, section 5.5.3. Coalesce unanswered pings, keeping the
                    // newest payload. An in-flight pong already has its own copy.
                    pong = false;
                    controlLen = 0;
                }
            } else {
                if (op > 2 || (!op) != fragment)
                    return false;
                fragment = true;
                if (op == 2)
                    skip(pool, sink, i, Error::Protocol);
                if (left > pool.cap - used)
                    skip(pool, sink, i, Error::Oversize);
                if (!drop && loan < 0 && used + left > sizeof(small) - 1) {
                    loan = pool.acquire();
                    if (loan < 0)
                        skip(pool, sink, i, Error::PoolFull);
                    else
                        memcpy(pool.buffers[loan].data(), small, used);
                }
            }
        }
        unsigned op = header[0] & 15;
        size_t take = left < n ? size_t(left) : n;
        char *buf = loan < 0 ? small : pool.buffers[loan].data();
        if (op == 9) {
            memcpy(control + controlLen, p, take);
            controlLen += take;
        } else if (op < 8 && !drop) {
            memcpy(buf + used, p, take);
            used += take;
            pool.stats.liveRx += take;
            if (pool.stats.liveRx > pool.stats.peakRx)
                pool.stats.peakRx = pool.stats.liveRx;
        }
        p += take;
        n -= take;
        left -= take;
        if (left)
            continue;
        if (op == 9)
            pong = true;
        if (op < 8 && (header[0] & 128)) {
            if (!drop) {
                buf[used] = 0;
                ++pool.stats.messages;
                sink.message(i, buf, used);
            }
            clear(pool);
        }
        have = 0;
        need = 2;
    }
    return true;
}
bool Socket::send(const char *data, size_t size, uint32_t now, uint8_t op) {
    if (!data || busy() || link != Link::Ready || !randomBytes(mask, 4))
        return false;
    size_t k = 0;
    wire[k++] = 0x80 | op;
    if (size < 126)
        wire[k++] = 128 | size;
    else {
        int bytes = size <= 65535 ? 2 : 8;
        wire[k++] = bytes == 2 ? 254 : 255;
        for (int j = bytes - 1; j >= 0; --j)
            wire[k++] = uint64_t(size) >> (j * 8);
    }
    memcpy(wire + k, mask, 4);
    pending = k + 4;
    pos = sent = 0;
    payload = data;
    length = size;
    wrote = now;
    return true;
}
bool Socket::sendOwned(Text &text, uint32_t now) {
    if (!send(text.c_str(), text.size(), now))
        return false;
    owned = std::move(text);
    return true;
}
bool Socket::flush(Transport &t, unsigned i) {
    if (!busy())
        return true;
    if (pos == pending) {
        pending = length - sent;
        if (pending > 512)
            pending = 512;
        for (size_t j = 0; j < pending; ++j)
            wire[j] = payload[sent + j] ^ mask[(sent + j) % 4];
        sent += pending;
        pos = 0;
    }
    int n = t.write(i, wire + pos, pending - pos);
    if (n < 0)
        return false;
    pos += n;
    if (pos == pending && sent == length) {
        payload = nullptr;
        owned.reset();
    }
    return true;
}
static bool handshake(Socket &s) {
    uint8_t rnd[16], hash[20];
    Text key, accept;
    if (!randomBytes(rnd, 16) || !encode64(rnd, 16, key))
        return false;
    char challenge[64], host[140];
    snprintf(challenge, sizeof challenge, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key.c_str());
    if (!digest(challenge, strlen(challenge), hash, true) || !encode64(hash, 20, accept))
        return false;
    strcpy(s.accept, accept.c_str());
    if (s.endpoint.port == 443)
        strcpy(host, s.endpoint.host);
    else
        snprintf(host, sizeof host, "%s:%u", s.endpoint.host, s.endpoint.port);
    const char *fmt = "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: Upgrade\r\nUpgrade: "
                      "websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n";
    int len = snprintf(nullptr, 0, fmt, s.endpoint.path, host, key.c_str());
    if (len < 1 || !s.request.resize(len) || !s.response.resize(2048))
        return false;
    snprintf(s.request.data(), len + 1, fmt, s.endpoint.path, host, key.c_str());
    return true;
}
static bool upgrade(char *s, const char *expected) {
    if (strncmp(s, "HTTP/1.1 101 ", 13))
        return false;
    bool connection = false, websocket = false, accept = false;
    while ((s = strstr(s, "\r\n"))) {
        s += 2;
        if (!*s || *s == '\r')
            break;
        char *end = strstr(s, "\r\n");
        if (!end)
            return false;
        *end = 0;
        char *value = strchr(s, ':');
        if (!value)
            return false;
        *value++ = 0;
        while (*value == ' ' || *value == '\t')
            ++value;
        if (!strcasecmp(s, "Upgrade"))
            websocket = !strcasecmp(value, "websocket");
        if (!strcasecmp(s, "Connection"))
            connection = !strcasecmp(value, "Upgrade");
        if (!strcasecmp(s, "Sec-WebSocket-Extensions") || !strcasecmp(s, "Sec-WebSocket-Protocol"))
            return false;
        if (!strcasecmp(s, "Sec-WebSocket-Accept")) {
            if (accept || strcmp(value, expected))
                return false;
            accept = true;
        }
        *end = '\r';
        s = end;
    }
    return connection && websocket && accept;
}
bool Socket::pump(Transport &t, Pool &pool, Sink &sink, unsigned i, const Config &c) {
    uint32_t now = t.millis();
    if ((link != Link::Ready && now - started >= c.timeoutMs) ||
        ((rx.fragment || rx.have) && now - rx.start >= c.timeoutMs) ||
        (busy() && now - wrote >= c.timeoutMs)) {
        ++pool.stats.timeouts;
        sink.error(i, Error::Timeout);
        return false;
    }
    if (link == Link::Connecting) {
        int rc = t.connect(i, endpoint, c.caCertificate);
        if (rc <= 0)
            return rc == 0;
        if (!handshake(*this))
            return false;
        link = Link::Upgrade;
        offset = 0;
    }
    if (link == Link::Upgrade && request) {
        int rc = t.write(i, reinterpret_cast<const uint8_t *>(request.c_str() + offset),
                         request.size() - offset);
        if (rc < 0)
            return false;
        offset += rc;
        if (offset != request.size())
            return true;
        request.reset();
        offset = 0;
    }
    if (link == Link::Ready) {
        if (!busy() && rx.pong) {
            // Copy the control payload before a later ping can replace it.
            if (!owned.resize(rx.controlLen))
                return false;
            memcpy(owned.data(), rx.control, rx.controlLen);
            if (!send(owned.c_str(), owned.size(), now, 10))
                return false;
            rx.pong = false;
        }
        if (!flush(t, i))
            return false;
    }
    // Drain a bounded burst per turn, including any plaintext already in TLS.
    // A call that would block immediately gives the next relay its turn.
    uint8_t data[1024];
    for (unsigned chunk = 0; chunk < 4; ++chunk) {
        int rc = t.read(i, data, sizeof data);
        if (rc < 0)
            return false;
        if (!rc) {
            if (link == Link::Ready && now - lastRead > 90000)
                return false;
            if (link == Link::Ready && now - lastRead > 45000 && !busy() && now - wrote > 30000)
                return send("", 0, now, 9);
            return true;
        }
        lastRead = now;
        int k = 0;
        while (link == Link::Upgrade && k < rc) {
            if (offset >= response.size() || !data[k])
                return false;
            response.data()[offset++] = data[k++];
            if (offset >= 4 && !memcmp(response.data() + offset - 4, "\r\n\r\n", 4)) {
                response.data()[offset] = 0;
                if (!upgrade(response.data(), accept))
                    return false;
                response.reset();
                readyAt = now;
                link = Link::Ready;
                ++pool.stats.connected;
            }
        }
        if (!rx.feed(pool, sink, i, now, data + k, rc - k))
            return false;
        if (rx.pong || rc < int(sizeof data))
            break;
    }
    return true;
}
void Socket::close(Transport &t, Pool &pool, unsigned i) {
    if (link == Link::Ready)
        --pool.stats.connected;
    if (link != Link::Idle)
        t.close(i);
    link = Link::Idle;
    rx.clear(pool);
    rx.have = 0;
    rx.need = 2;
    rx.pong = false;
    payload = nullptr;
    owned.reset();
    request.reset();
    response.reset();
}
} // namespace detail
} // namespace Nostr
