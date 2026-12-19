// Deterministic relay simulation. Uses production framing, parsing, signatures, timers and scheduling.
#include "detail/State.h"
#include "detail/MemoryProbe.h"
#include "DirectProgress.h"
#include <fstream>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>
#include <string>
#include <thread>
#include <vector>
using namespace Nostr;
using namespace Nostr::detail;
using std::string;
static unsigned deliveries, denials, accepted, unknown, rejected, unsent, inbox, sender, gaps, invalid;
static uint32_t seed = 2023;
static size_t budget = 0;
static size_t internalLimit = ~size_t(0), externalLimit = ~size_t(0);
static uint32_t durationMs = 0;
struct Action {
    unsigned relay, event;
};
static std::vector<Action> script;
static std::ofstream trace;
static string ackId, wrapped, source;
static void note(const Event &e, const char *url) {
    assert(e.kind == 1);
    ++deliveries;
    source = url;
}
static void notify(Error e, const char *) {
    if (e == Error::AuthRequired)
        ++denials;
    if (e == Error::Gap)
        ++gaps;
    if (e == Error::InvalidEvent)
        ++invalid;
}
static void result(const char *, const char *id, Delivery status, const char *, Copy c) {
    ackId = id;
    if (status == Delivery::Accepted) {
        accepted++;
        inbox += c == Copy::Recipient;
        sender += c == Copy::Sender;
    } else if (status == Delivery::DeliveryUnknown)
        unknown++;
    else if (status == Delivery::Rejected)
        rejected++;
    else
        unsent++;
}
struct Sim : Transport {
    struct Peer {
        string name, path, from, to;
        std::vector<string> sent;
        bool ready = false, cut = false, stall = false;
        void push(const string &s, unsigned code = 129) {
            to += char(code);
            if (s.size() < 126)
                to += char(s.size());
            else {
                assert(s.size() < 65536);
                to += char(126);
                to += char(s.size() >> 8);
                to += char(s.size());
            }
            to += s;
        }
        void consume() {
            if (!ready) {
                if (from.find("\r\n\r\n") == string::npos)
                    return;
                auto pos = from.find("Sec-WebSocket-Key: ");
                assert(pos != string::npos);
                string v = from.substr(pos + 19, 24) + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
                uint8_t sha[20];
                Text accept;
                assert(digest(v.data(), v.size(), sha, true) && encode64(sha, 20, accept));
                to = string("HTTP/1.1 101 Switching Protocols\r\nConnection: Upgrade\r\nUpgrade: "
                            "websocket\r\nSec-WebSocket-Accept: ") +
                     accept.c_str() + "\r\n\r\n";
                from.clear();
                ready = true;
                return;
            }
            if (from.size() < 6)
                return;
            size_t n = from[1] & 127, k = 2;
            assert(from[1] & 128);
            if (n == 126) {
                n = uint8_t(from[2]) * 256 + uint8_t(from[3]);
                k = 4;
            }
            if (from.size() < k + 4 + n)
                return;
            string payload = from.substr(k + 4, n);
            for (size_t j = 0; j < n; j++)
                payload[j] ^= from[k + j % 4];
            if (uint8_t(from[0]) == 129)
                sent.push_back(payload);
            if (uint8_t(from[0]) == 137)
                push(payload, 138);
            from.erase(0, k + 4 + n);
        }
    } peer[3];
    std::mt19937 rng;
    uint32_t now = UINT32_MAX - 500;
    uint32_t lastTick = now;
    uint64_t cacheTime = 1;
    unsigned active = 0, peak = 0, refused = 0;
    bool online = true;
    Sim() : rng(seed) {}
    uint32_t millis() override { return now; }
    uint64_t unixTime() override { return 1700000100; }
    int connect(unsigned i, const Endpoint &endpoint, const char *) override {
        auto &p = peer[i];
        p.name = endpoint.host;
        p.path = endpoint.path;
        p.ready = false;
        p.cut = false;
        p.to.clear();
        p.from.clear();
        peak = std::max(peak, ++active);
        if (!online) {
            ++refused;
            return -1;
        }
        return 1;
    }
    int read(unsigned i, uint8_t *buf, size_t n) override {
        auto &p = peer[i];
        if (p.cut)
            return -1;
        n = std::min({n, p.to.size(), size_t(1 + rng() % 191)});
        memcpy(buf, p.to.data(), n);
        p.to.erase(0, n);
        return int(n);
    }
    int write(unsigned i, const uint8_t *buf, size_t n) override {
        auto &p = peer[i];
        if (p.cut)
            return -1;
        if (p.stall)
            return 0;
        n = std::min(n, size_t(1 + rng() % 151));
        p.from.append(reinterpret_cast<const char *>(buf), n);
        p.consume();
        return int(n);
    }
    void close(unsigned i) override {
        assert(active);
        active--;
        peer[i].ready = false;
    }
    void step(Client &c, int ticks = 60) {
        for (int j = 0; j < ticks; ++j) {
            now += 2;
            // Cache expiry follows simulated elapsed time, including deliberate time jumps.
            cacheTime += uint32_t(now - lastTick);
            lastTick = now;
            memoryProbe().cacheNowMs = cacheTime;
            c.loop();
        }
    }
};
static string signedJson(Key &k, uint16_t kind, uint64_t ts, const char *plain, Tags tags = nullptr) {
    Text text;
    assert(signEvent(k, kind, ts, plain, tags, text));
    return text.c_str();
}
static string envelope(int sub, const string &event) {
    return "[\"EVENT\",\"n" + std::to_string(sub) + "\"," + event + "]";
}
static void ack(Sim::Peer &p, const string &s, bool ok = true) {
    auto at = s.find("\"id\":\"");
    assert(at != string::npos);
    p.push("[\"OK\",\"" + s.substr(at + 6, 64) + "\"," + (ok ? "true" : "false") + ",\"fixture\"]");
}
static void publishBudget() {
    Sim sim;
    Key key;
    assert(key.generate());
    Client client(sim);
    assert(client.begin("wss://a") && client.identity(key));
    sim.step(client);
    auto &probe = memoryProbe();
    probe.failAt = probe.attempts + 1;
    assert(!client.allowAuth("wss://a", key.publicKey()));
    assert(client.allowAuth("wss://a", key.publicKey()));
    const auto permitted = probe.live;
    assert(client.allowAuth("wss://a", key.publicKey()) && probe.live == permitted);
    string body = "quoted \"note\"\n";
    size_t overhead = signedJson(key, 1, sim.unixTime(), body.c_str()).size();
    body.append(8192 - 10 - overhead, 'x');
    const string event = signedJson(key, 1, sim.unixTime(), body.c_str());
    assert(event.size() + 10 == 8192);
    const size_t limit = probe.limit;
    probe.limit = permitted + 8193; // One frame plus its trailing NUL.
    assert(!client.publish((event + " ").c_str()));
    assert(client.publish(event.c_str()) && client.stats().liveTx == 8192);
    assert(probe.live == probe.limit);
    probe.limit = limit;
    sim.step(client, 500);
    assert(!sim.peer[0].sent.empty());
    const string &wire = sim.peer[0].sent.back();
    assert(wire == "[\"EVENT\"," + event + "]");
    ack(sim.peer[0], wire);
    sim.step(client);
    assert(!client.stats().pendingResults && probe.live == permitted);
    client.end();
    assert(!probe.live);
}
// Replay the same newest event first, followed by two older events missed on B.
// A's cursor must not move B's start forward, even when both use the same author.
static unsigned shallowCount, deepCount, allCount;
static void recoveryCases() {
    Sim sim;
    Client c(sim);
    Key peer;
    assert(peer.load((string(63, '0') + "2").c_str()));
    RelayPool pool;
    assert(pool.primary("wss://a") && pool.primary("wss://b") && pool.backup("wss://c"));
    assert(c.begin(pool));
    char localAuthor[65];
    strcpy(localAuthor, peer.publicKey());
    Filter f;
    f.author = localAuthor;
    f.limit = 1;
    assert(c.subscribe(f, [](const Event &, const char *) { ++shallowCount; }) == 1);
    f.recoveryLimit = 3;
    assert(c.subscribe(f, [](const Event &, const char *) { ++deepCount; }) == 2);
    f.deduplicate = false;
    assert(c.subscribe(f, [](const Event &, const char *) { ++allCount; }) == 3);
    memset(localAuthor, 0, sizeof localAuthor);
    auto &a = sim.peer[0], &b = sim.peer[1];
    sim.step(c, 100);
    const string initial = signedJson(peer, 1, 1700000000, "initial");
    const string newest = signedJson(peer, 1, 1700000080, "newest");
    const string future = signedJson(peer, 1, 1700000110, "future");
    for (auto link : {&a, &b}) {
        assert(link->sent.size() == 3 && link->sent[1].find(peer.publicKey()) != string::npos);
        assert(link->sent[1].find("\"limit\":1") != string::npos);
        for (unsigned i = 1; i <= 3; i++) {
            link->push(envelope(i, initial));
            link->push("[\"EOSE\",\"n" + std::to_string(i) + "\"]");
        }
    }
    sim.step(c, 100);
    assert(shallowCount == 1 && deepCount == 1 && allCount == 2);
    assert(c.unsubscribe(3));
    for (unsigned i : {1, 2})
        b.push(envelope(i, future));
    b.push(string(900, 'x'), 1);
    sim.step(c, 100);
    assert(c.stats().liveRx == 900);
    b.cut = true;
    for (unsigned i : {1, 2})
        a.push(envelope(i, newest));
    sim.step(c, 150);
    assert(shallowCount == 3 && deepCount == 3 && allCount == 2 && !c.stats().liveRx);
    assert(b.name == "c" && b.sent.size() == 6 && a.sent.size() == 4);
    assert(b.sent[4].find("\"since\":1699999998") != string::npos &&
           b.sent[4].find("\"limit\":1") != string::npos);
    assert(b.sent[5].find("\"since\":1699999998") != string::npos &&
           b.sent[5].find("\"limit\":3") != string::npos);
    for (unsigned i : {1, 2}) {
        b.push(envelope(i, newest));
        b.push(envelope(i, signedJson(peer, 1, 1700000020, "older")));
        b.push(envelope(i, signedJson(peer, 1, 1700000020, "same second")));
        b.push("[\"EOSE\",\"n" + std::to_string(i) + "\"]");
    }
    sim.step(c, 150);
    assert(shallowCount == 3 && deepCount == 5 && c.stats().gaps >= 1);
    for (unsigned i : {1, 2})
        b.push(envelope(i, signedJson(peer, 1, 1700000090, "live")));
    sim.step(c);
    assert(shallowCount == 4 && deepCount == 6 && allCount == 2);
}
// The S3 lost its authenticated primary while the only backup covered a
// different slot. Keep the other two streams alive, then resume on the same URL.
static void authenticatedReconnect() {
    Sim sim;
    Key me, peer;
    Client client(sim);
    RelayPool pool;
    assert(me.generate() && peer.generate());
    assert(pool.primary("wss://a") && pool.primary("wss://b") && pool.primary("wss://d") &&
           pool.backup("wss://c"));
    assert(client.begin(pool, Config(Profile::Psram)) && client.identity(me));
    assert(client.allowAuth("wss://a", me.publicKey()));
    assert(client.subscribe(Filter(), note) == 1);
    auto &a = sim.peer[0], &b = sim.peer[1], &d = sim.peer[2];
    auto authenticate = [&](const string &challenge) {
        assert(a.name == "a" && a.ready);
        auto before = a.sent.size();
        a.push("[\"AUTH\",\"" + challenge + "\"]");
        sim.step(client);
        assert(a.sent.size() == before + 1 && a.sent.back().find("[\"AUTH\"") == 0 &&
               a.sent.back().find(challenge) != string::npos);
        ack(a, a.sent.back());
        sim.step(client);
        assert(a.sent.size() == before + 2 && a.sent.back().find("[\"REQ\",\"n1\"") == 0);
    };
    sim.step(client);
    assert(a.sent.empty());
    authenticate("initial-challenge");
    const auto original = envelope(1, signedJson(peer, 1, 1700000000, "first"));
    const unsigned before = deliveries;
    a.push(original);
    a.push("[\"EOSE\",\"n1\"]");
    b.cut = true;
    sim.step(client, 150);
    assert(b.name == "c" && b.ready && deliveries == before + 1);
    a.push(string(32768, 'x'), 1); // All bytes received, continuation outstanding.
    sim.step(client, 500);
    assert(client.stats().liveRx == 32768);
    size_t sent = a.sent.size();
    a.cut = true;
    b.push(envelope(1, signedJson(peer, 1, 1700000040, "backup")));
    d.push(envelope(1, signedJson(peer, 1, 1700000080, "uninterrupted")));
    sim.step(client);
    assert(sim.active == 2 && !client.stats().liveRx && deliveries == before + 3);
    sim.step(client, 460);
    assert(a.sent.size() == sent && b.name == "c" && b.ready && d.ready);
    authenticate("fresh-challenge");
    assert(a.sent.back().find("\"since\":1699999998") != string::npos &&
           a.sent.back().find("\"limit\":10") != string::npos);
    a.push(original);
    a.push(envelope(1, signedJson(peer, 1, 1700000001, "missed")));
    a.push("[\"EOSE\",\"n1\"]");
    sim.step(client);
    assert(deliveries == before + 4 && source == "wss://a" && client.stats().duplicates == 1);
    assert(client.stats().connected == 3 && sim.peak == 3 && !client.stats().liveRx);
    client.end();
    assert(!sim.active && !memoryProbe().live);
}
// From hardware qualification. A healthy backup is borrowed for repeated inbox
// sends before the next real disconnect. A planned close must not increase backoff.
static void repeatedInboxSwitches() {
    Sim sim;
    Client c(sim);
    Key me, peer;
    assert(me.load((string(63, '0') + "1").c_str()) && peer.load((string(63, '0') + "2").c_str()));
    RelayPool pool;
    assert(pool.primary("wss://a") && pool.primary("wss://b") && pool.backup("wss://c"));
    assert(c.begin(pool) && c.identity(me) && c.subscribe(Filter(), note) == 1);
    static lab::DirectProgress progress;
    c.onDelivery([](const char *url, const char *id, Delivery outcome, const char *reason, Copy copy) {
        progress.record(url, outcome, copy);
        result(url, id, outcome, reason, copy);
    });
    auto &a = sim.peer[0], &b = sim.peer[1];
    sim.step(c);
    b.cut = true;
    sim.step(c, 100);
    assert(b.name == "c" && b.ready);
    const char *to[] = {"relay", "wss://inbox", nullptr}, *own[] = {"relay", "wss://a", nullptr};
    Tag recipientTags[] = {to, nullptr}, senderTags[] = {own, nullptr};
    const auto theirList = signedJson(peer, 10050, 1700000000, "", recipientTags);
    const auto ourList = signedJson(me, 10050, 1700000000, "", senderTags);
    for (unsigned n = 0; n < 12; ++n) {
        b.push(envelope(1, signedJson(peer, 1, 1700000000 + n, "monitor")));
        sim.step(c);
        assert(!progress.waiting && c.sendDirectMessage(peer.publicKey(), "probe"));
        progress.begin();
        sim.step(c);
        unsigned first = 2 + n * 2;
        a.push(envelope(first, theirList));
        a.push(envelope(first + 1, ourList));
        for (auto h : {first, first + 1})
            for (auto link : {&a, &b})
                link->push("[\"EOSE\",\"n" + std::to_string(h) + "\"]");
        sim.step(c, 250);
        assert(b.name == "inbox" && b.sent.back().find("\"kind\":1059") != string::npos);
        ack(b, b.sent.back());
        sim.step(c, 150);
        assert(b.name == "c" && a.sent.back().find("\"kind\":1059") != string::npos);
        assert(progress.waiting && progress.recipient == n + 1);
        if (n == 10) {
            // Lose one sender receipt. The next scheduled private exchange
            // must run, and its success must not hide this one in the report.
            assert(progress.sender == 10);
            sim.now += 15001;
        } else
            ack(a, a.sent.back());
        sim.step(c);
        assert(c.stats().connected == 2 && sim.peak == 2 && !c.stats().pendingResults);
        assert(!progress.waiting && progress.passed() == (n < 10));
    }
    assert(inbox == 12 && sender == 11 && unknown == 1);
    assert(progress.started == 12 && progress.recipient == 12 && progress.sender == 11);
    progress.begin();
    progress.record("", Delivery::NotSent, Copy::Recipient);
    assert(!progress.waiting && !progress.passed());
    b.cut = true;
    sim.step(c, 1000);
    assert(b.name == "b" && b.ready && c.stats().connected == 2);
}
// Wi-Fi can stay associated while every upstream relay is unreachable.
// Cut all sockets with unconfirmed writes and partially received messages.
// Verify bounded retries and two-way progress after each outage.
static void internetOutages(Profile profile) {
    Sim sim;
    Client client(sim);
    Key me, peer;
    assert(me.generate() && peer.generate());
    RelayPool pool;
    assert(pool.primary("wss://a") && pool.primary("wss://b") && pool.backup("wss://backup"));
    if (profile == Profile::Psram)
        assert(pool.primary("wss://d"));
    const unsigned count = pool.count();
    assert(client.begin(pool, Config(profile)) && client.identity(me));
    assert(client.subscribe(Filter(), note) == 1);
    client.onDelivery(result);
    sim.step(client, 150);
    assert(client.stats().connected == count);
    uint64_t timestamp = 1700000000;
    const auto idle = memoryProbe().live;
    for (unsigned seconds : {2u, 15u, 60u, 300u}) {
        const unsigned before = deliveries, oldUnknown = unknown, oldAccepted = accepted;
        const string prior = envelope(1, signedJson(peer, 1, timestamp++, "before"));
        assert(client.publishNote("reading before interruption"));
        sim.step(client, 100);
        for (unsigned i = 0; i < count; ++i) {
            auto &link = sim.peer[i];
            assert(link.sent.back().find("[\"EVENT\"") == 0);
            link.push(prior);
            link.push("[\"EOSE\",\"n1\"]");
            link.push(string(1100, 'x'), 1);
        }
        sim.step(client, 150);
        assert(deliveries == before + 1 && client.stats().liveRx);
        const auto attempts = sim.refused;
        sim.online = false;
        for (unsigned i = 0; i < count; ++i)
            sim.peer[i].cut = true;
        sim.step(client, seconds * 500);
        assert(!sim.active && !client.stats().connected && !client.stats().pendingResults);
        assert(!client.stats().liveTx && !client.stats().liveRx && unknown == oldUnknown + count);
        assert(sim.refused > attempts && sim.refused - attempts <= count * (5 + seconds / 16));
        assert(memoryProbe().live == idle);
        sim.online = true;
        const auto missed = envelope(1, signedJson(peer, 1, timestamp++, "during outage"));
        size_t sent[3] = {};
        for (unsigned i = 0; i < count; ++i)
            sent[i] = sim.peer[i].sent.size();
        // Each relay answers immediately, even if another slot is still
        // backing off. Waiting for every slot can time out an early response.
        unsigned resumed = 0;
        for (int tick = 0; tick < 8500 && resumed < count; ++tick) {
            sim.step(client, 1);
            for (unsigned i = 0; i < count; ++i) {
                auto &link = sim.peer[i];
                if (link.sent.size() == sent[i])
                    continue;
                ++sent[i];
                ++resumed;
                const string &request = link.sent.back();
                assert(request.find("[\"REQ\",\"n1\"") == 0);
                assert(request.find("\"since\":" + std::to_string(timestamp - 4)) != string::npos);
                assert(request.find("\"limit\":10") != string::npos);
                link.push(prior);
                link.push(missed);
                link.push("[\"EOSE\",\"n1\"]");
            }
        }
        sim.step(client, 150);
        assert(resumed == count && sim.peak == count && client.stats().connected == count);
        assert(deliveries == before + 2);
        assert(client.publishNote("fresh reading after reconnect"));
        sim.step(client, 100);
        for (unsigned i = 0; i < count; ++i)
            ack(sim.peer[i], sim.peer[i].sent.back());
        sim.step(client, 100);
        assert(accepted == oldAccepted + count && unknown == oldUnknown + count);
        assert(!client.stats().pendingResults && memoryProbe().live == idle);
        // Restore the healthy-connection interval before the next interruption.
        sim.step(client, 31000);
    }
    client.end();
    assert(!sim.active && !memoryProbe().live);
}
static void run(Profile profile, unsigned cycles, bool realtime) {
    deliveries = denials = accepted = unknown = rejected = unsent = inbox = sender = gaps = invalid = 0;
    Sim sim;
    Client client(sim);
    Key me, peer;
    assert(me.load((string(63, '0') + "1").c_str()) && peer.load((string(63, '0') + "2").c_str()));
    RelayPool pool;
    const bool large = profile == Profile::Psram;
    // The simulated remote peer should not retain entries in the device's memory budget.
    assert(peer.setPeerCacheSize(0));
    assert(pool.primary("wss://a") && pool.primary("wss://b/p?q"));
    if (large)
        assert(pool.primary("wss://d"));
    assert(pool.backup("wss://c"));
    Config cfg(profile);
    cfg.timeoutMs = 3000;
    // Prepare independent relay traffic before measuring the device's buffer budget.
    std::vector<string> full;
    const size_t overhead = envelope(1, signedJson(peer, 1, 1700000092, "")).size();
    for (unsigned i = 0; i < pool.count(); ++i) {
        Text json;
        string body(cfg.maxMessage - overhead, 'a' + i);
        assert(signEvent(peer, 1, 1700000092, body.c_str(), nullptr, json, cfg.maxMessage));
        full.push_back(envelope(1, json.c_str()));
        assert(full.back().size() == cfg.maxMessage);
    }
    auto &probe = memoryProbe();
    assert(!probe.live);
    probe = MemoryProbe();
    if (budget)
        probe.limit = budget;
    probe.internal.limit = internalLimit;
    probe.external.limit = externalLimit;
    probe.failAt = probe.attempts + 1;
    assert(!client.begin(pool, cfg) && !probe.live);
    if (!client.begin(pool, cfg)) {
        fprintf(stderr, "Profile does not fit in the configured buffer budgets\n");
        exit(2);
    }
    assert(client.identity(me));
    client.onError(notify);
    client.onDelivery(result);
    Filter f;
    f.limit = 1;
    f.recoveryLimit = 3;
    assert(client.subscribe(f, note) == 1);
    f.deduplicate = false;
    f.limit = 0;
    assert(client.subscribe(f, note) == 2);
    auto &a = sim.peer[0];
    auto &b = sim.peer[1];
    sim.step(client);
    assert(client.stats().connected == pool.count() && b.path == "/p?q" && b.sent.size() == 2);
    auto e = signedJson(peer, 1, 1700000000, "first");
    string bad = e;
    bad[bad.find("first")] = 'x';
    a.push(envelope(1, bad));
    sim.step(client);
    for (auto p : {&a, &b}) {
        p->push(envelope(1, e));
        p->push(envelope(2, e));
    }
    sim.step(client, 100);
    assert(deliveries == 3 && invalid == 1 && client.stats().duplicates == 1);
    a.push(envelope(1, signedJson(peer, 1, 1700000090, "later")));
    b.push(string(800, 'z'), 1);
    sim.step(client);
    assert(client.stats().liveRx == 800);
    b.cut = true;
    sim.step(client, 100);
    assert(b.name == "c" && client.stats().liveRx == 0);
    assert(b.sent[2].find("\"since\":1699999998") != string::npos);
    assert(b.sent[2].find("\"limit\":3") != string::npos &&
           b.sent[3].find("\"limit\":0") != string::npos && gaps);
    b.push("[\"EOSE\",\"n1\"]");
    sim.step(client);
    assert(client.unsubscribe(2));
    sim.step(client);
    assert(!client.allowAuth("wss://a", peer.publicKey()));
    assert(client.allowAuth("wss://a", me.publicKey()));
    a.push("[\"AUTH\",\"check\"]");
    b.push("[\"AUTH\",\"private\"]");
    sim.step(client);
    assert(denials == 1 && a.sent.back().find("[\"AUTH\"") == 0 &&
           a.sent.back().find("22242") != string::npos);
    auto originalAuth = a.sent.back();
    a.push("[\"AUTH\",\"replacement\"]");
    sim.step(client);
    assert(a.sent.back() != originalAuth && a.sent.back().find("replacement") != string::npos);
    auto beforeAuth = a.sent.size();
    ack(a, originalAuth);
    sim.step(client);
    assert(a.sent.size() == beforeAuth);
    a.push("[\"CLOSED\",\"n1\",\"auth-required: sign in\",\"hint\"]");
    ack(a, a.sent.back());
    sim.step(client);
    assert(a.sent.size() == beforeAuth + 1 && a.sent.back().find("[\"REQ\",\"n1\"") == 0);
    a.push("[\"AUTH\",\"renew\"]");
    sim.step(client);
    beforeAuth = a.sent.size();
    ack(a, a.sent.back());
    sim.step(client);
    assert(a.sent.size() == beforeAuth); // The live subscription was not closed.
    assert(!client.publishNote("wrong relay", "wss://missing"));
    size_t idle = probe.live;
    probe.failAt = probe.attempts + 1;
    assert(!client.publishNote("allocation failure", "wss://a") && probe.live == idle);
    assert(client.publishNote("test", "wss://a"));
    assert(client.stats().liveTx && client.stats().pendingResults == 1);
    sim.step(client);
    assert(!client.stats().liveTx && client.stats().pendingResults == 1);
    assert(!client.publishNote("busy"));
    auto frame = a.sent.back();
    assert(frame.find("[\"EVENT\"") == 0);
    ack(b, frame);
    sim.step(client);
    assert(!accepted);
    ack(a, frame);
    sim.step(client);
    assert(accepted == 1);
    assert(client.publishNote("denied", "wss://a"));
    sim.step(client);
    auto &deniedFrame = a.sent.back();
    a.push("[\"OK\",\"" + deniedFrame.substr(deniedFrame.find("\"id\":\"") + 6, 64) +
           "\",false,\"rate-limited: wait\",\"1000\"]");
    sim.step(client);
    assert(rejected == 1);
    assert(client.publishNote("missing", "wss://a"));
    sim.step(client);
    sim.now += 3001;
    sim.step(client);
    assert(unknown == 1 && !client.stats().liveTx);
    assert(client.publishNote("retry", "wss://a", 1));
    sim.step(client);
    assert(client.stats().liveTx && client.stats().pendingResults == 1);
    auto retry = a.sent.back();
    auto count = a.sent.size();
    sim.now += 3001;
    sim.step(client);
    assert(a.sent.size() == count + 1 && a.sent.back() == retry);
    assert(!client.stats().liveTx && client.stats().pendingResults == 1);
    ack(a, retry);
    sim.step(client);
    assert(accepted == 2);
    assert(client.publishNote("cancel", "wss://a"));
    client.cancel();
    assert(unsent == 1);
    // Only the advertised relay may receive the recipient copy. Sender uses a separate wrap.
    assert(client.sendDirectMessage(peer.publicKey(), "hello"));
    sim.step(client);
    const char *to[] = {"relay", "wss://inbox", nullptr};
    const char *own[] = {"relay", "wss://a", nullptr};
    Tag tags[] = {to, nullptr};
    a.push(envelope(3, signedJson(peer, 10050, 1700000000, "", tags)));
    tags[0] = own;
    a.push(envelope(4, signedJson(me, 10050, 1700000000, "", tags)));
    for (unsigned j = 0; j < pool.count(); ++j)
        for (auto id : {"n3", "n4"})
            sim.peer[j].push(string("[\"EOSE\",\"") + id + "\"]");
    sim.step(client, 300);
    auto &temp = sim.peer[pool.count() - 1];
    assert(temp.name == "inbox" && temp.sent.back().find("\"kind\":1059") != string::npos);
    string wire = temp.sent.back().substr(9);
    wire.pop_back();
    char author[65], id[65];
    uint64_t time;
    Text plain;
    assert(Nip17::unwrap(peer, wire.c_str(), wire.size(), plain, author, id, time) &&
           !strcmp(plain.c_str(), "hello"));
    plain.reset();
    ack(temp, temp.sent.back());
    sim.step(client, 200);
    assert(temp.name == (large ? "d" : "c") && inbox == 1 &&
           a.sent.back().find("\"kind\":1059") != string::npos);
    ack(a, a.sent.back());
    sim.step(client);
    assert(sender == 1 && sim.peak == pool.count() && !client.stats().liveTx);
    // The unapproved temporary endpoint cannot borrow A's NIP-42 permission.
    auto discover = [&](unsigned first) {
        sim.step(client, 100);
        tags[0] = to;
        a.push(envelope(first, signedJson(peer, 10050, 1700000001, "", tags)));
        tags[0] = own;
        a.push(envelope(first + 1, signedJson(me, 10050, 1700000001, "", tags)));
        for (unsigned i = 0; i < pool.count(); ++i) {
            for (auto h : {first, first + 1}) {
                sim.peer[i].push("[\"EOSE\",\"n" + std::to_string(h) + "\"]");
            }
        }
        sim.step(client, 50);
        assert(temp.name == "inbox");
    };
    assert(client.sendDirectMessage(peer.publicKey(), "permission"));
    discover(5);
    unsigned before = denials;
    temp.push("[\"AUTH\",\"no inherited approval\"]");
    sim.step(client, 180);
    assert(denials > before && temp.name == (large ? "d" : "c"));
    client.cancel();
    assert(client.sendDirectMessage(peer.publicKey(), "cancel"));
    discover(7);
    client.cancel();
    sim.step(client, 180);
    assert(temp.name == (large ? "d" : "c") && client.stats().connected == pool.count());
    // A lost ACK does not invalidate the independent success and rejection.
    auto prevOk = accepted, prevRejected = rejected, prevUnknown = unknown;
    assert(client.publishNote("all"));
    sim.step(client, 100);
    ack(a, a.sent.back());
    if (large)
        ack(sim.peer[2], sim.peer[2].sent.back(), false);
    sim.step(client);
    sim.now += 3001;
    sim.step(client);
    assert(accepted == prevOk + 1 && unknown == prevUnknown + 1 && rejected == prevRejected + large);
    assert(client.sendDirectMessage(peer.publicKey(), "missing inbox"));
    sim.step(client);
    sim.now += 3001;
    sim.step(client);
    assert(!client.stats().liveTx && sim.active == pool.count());
    // All relays hold their last continuation while the buffers are occupied.
    const auto beforeOverlap = deliveries;
    for (unsigned i = 0; i < pool.count(); ++i) {
        sim.peer[i].push("[\"EOSE\",\"n1\"]");
        sim.peer[i].push(full[i], 1);
        sim.peer[i].push("still alive", 137);
    }
    sim.step(client, 600);
    assert(deliveries == beforeOverlap && client.stats().liveRx == client.stats().reservedRx);
    assert(client.stats().exhausted == (large ? 0u : 1u));
    for (unsigned i = 0; i < pool.count(); ++i)
        sim.peer[i].push("", 128);
    sim.step(client);
    assert(!client.stats().liveRx && deliveries == beforeOverlap + (large ? 3u : 1u));
    // A drained message must leave that relay ready for the next one.
    for (unsigned i = 0; i < pool.count(); ++i)
        sim.peer[i].push(envelope(1, signedJson(peer, 1, 1700000093, sim.peer[i].name.c_str())));
    sim.step(client);
    assert(deliveries == beforeOverlap + (large ? 3u : 1u) + pool.count());
    // Cancelling a queued write differs from interrupting a partial write.
    unsigned oldUnsent = unsent, oldUnknown = unknown;
    a.stall = true;
    assert(client.publishNote("before write", "wss://a"));
    sim.step(client, 3);
    client.cancel();
    assert(unsent == oldUnsent + 1 && unknown == oldUnknown);
    a.stall = false;
    sim.step(client, 150);
    assert(client.publishNote("partial write", "wss://a"));
    sim.step(client, 2);
    client.cancel();
    assert(unknown == oldUnknown + 1 && !client.stats().pendingResults);
    sim.step(client, 150);
    auto wall = std::chrono::steady_clock::now();
    uint32_t virtualStart = sim.now;
    unsigned j = 0;
    for (; j < cycles && (!durationMs || sim.now - virtualStart < durationMs); ++j) {
        Action action{unsigned(sim.rng() % pool.count()), unsigned(sim.rng() % 7)};
        if (!script.empty())
            action = script[j % script.size()];
        if (action.relay >= pool.count()) {
            fprintf(stderr, "Script selects an unavailable relay at step %u\n", j);
            exit(2);
        }
        auto &r = sim.peer[action.relay];
        const unsigned choice = action.event;
        if (trace)
            trace << (large ? "psram" : "standard") << ',' << j << ',' << sim.now << ',' << r.name
                  << ',' << choice << ',' << probe.live << ',' << action.relay << '\n';
        if (choice == 0)
            r.cut = true;
        else if (choice == 1)
            r.push(string(cfg.maxMessage + 1, 'x'));
        else if (choice == 2) {
            r.push(string(600, 'a'), 1);
            sim.step(client, 30);
            sim.now += cfg.timeoutMs + 1;
        } else if (choice == 3) {
            r.push(envelope(1, e));
            r.push("[\"EOSE\",\"n1\"]");
        } else if (choice == 4) {
            r.push("[\"NOTICE\",\"hello\"]");
            r.push("ping", 137);
        } else if (choice == 5)
            r.push(envelope(1, bad));
        else {
            auto content = "split " + std::to_string(j);
            auto big = signedJson(peer, 1, 1700000094, content.c_str());
            auto wire = envelope(1, big);
            r.push(wire.substr(0, 53), 1);
            r.push(wire.substr(53), 128);
        }
        sim.step(client, choice == 1 ? 650 : 70);
        for (auto &p : sim.peer)
            if (p.sent.size() > 32)
                p.sent.clear();
        assert(client.stats().liveRx <= client.stats().reservedRx && sim.active <= pool.count());
        if (realtime)
            std::this_thread::sleep_until(wall + std::chrono::milliseconds(sim.now - virtualStart));
    }
    auto s = client.stats();
    printf("seed=%u profile=%s steps=%u delivered=%u duplicates=%u connections_peak=%u rx_live=%zu "
           "rx_peak=%zu rx_reserved=%zu tx_live=%zu tx_peak=%zu oversize=%u pool_full=%u invalid=%u "
           "timeouts=%u gaps=%u reconnects=%u recovery_max_ms=%u\n",
           seed, large ? "psram" : "standard", j, s.delivered, s.duplicates, sim.peak, s.liveRx,
           s.peakRx, s.reservedRx, s.liveTx, s.peakTx, s.oversize, s.exhausted, s.invalid, s.timeouts,
           s.gaps, s.reconnects, s.longestRecoveryMs);
    client.end();
    assert(!sim.active && !probe.live && !probe.internal.live && !probe.external.live);
    printf("virtual_ms=%u internal_peak=%zu external_peak=%zu\n", sim.now - virtualStart,
           probe.internal.peak, probe.external.peak);
    printf("buffer_peak=%zu buffer_final=%zu attempts=%zu failed=%zu\n", probe.peak, probe.live,
           probe.attempts, probe.failed);
}
int main(int argc, char **argv) {
    if (argc > 1)
        seed = std::stoul(argv[1]);
    unsigned steps = argc > 2 ? std::stoul(argv[2]) : 100;
    fprintf(stderr, "Reproduce with sim %u %u\n", seed, steps);
    std::string profile = "both";
    bool real = false;
    for (int i = 3; i < argc; i++) {
        string opt = argv[i];
        if (opt == "--realtime")
            real = true;
        else if (opt == "--profile" && i + 1 < argc)
            profile = argv[++i];
        else if (opt == "--budget" && i + 1 < argc)
            budget = std::stoul(argv[++i]);
        else if (opt == "--internal" && i + 1 < argc)
            internalLimit = std::stoul(argv[++i]);
        else if (opt == "--external" && i + 1 < argc)
            externalLimit = std::stoul(argv[++i]);
        else if (opt == "--seconds" && i + 1 < argc) {
            unsigned long seconds = std::stoul(argv[++i]);
            if (!seconds || seconds > 4000000)
                return 2;
            durationMs = seconds * 1000;
        } else if (opt == "--script" && i + 1 < argc) {
            std::ifstream input(argv[++i]);
            Action action;
            while (input >> action.relay) {
                if (!(input >> action.event) || action.event > 6)
                    return 2;
                script.push_back(action);
            }
            if (!input.eof() || script.empty())
                return 2;
        } else if (opt == "--trace" && i + 1 < argc) {
            trace.open(argv[++i]);
            assert(trace);
        } else
            return 2;
    }
    if (profile != "both" && profile != "standard" && profile != "psram")
        return 2;
    publishBudget();
    recoveryCases();
    repeatedInboxSwitches();
    if (profile != "standard")
        authenticatedReconnect();
    if (profile != "psram")
        internetOutages(Profile::Standard);
    if (profile != "standard")
        internetOutages(Profile::Psram);
    if (profile != "psram")
        run(Profile::Standard, steps, real);
    if (profile != "standard")
        run(Profile::Psram, steps, real);
}
