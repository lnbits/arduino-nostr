#include "State.h"
#include <new>
#include <stdio.h>
#include <new>
namespace Nostr {
namespace detail {
bool History::seen(const char *id) {
    uint8_t key[32];
    if (!decodeHex(id, key, 32))
        return true;
    for (unsigned j = 0; j < count; j++)
        if (!memcmp(ids[j], key, 32))
            return true;
    memcpy(ids[next], key, 32);
    next = (next + 1) % 16;
    if (count < 16)
        ++count;
    return false;
}
bool Sub::matches(const Event &e) const {
    char tag[] = {filter.tag, 0};
    return filter.kind == e.kind && (!*author || !strcmp(author, e.pubkey)) &&
           (!*id || !strcmp(id, e.id)) && (!*value || e.hasTag(tag, value)) &&
           e.createdAt >= filter.since && (!filter.until || e.createdAt <= filter.until);
}
static void subId(Subscription h, char *s) { snprintf(s, 16, "n%u", unsigned(h)); }
bool Sub::request(unsigned i, Text &result) {
    Cursor &c = cursor[i];
    uint64_t since = filter.since;
    unsigned limit = filter.limit;
    if (c.recover && limit) {
        uint64_t overlap = direct ? 172800 : 2;
        if (c.last > overlap && c.last - overlap > since)
            since = c.last - overlap;
        if (filter.recoveryLimit)
            limit = filter.recoveryLimit;
    }
    char name[16], tag[] = {'#', filter.tag, 0};
    subId(handle, name);
    return write(result, 1536, [&](Writer &w) {
        w.raw("[\"REQ\",");
        w.string(name);
        w.raw(",{\"kinds\":[");
        w.number(filter.kind);
        w.raw("]");
        if (*author) {
            w.raw(",\"authors\":[");
            w.string(author);
            w.raw("]");
        }
        if (*id) {
            w.raw(",\"ids\":[");
            w.string(id);
            w.raw("]");
        }
        if (*value) {
            w.raw(",");
            w.string(tag);
            w.raw(":[");
            w.string(value);
            w.raw("]");
        }
        if (since) {
            w.raw(",\"since\":");
            w.number(since);
        }
        if (filter.until) {
            w.raw(",\"until\":");
            w.number(filter.until);
        }
        w.raw(",\"limit\":");
        w.number(limit);
        w.raw("}]");
    });
}
State::~State() {
    if (slots)
        for (unsigned i = 0; i < links(); ++i)
            slots[i].sock.close(t, memory, i);
    if (owns)
        delete &t;
}
bool State::init() {
    if (!pool.count() || pool.count() > capacity() || cfg.timeoutMs < 1000 || cfg.timeoutMs > 120000)
        return false;
    slots.reset(new (std::nothrow) Slot[capacity()]);
    if (!slots || !memory.init(cfg))
        return false;
    for (unsigned i = 0; i < pool.count(); ++i) {
        strcpy(slots[i].url, pool.url(i));
        slots[i].retryAt = t.millis();
    }
    return true;
}
Sub *State::find(Subscription h) {
    if (h)
        for (auto &s : subs)
            if (s.handle == h)
                return &s;
    return nullptr;
}
Subscription State::add(const Filter &f, OnEvent cb, bool direct, bool lookup) {
    uint8_t data[32];
    if ((!cb && !direct && !lookup) || (f.author && !decodeHex(f.author, data, 32)) ||
        (f.id && !decodeHex(f.id, data, 32)) || (f.until && f.until < f.since) ||
        (f.tagValue && (!*f.tagValue || strlen(f.tagValue) > 192 ||
                        !((f.tag >= 'a' && f.tag <= 'z') || (f.tag >= 'A' && f.tag <= 'Z')))))
        return 0;
    for (auto &s : subs)
        if (!s.handle) {
            s = Sub();
            do {
                ++generation;
            } while (!generation || find(generation));
            s.handle = generation;
            s.filter = f;
            s.callback = cb;
            s.direct = direct;
            s.lookup = lookup;
            if (f.author)
                strcpy(s.author, f.author);
            if (f.id)
                strcpy(s.id, f.id);
            if (f.tagValue)
                strcpy(s.value, f.tagValue);
            s.filter.author = s.author;
            s.filter.id = s.id;
            s.filter.tagValue = s.value;
            return s.handle;
        }
    return 0;
}
bool State::remove(Subscription h) {
    Sub *s = find(h);
    if (!s)
        return false;
    for (unsigned i = 0; i < pool.count(); i++)
        if (s->cursor[i].sent) {
            bool queued = false;
            for (auto &id : slots[i].closing)
                if (!id) {
                    id = h;
                    queued = true;
                    break;
                }
            if (!queued)
                slots[i].paused = true; // recycle rather than leak a server subscription
        }
    s->handle = 0;
    return true;
}
void State::error(unsigned i, Error e) {
    if (e == Error::Allocation)
        ++memory.stats.allocationsFailed;
    if (e == Error::InvalidEvent || e == Error::Protocol)
        ++memory.stats.invalid;
    if (e == Error::Oversize || e == Error::PoolFull || e == Error::Allocation) {
        for (auto &s : subs)
            if (s.handle && s.cursor[i].sent)
                s.cursor[i].gap = true;
    }
    if (report)
        report(e, slots[i].url);
}
void State::gap(unsigned i, Cursor &c) {
    if (!c.gap) {
        c.gap = true;
        ++memory.stats.gaps;
        error(i, Error::Gap);
    }
}
void State::resetSubs(unsigned i) {
    for (auto &s : subs)
        if (s.handle) {
            Cursor &c = s.cursor[i];
            if (c.sent) {
                c.ever = true;
                c.recover = true;
            }
            c.sent = c.history = false;
            c.closed = c.waitAuth = false;
        }
}
void State::lose(unsigned i, bool planned) {
    Slot &slot = slots[i];
    const Delivery interrupted = job.interrupted(slot.sock);
    slot.sock.close(t, memory, i);
    resetSubs(i);
    slot.challenge[0] = slot.authId[0] = 0;
    slot.approved = slot.authenticated = false;
    slot.paused = false;
    memset(slot.closing, 0, sizeof slot.closing);
    slot.retryAt = t.millis();
    if (planned)
        return;
    error(i, Error::Disconnected);
    if (job.dest[i].pending && job.dest[i].started)
        outcome(i, interrupted, "disconnected");
    if (slot.temporary) {
        slot.retryAt += 1000;
        return;
    }
    // Only failures of the monitor count against it. Opening and returning an
    // inbox connection are planned transitions, even if the same slot is reused.
    if (slot.failures < 5)
        ++slot.failures;
    for (unsigned j = 0; j < pool.backups(); ++j) {
        const char *b = pool.standby(nextBackup++ % pool.backups());
        bool used = false;
        for (unsigned k = 0; k < pool.count(); k++)
            if (!strcmp(b, slots[k].url) || !strcmp(b, slots[k].restore))
                used = true;
        if (!used) {
            strcpy(slot.url, b);
            if (slot.failures > 1)
                slot.retryAt += 500u << slot.failures;
            return;
        }
    }
    strcpy(slot.url, pool.url(i));
    slot.retryAt += 500u << slot.failures;
}
void State::deliver(unsigned i, Sub &s, const Event &e, size_t bytes) {
    Cursor &c = s.cursor[i];
    if (!s.matches(e)) {
        error(i, Error::InvalidEvent);
        return;
    }
    slots[i].failures = 0;
    if (c.history && c.recover) {
        unsigned limit = s.filter.recoveryLimit ? s.filter.recoveryLimit : s.filter.limit;
        if (++c.received > limit || c.received > 128 || bytes > cfg.maxMessage * 8 - c.bytes) {
            gap(i, c);
            return;
        }
        c.bytes += bytes;
    }
    const char *id = e.id;
    Text plain;
    char author[65], inner[65];
    uint64_t time = 0;
    if (s.direct) {
        if (!key || !Nip17::open(*key, e, plain, author, inner, time)) {
            error(i, Error::InvalidEvent);
            return;
        }
        id = inner;
    }
    // A valid duplicate may advance this relay's cursor but never another relay's.
    if (!c.gap && e.createdAt <= t.unixTime() && e.createdAt > c.last)
        c.last = e.createdAt;
    if (s.filter.deduplicate && s.recent.seen(id)) {
        ++memory.stats.duplicates;
        return;
    }
    if (s.lookup) {
        for (int j = 0; j < 2; j++)
            if (s.handle == dm.query[j])
                dm.inbox[j].consider(e);
        return;
    }
    ++memory.stats.delivered;
    if (s.direct)
        onDirect(author, plain.c_str(), time);
    else
        s.callback(e, slots[i].url);
}
void State::message(unsigned i, char *data, size_t n) {
    Parser p(data, n);
    Slot &slot = slots[i];
    auto malformed = [&]() { error(i, Error::Protocol); };
    const char *cmd, *value;
    if (!p.take('[') || !(cmd = p.string()) || !p.take(',') || !(value = p.string()))
        return malformed();
    auto finish = [&]() { return p.take(']') && p.done(); };
    // NIP-01 permits one trailing string parameter for OK and CLOSED.
    auto finishReason = [&]() { return (!p.take(',') || p.string()) && finish(); };
    if (!strcmp(cmd, "OK")) {
        bool ok;
        const char *reason;
        if (!p.take(',') || !p.boolean(ok) || !p.take(',') || !(reason = p.string()) || !finishReason())
            return malformed();
        if (*slot.authId && !strcmp(value, slot.authId)) {
            slot.authId[0] = 0;
            slot.authenticated = ok;
            if (ok) {
                // Authentication must not replay subscriptions that were already accepted.
                for (auto &s : subs) {
                    Cursor &c = s.cursor[i];
                    if (s.handle && c.waitAuth) {
                        c.sent = c.closed = c.waitAuth = false;
                        c.recover = c.ever || c.last != 0;
                    }
                }
            } else
                error(i, Error::AuthDenied);
        } else if (job.dest[i].pending && job.dest[i].started && !strcmp(value, job.id) &&
                   !strcmp(job.dest[i].url, slot.url) &&
                   (!job.frame || slot.sock.payload != job.frame.c_str())) {
            outcome(i, ok ? Delivery::Accepted : Delivery::Rejected, reason);
        }
        return;
    }
    if (!strcmp(cmd, "NOTICE")) {
        if (!finish())
            return malformed();
        error(i, Error::Notice);
        return;
    }
    if (!strcmp(cmd, "AUTH")) {
        if (!finish() || !*value || strlen(value) > 256)
            return malformed();
        if (!strcmp(value, slot.challenge))
            return;
        strcpy(slot.challenge, value);
        slot.authId[0] = 0;
        slot.authenticated = false;
        slot.approved = permitted(i);
        if (!slot.approved)
            error(i, Error::AuthRequired);
        return;
    }
    Sub *sub = nullptr;
    for (auto &s : subs)
        if (s.handle && s.cursor[i].sent && !s.cursor[i].closed) {
            char name[16];
            subId(s.handle, name);
            if (!strcmp(name, value)) {
                sub = &s;
                break;
            }
        }
    if (!sub)
        return; // delayed traffic after CLOSE
    Cursor &c = sub->cursor[i];
    if (!strcmp(cmd, "EOSE")) {
        if (!finish())
            return malformed();
        slot.failures = 0;
        if (c.recover && c.history) {
            uint32_t ms = t.millis() - c.started;
            if (ms > memory.stats.longestRecoveryMs)
                memory.stats.longestRecoveryMs = ms;
            if (c.received >=
                (sub->filter.recoveryLimit ? sub->filter.recoveryLimit : sub->filter.limit))
                gap(i, c);
        }
        c.history = c.recover = false;
        return;
    }
    if (!strcmp(cmd, "CLOSED")) {
        const char *reason;
        if (!p.take(',') || !(reason = p.string()) || !finishReason())
            return malformed();
        c.history = false;
        c.closed = true;
        c.waitAuth = !strncmp(reason, "auth-required:", 14);
        if (c.waitAuth && (slot.approved || *slot.authId) && permitted(i))
            return;
        gap(i, c);
        error(i, Error::Closed);
        return;
    }
    if (strcmp(cmd, "EVENT") || !p.take(','))
        return malformed();
    Event e;
    if (!p.event(e, fields) || !finish() || !valid(e)) {
        error(i, Error::InvalidEvent);
        return;
    }
    deliver(i, *sub, e, n);
}
void State::service(unsigned i) {
    Slot &slot = slots[i];
    Socket &sock = slot.sock;
    uint32_t now = t.millis();
    if (slot.paused) {
        lose(i);
        return;
    }
    if (sock.link == Link::Idle) {
        if (int32_t(now - slot.retryAt) < 0)
            return;
        if (!sock.endpoint.parse(slot.url)) {
            error(i, Error::Configuration);
            return;
        }
        if (slot.dialed)
            ++memory.stats.reconnects;
        slot.dialed = true;
        sock.link = Link::Connecting;
        sock.started = now;
    }
    if (!sock.pump(t, memory, *this, i, cfg)) {
        lose(i);
        return;
    }
    if (sock.link != Link::Ready)
        return;
    now = t.millis();
    if (!slot.temporary && now - sock.readyAt >= 60000)
        slot.failures = 0;
    if (*slot.authId && now - slot.authAt >= cfg.timeoutMs) {
        slot.authId[0] = 0;
        error(i, Error::AuthDenied);
    }
    for (auto &s : subs)
        if (s.handle) {
            Cursor &c = s.cursor[i];
            if (c.history && now - c.started >= cfg.timeoutMs) {
                c.history = false;
                gap(i, c);
            }
        }
    if (sock.busy() || sock.rx.pong)
        return;
    if (slot.approved && *slot.challenge && !slot.authenticated && !*slot.authId) {
        authenticate(i);
        return;
    }
    if (*slot.authId)
        return;
    if (!*slot.challenge && permitted(i) && now - sock.readyAt < 150)
        return;
    for (auto &id : slot.closing)
        if (id) {
            char name[16];
            subId(id, name);
            Text frame;
            if (!write(frame, 64,
                       [&](Writer &w) {
                           w.raw("[\"CLOSE\",");
                           w.string(name);
                           w.raw("]");
                       }) ||
                !sock.sendOwned(frame, now)) {
                error(i, Error::Allocation);
                return;
            }
            id = 0;
            return;
        }
    auto &target = job.dest[i];
    if (target.pending && !target.started && !strcmp(target.url, slot.url)) {
        if (sock.send(job.frame.c_str(), job.frame.size(), now)) {
            target.started = true;
            target.since = now;
        } else
            outcome(i, Delivery::NotSent, "write failed");
        return;
    }
    if (slot.temporary)
        return;
    for (auto &s : subs)
        if (s.handle && !s.cursor[i].sent) {
            Text req;
            if (!s.request(i, req) || req.size() > cfg.maxMessage || !sock.sendOwned(req, now)) {
                error(i, Error::Allocation);
                return;
            }
            Cursor &c = s.cursor[i];
            c.sent = c.history = true;
            c.started = now;
            c.bytes = c.received = 0;
            c.gap = false;
            if (c.recover && !s.filter.limit) {
                gap(i, c);
                c.recover = false;
            }
            return;
        }
}
void State::tick() {
    if (polling)
        return;
    polling = true;
    if (key)
        key->prunePeerCache();
    for (unsigned j = 0; j < links(); ++j)
        service((turn + j) % links());
    turn = (turn + 1) % links();
    checkPublish();
    driveDM();
    polling = false;
}
} // namespace detail
} // namespace Nostr
