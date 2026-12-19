#include "Json.h"
#include <new>
#include <stdio.h>
#ifdef ARDUINO_ARCH_ESP32
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#endif
namespace Nostr {
namespace detail {
bool utf8(const char *str, size_t n) {
    const uint8_t *p = reinterpret_cast<const uint8_t *>(str);
    for (size_t i = 0; i < n;) {
        uint8_t c = p[i++];
        if (!c)
            return false;
        if (c < 128)
            continue;
        if (c < 194 || c > 244)
            return false;
        size_t extra = c < 224 ? 1 : c < 240 ? 2 : 3;
        if (extra > n - i)
            return false;
        if ((c == 224 && p[i] < 160) || (c == 237 && p[i] >= 160) || (c == 240 && p[i] < 144) ||
            (c == 244 && p[i] >= 144))
            return false;
        while (extra--)
            if ((p[i++] & 192) != 128)
                return false;
    }
    return true;
}
void Parser::ws() {
    while (p != end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t'))
        ++p;
}
bool Parser::take(char c) {
    ws();
    if (p == end || *p != c)
        return false;
    ++p;
    return true;
}
bool Parser::done() {
    ws();
    return p == end;
}
int Parser::code() {
    if (end - p < 4)
        return -1;
    int v = 0;
    for (int i = 0; i < 4; ++i) {
        int c = *p++;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c -= 'a' - 10;
        else if (c >= 'A' && c <= 'F')
            c -= 'A' - 10;
        else
            return -1;
        v = 16 * v + c;
    }
    return v;
}
const char *Parser::string() {
    if (!take('"'))
        return nullptr;
    char *begin = p, *out = p;
    while (p < end) {
        unsigned char c = *p++;
        if (c == '"') {
            *out = 0;
            return utf8(begin, out - begin) ? begin : nullptr;
        }
        if (c < 32)
            return nullptr;
        if (c != '\\') {
            *out++ = c;
            continue;
        }
        if (p == end)
            return nullptr;
        char ch = *p++;
        if (ch == 'u') {
            int v = code();
            if (v <= 0)
                return nullptr;
            if (v >= 0xd800 && v < 0xdc00) {
                if (end - p < 6 || *p++ != '\\' || *p++ != 'u')
                    return nullptr;
                int lo = code();
                if (lo < 0xdc00 || lo > 0xdfff)
                    return nullptr;
                v = 65536 + (v - 0xd800) * 1024 + lo - 0xdc00;
            } else if (v >= 0xdc00 && v < 0xe000)
                return nullptr;
            if (v < 128)
                *out++ = v;
            else {
                if (v < 2048)
                    *out++ = 192 | (v >> 6);
                else {
                    if (v < 65536)
                        *out++ = 224 | (v >> 12);
                    else {
                        *out++ = 240 | (v >> 18);
                        *out++ = 128 | ((v >> 12) & 63);
                    }
                    *out++ = 128 | ((v >> 6) & 63);
                }
                *out++ = 128 | (v & 63);
            }
        } else {
            const char *escape = "\"\\/bfnrt";
            const char *match = strchr(escape, ch);
            if (!ch || !match)
                return nullptr;
            *out++ = "\"\\/\b\f\n\r\t"[match - escape];
        }
    }
    return nullptr;
}
bool Parser::number(uint64_t &n) {
    ws();
    if (p == end || *p < '0' || *p > '9')
        return false;
    n = 0;
    if (*p == '0') {
        ++p;
        return true;
    }
    while (p < end && *p >= '0' && *p <= '9') {
        unsigned v = *p++ - '0';
        if (n > (UINT64_MAX - v) / 10)
            return false;
        n = n * 10 + v;
    }
    return true;
}
bool Parser::boolean(bool &v) {
    ws();
    if (end - p >= 4 && !memcmp(p, "true", 4)) {
        p += 4;
        v = true;
        return true;
    }
    if (end - p >= 5 && !memcmp(p, "false", 5)) {
        p += 5;
        v = false;
        return true;
    }
    return false;
}
bool Parser::tags(Fields &f) {
    if (!take('['))
        return false;
    unsigned n = 0, k = 0;
    if (!take(']')) {
        do {
            if (n >= 64 || !take('['))
                return false;
            f.tags[n++] = f.items + k;
            do {
                if (k >= 255 || !(f.items[k++] = string()))
                    return false;
            } while (take(','));
            f.items[k++] = nullptr;
            if (!take(']'))
                return false;
        } while (take(','));
        if (!take(']'))
            return false;
    }
    f.tags[n] = nullptr;
    return true;
}
bool Parser::event(Event &e, Fields &f, bool rumor) {
    if (!take('{'))
        return false;
    unsigned seen = 0;
    do {
        const char *name = string();
        if (!name || !take(':'))
            return false;
        unsigned flag;
        if (!strcmp(name, "id")) {
            flag = 1;
            if (!(e.id = string()))
                return false;
        } else if (!strcmp(name, "pubkey")) {
            flag = 2;
            if (!(e.pubkey = string()))
                return false;
        } else if (!strcmp(name, "created_at")) {
            flag = 4;
            if (!number(e.createdAt) || e.createdAt > 9007199254740991ULL)
                return false;
        } else if (!strcmp(name, "kind")) {
            flag = 8;
            uint64_t v;
            if (!number(v) || v > 65535)
                return false;
            e.kind = v;
        } else if (!strcmp(name, "tags")) {
            flag = 16;
            if (!tags(f))
                return false;
            e.tags = f.tags;
        } else if (!strcmp(name, "content")) {
            flag = 32;
            if (!(e.content = string()))
                return false;
        } else if (!strcmp(name, "sig")) {
            flag = 64;
            if (!(e.sig = string()))
                return false;
        } else
            return false;
        if (seen & flag)
            return false;
        seen |= flag;
    } while (take(','));
    return seen == (rumor ? 63u : 127u) && take('}');
}
struct Hash {
#ifdef ARDUINO_ARCH_ESP32
    mbedtls_md_context_t ctx;
    bool good;
    Hash() {
        mbedtls_md_init(&ctx);
        good = !mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) &&
               !mbedtls_md_starts(&ctx);
    }
    ~Hash() { mbedtls_md_free(&ctx); }
    bool add(const char *p, size_t n) {
        return good && !mbedtls_md_update(&ctx, reinterpret_cast<const uint8_t *>(p), n);
    }
    bool finish(uint8_t *d) { return good && !mbedtls_md_finish(&ctx, d); }
#else
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    bool good = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    ~Hash() { EVP_MD_CTX_free(ctx); }
    bool add(const char *p, size_t n) { return good && EVP_DigestUpdate(ctx, p, n); }
    bool finish(uint8_t *d) { return good && EVP_DigestFinal_ex(ctx, d, nullptr); }
#endif
};
void Writer::append(const char *s, size_t n) {
    if (!ok || n > limit - size) {
        ok = false;
        return;
    }
    if (out)
        memcpy(out + size, s, n);
    if (hash && n && !hash->add(s, n))
        ok = false;
    size += n;
}
void Writer::string(const char *s) {
    if (!s || !utf8(s, strlen(s))) {
        ok = false;
        return;
    }
    raw("\"");
    const char *first = s;
    for (; *s; s++) {
        if (*s != '"' && *s != '\\' && static_cast<unsigned char>(*s) >= 32)
            continue;
        append(first, s - first);
        first = s + 1;
        const char *specials = "\"\\\b\f\n\r\t";
        const char *m = strchr(specials, *s);
        if (m) {
            raw("\\");
            append(&"\"\\bfnrt"[m - specials], 1);
        } else {
            char code[7];
            snprintf(code, sizeof code, "\\u%04x", unsigned(*s));
            raw(code);
        }
    }
    append(first, s - first);
    raw("\"");
}
void Writer::number(uint64_t n) {
    char buf[24];
    snprintf(buf, sizeof buf, "%llu", (unsigned long long)n);
    raw(buf);
}
void Writer::tags(Tags t) {
    raw("[");
    size_t fields = 0;
    if (t)
        for (size_t i = 0; t[i] && ok; ++i) {
            if (i >= 64 || !t[i][0] || ++fields > 256) {
                ok = false;
                break;
            }
            if (i)
                raw(",");
            raw("[");
            for (size_t j = 0; t[i][j] && ok; ++j) {
                if (++fields > 256) {
                    ok = false;
                    break;
                }
                if (j)
                    raw(",");
                string(t[i][j]);
            }
            raw("]");
        }
    raw("]");
}
void Writer::object(const Event &e) {
    raw("{\"id\":");
    string(e.id);
    raw(",\"pubkey\":");
    string(e.pubkey);
    raw(",\"created_at\":");
    number(e.createdAt);
    raw(",\"kind\":");
    number(e.kind);
    raw(",\"tags\":");
    tags(e.tags);
    raw(",\"content\":");
    string(e.content);
    if (e.sig) {
        raw(",\"sig\":");
        string(e.sig);
    }
    raw("}");
}
static bool eventHash(const Event &e, uint8_t *id) {
    Hash hash;
    Writer w(nullptr, 1048576, &hash);
    w.raw("[0,");
    w.string(e.pubkey);
    w.raw(",");
    w.number(e.createdAt);
    w.raw(",");
    w.number(e.kind);
    w.raw(",");
    w.tags(e.tags);
    w.raw(",");
    w.string(e.content);
    w.raw("]");
    return w.ok && hash.finish(id);
}
bool valid(const Event &e, bool rumor) {
    uint8_t id[32], claimed[32], pub[32];
    return decodeHex(e.pubkey, pub, 32) && decodeHex(e.id, claimed, 32) && eventHash(e, id) &&
           !memcmp(id, claimed, 32) && (rumor ? !e.sig : schnorr(e.pubkey, id, e.sig));
}
bool build(const Key &key, uint16_t kind, uint64_t ts, const char *content, Tags tags, Text &out,
           size_t max, bool rumor) {
    if (!content || !*key.publicKey() || ts > 9007199254740991ULL || strlen(content) > max)
        return false;
    Event e;
    e.pubkey = key.publicKey();
    e.createdAt = ts;
    e.kind = kind;
    e.content = content;
    e.tags = tags;
    uint8_t id[32], sig[64];
    char h[65], s[129];
    if (!eventHash(e, id))
        return false;
    hex(id, 32, h);
    e.id = h;
    if (!rumor) {
        if (!key.sign(id, sig))
            return false;
        hex(sig, 64, s);
        e.sig = s;
        if (!schnorr(e.pubkey, id, s))
            return false;
    }
    return write(out, max, [&](Writer &w) { w.object(e); });
}
} // namespace detail
bool Event::hasTag(const char *k, const char *v) const {
    if (tags && k && v)
        for (auto t = tags; *t; ++t)
            if ((*t)[1] && !strcmp((*t)[0], k) && !strcmp((*t)[1], v))
                return true;
    return false;
}
bool signEvent(const Key &key, uint16_t kind, uint64_t ts, const char *content, Tags t, Text &json,
               size_t max) {
    return detail::build(key, kind, ts, content, t, json, max, false);
}
bool verifyEvent(const char *json, size_t n) {
    Text t;
    if (!json || !t.resize(n))
        return false;
    memcpy(t.data(), json, n);
    detail::Fields *f = new (std::nothrow) detail::Fields;
    detail::Parser p(t.data(), n);
    Event e;
    bool ok = f && p.event(e, *f) && p.done() && detail::valid(e);
    delete f;
    return ok;
}
} // namespace Nostr
