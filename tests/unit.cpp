#include "vector.h"
#include "nip44_cases.h"
#include "detail/MemoryProbe.h"
#include "detail/PeerKey.h"
#include "Nostr.h"
#include "detail/State.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace Nostr;
using namespace Nostr::detail;
static std::string secret(char last) { return std::string(63, '0') + last; }
struct Receiver : Sink {
    unsigned errors = 0, count = 0;
    unsigned lastRelay = 0;
    Error lastError = Error::Protocol;
    std::string bytes;
    void error(unsigned relay, Error error) override {
        errors++;
        lastRelay = relay;
        lastError = error;
    }
    void message(unsigned, char *p, size_t n) override {
        bytes.assign(p, n);
        count++;
    }
};
static std::string frame(unsigned op, size_t n, bool fin = true) {
    std::string s(1, char(op | (fin ? 128 : 0)));
    if (n < 126)
        s.push_back(n);
    else {
        int k = n < 65536 ? 2 : 8;
        s.push_back(k == 2 ? 126 : 127);
        while (k--)
            s.push_back(uint64_t(n) >> (k * 8));
    }
    return s + std::string(n, 'a');
}
static void wire(Profile profile, size_t cap) {
    Config cfg(profile);
    cfg.maxMessage = cap;
    Pool pool;
    assert(pool.init(cfg));
    Receiver rec;
    Reader r[3];
    auto feed = [&](unsigned i, const std::string &s, size_t step = 73) {
        for (size_t j = 0; j < s.size(); j += step)
            if (!r[i].feed(pool, rec, i, 15, reinterpret_cast<const uint8_t *>(s.data() + j),
                           std::min(step, s.size() - j)))
                return false;
        return true;
    };
    for (size_t n : {cap - 1, cap, cap + 1}) {
        for (bool frag : {false, true}) {
            unsigned before = rec.count, errors = rec.errors;
            if (frag) {
                assert(feed(0, frame(1, n / 2, false) + frame(9, 3), 1));
                assert(r[0].pong);
                r[0].pong = false;
                assert(feed(0, frame(0, n - n / 2), 7));
            } else
                assert(feed(0, frame(1, n)));
            if (n <= cap) {
                assert(rec.count == before + 1 && rec.bytes == std::string(n, 'a'));
            } else
                assert(rec.errors == errors + 1 && rec.count == before);
            assert(!pool.stats.liveRx);
        }
    }
    unsigned before = rec.errors;
    assert(feed(0, frame(1, cap, false)));
    assert(feed(1, frame(1, cap, false)));
    if (profile == Profile::Psram) {
        assert(feed(2, frame(1, cap, false)) && pool.stats.liveRx == cap * 3);
        assert(feed(2, frame(0, 0)) && rec.errors == before);
    } else
        assert(pool.stats.exhausted == 1 && rec.errors == before + 1);
    assert(feed(1, frame(0, 0)) && feed(0, frame(0, 0)));
    assert(!pool.stats.liveRx && feed(1, frame(1, cap)));
    auto newest=frame(9,3);
    newest.replace(2,3,"new");
    assert(feed(0,frame(9,7)+newest));
    assert(r[0].pong && r[0].controlLen==3 && !memcmp(r[0].control,"new",3));
    r[0].pong=false;
    if (profile == Profile::Standard) {
        // B grows out of its small buffer halfway through a fragmented message.
        unsigned old = rec.count, drops = rec.errors;
        assert(feed(0, frame(1, cap - 1, false)));
        assert(feed(1, frame(1, 511, false)) && feed(1, frame(0, 2, false)));
        assert(rec.lastError == Error::PoolFull && rec.lastRelay == 1);
        assert(feed(1, frame(0, 100, false) + frame(0, 20)) && rec.errors == drops + 1 &&
               rec.count == old);
        assert(feed(0, frame(0, 1)) && rec.count == old + 1 && rec.bytes.size() == cap);
        assert(feed(1, frame(1, cap)) && rec.count == old + 2 && !pool.stats.liveRx);
    }
    assert(!feed(2, frame(0, 0)));
    Reader bad;
    uint8_t masked[] = {129, 128};
    assert(!bad.feed(pool, rec, 0, 5, masked, 2));
    assert(pool.stats.oversize == 2);
    printf("profile=%s cap=%zu peak=%zu skipped=%u\n", profile == Profile::Psram ? "psram" : "standard",
           cap, pool.stats.peakRx, rec.errors);
}
static void publishedVectors() {
    for (const auto &v : conversations) {
        Key k;
        uint8_t shared[32], prk[32];
        char actual[65];
        bool success = k.load(v.secret) && k.sharedSecret(v.peer, shared);
        assert(success == bool(*v.expected));
        if (success) {
            assert(mac(reinterpret_cast<const uint8_t *>("nip44-v2"), 8, shared, 32, prk));
            hex(prk, 32, actual);
            assert(!strcmp(v.expected, actual));
        }
    }
    for (const auto &v : payloads) {
        Key a, b;
        Text plain;
        assert(a.load(v.sender) && b.load(v.receiver));
        assert(Nip44::decrypt(b, a.publicKey(), v.payload, plain));
        assert(!strcmp(v.plain, plain.c_str()));
    }
}
static void peerCaching() {
    auto &probe = memoryProbe();
    Key a, b, c, d;
    assert(a.load(secret('1').c_str()) && b.load(secret('2').c_str()) &&
           c.load(secret('3').c_str()) && d.load(secret('4').c_str()));
    assert(!probe.live && !a.setPeerCacheSize(9));
    const size_t reserved = 2 * sizeof(PeerEntry);
    probe.cacheNowMs = UINT32_MAX - 1000ull;
    auto encrypt = [&](const Key &to, bool hit) {
        const auto before = probe.ecdhCalls;
        Text cipher;
        assert(Nip44::encrypt(a, to.publicKey(), "sensor", cipher));
        assert(probe.ecdhCalls == before + (hit ? 0 : 1));
        return std::string(cipher.c_str());
    };
    auto first = encrypt(b, false);
    assert(probe.internal.live == reserved && !probe.external.live);
    assert(first != encrypt(b, true));
    encrypt(c, false);
    encrypt(b, true);
    encrypt(d, false);
    encrypt(b, true);
    encrypt(c, false); // LRU is independent of how many operations share a millisecond.
    Text result;
    assert(!Nip44::decrypt(a, d.publicKey(), first.c_str(), result));
    assert(!Nip44::encrypt(a, "invalid", "sensor", result));
    encrypt(b, true); // Neither error evicted the real peer.
    probe.cacheNowMs += 299999;
    encrypt(c, true); // The monotonic clock has crossed the 32-bit millis boundary.
    std::string tampered = first;
    tampered[50] = tampered[50] == 'A' ? 'B' : 'A';
    assert(!Nip44::decrypt(a, b.publicKey(), tampered.c_str(), result));
    ++probe.cacheNowMs;
    encrypt(b, false); // A failed MAC did not refresh B.
    encrypt(c, true);
    probe.cacheNowMs += 300000;
    a.prunePeerCache();
    assert(!probe.live);
    encrypt(b, false);
    assert(a.load(secret('4').c_str()) && !probe.live);
    auto changed = encrypt(b, false);
    assert(!Nip44::decrypt(b, a.publicKey(), first.c_str(), result));
    assert(Nip44::decrypt(b, a.publicKey(), changed.c_str(), result));
    assert(!strcmp(result.c_str(), "sensor"));
    result.reset();
    b.clearPeerCache();
    assert(!a.load("bad") && !probe.live);
    assert(a.generate());
    encrypt(b, false);
    assert(a.generate() && !probe.live);
    assert(a.setPeerCacheSize(0));
    encrypt(b, false);
    encrypt(b, false);
    assert(!probe.live && a.setPeerCacheSize(1));
    // Only the encoded payload is mandatory. Cache allocation follows it.
    probe.failAt = probe.attempts + 2;
    const size_t failed = probe.failed;
    encrypt(b, false);
    assert(probe.failed == failed + 1 && !probe.live);
    probe.failAt = 0;
    encrypt(b, false);
    encrypt(b, true);
    assert(probe.live == sizeof(PeerEntry));
    assert(a.setPeerCacheSize(8) && !probe.live);
    encrypt(b, false);
    assert(probe.live == 8 * sizeof(PeerEntry));
    a.clearPeerCache();
    assert(a.setPeerCacheSize(1) && b.setPeerCacheSize(1));
    for (unsigned i = 0; i < 3; ++i) {
        // Only the two ephemeral outer keys should require ECDH after the first wrap.
        const size_t before = probe.ecdhCalls;
        Text wrap, plain;
        char author[65], id[65];
        uint64_t when;
        assert(Nip17::wrap(a, b.publicKey(), "sensor", 1700000000, wrap));
        assert(Nip17::unwrap(b, wrap.c_str(), wrap.size(), plain, author, id, when));
        assert(!strcmp(plain.c_str(), "sensor") && probe.ecdhCalls == before + (i ? 2 : 4));
    }
#ifdef NOSTR_ENABLE_NIP04
    const size_t before = probe.ecdhCalls;
    for (int i = 0; i < 2; ++i) {
        Text message;
        assert(Nip04::encrypt(a, b.publicKey(), "sensor", message));
        assert(probe.ecdhCalls == before + 1);
    }
    encrypt(b, false); // The NIP-04 AES key cannot be used as a NIP-44 conversation key.
#endif
    probe.cacheNowMs = 0;
}
static void compactPayloads() {
    auto &probe = memoryProbe();
    assert(!probe.live);
    Text buffer;
    assert(!encode64InPlace(buffer, 1));
    for (unsigned i = 0; i < 257; ++i) {
        assert(buffer.resize((i + 2) / 3 * 4));
        std::string input;
        for (unsigned j = 0; j < i; ++j)
            input += char((j * 73 + i) & 255);
        memcpy(buffer.data(), input.data(), i);
        assert(!encode64InPlace(buffer, i + 3));
        assert(encode64InPlace(buffer, i));
        if (i) {
            Text decoded;
            assert(decode64(buffer.c_str(), buffer.size(), decoded));
            assert(decoded.size() == i && !memcmp(decoded.data(), input.data(), i));
        }
    }
    buffer.reset();
    Key a, b;
    assert(a.load(secret('1').c_str()) && b.load(secret('2').c_str()));
    // The standard-board sizing workload previously retained a second large
    // binary packet alongside the seal and Base64. Count input and cache too.
    probe.internal.limit = 18 * 1024;
    Text source;
    assert(source.resize(2794));
    memset(source.data(), 'a', source.size());
    assert(Nip17::wrap(a, b.publicKey(), source.c_str(), 1700000000, buffer, 8182));
    assert(buffer.size() + 10 == 7343);
    buffer.reset();
    assert(source.resize(4096));
    memset(source.data(), 'a', source.size());
    const size_t failures = probe.failed;
    assert(!Nip17::wrap(a, b.publicKey(), source.c_str(), 1700000000, buffer, 8182));
    assert(!buffer && probe.failed == failures);
    probe.internal.limit = ~size_t(0);
}
template <class F> static void failEachAllocation(F operation) {
    auto &probe = memoryProbe();
    auto initial = probe.live, attempts = probe.attempts;
    assert(operation() && initial == probe.live);
    auto total = probe.attempts - attempts;
    assert(total > 0);
    for (size_t step = 1; step <= total; step++) {
        probe.failAt = probe.attempts + step;
        assert(!operation() && initial == probe.live);
    }
    probe.failAt = 0;
}
int main() {
    assert(nip44Vector());
    publishedVectors();
    peerCaching();
    compactPayloads();
    auto &probe = memoryProbe();
    assert(!probe.live && !probe.internal.live && !probe.external.live);
    probe.external.limit = 0;
    Client absent;
    assert(!absent.begin("wss://relay.test", Config(Profile::Psram)) && !probe.live);
    probe.external.limit = 98306;
    assert(!absent.begin("wss://relay.test", Config(Profile::Psram)) && !probe.live);
    probe.external.limit = 98307;
    assert(absent.begin("wss://relay.test", Config(Profile::Psram)));
    assert(absent.stats().reservedRx == 98304 && probe.external.live == 98307);
    absent.end();
    assert(!probe.live && !absent.stats().reservedRx);
    probe.external.limit = ~size_t(0);
    wire(Profile::Standard, 8192);
    wire(Profile::Psram, 32768);
    wire(Profile::Psram, 65536);
    Endpoint ep;
    assert(ep.parse("wss://relay.test:8443/path?q=1") && ep.port == 8443 &&
           !strcmp(ep.path, "/path?q=1"));
    for (const char *u :
         {"ws://a", "wss://", "wss://a:65536", "wss://a#x", "wss://a/\r\n", "wss://a@b"})
        assert(!ep.parse(u));
    RelayPool pool;
    assert(pool.primary("wss://a") && !pool.primary("wss://a"));
    assert(pool.primary("wss://b") && pool.primary("wss://c") && !pool.primary("wss://d"));
    Client c;
    assert(!c.begin(pool));
    Config bad;
    bad.maxMessage = 1;
    assert(!c.begin("wss://a", bad));
    Key a, b, x;
    assert(!a.load("00") && !a.load(secret('0').c_str()));
    assert(a.load(secret('1').c_str()) && b.load(secret('2').c_str()) && x.generate());
    // Isolate required allocations. The optional cache has a separate fallback test above.
    assert(a.setPeerCacheSize(0) && b.setPeerCacheSize(0));
    failEachAllocation([&] {
        Text out;
        return Nip44::encrypt(a, b.publicKey(), "fixture", out);
    });
    failEachAllocation([&] {
        Text out;
        return Nip17::wrap(a, b.publicKey(), "fixture", 1700000000, out);
    });
    failEachAllocation([&] {
        Text out;
        return Nip44::decrypt(
            b, a.publicKey(),
            "AgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABee0G5VSK0/"
            "9YypIObAtDKfYEAjD35uVkHyB0F4DwrcNaCXlCWZKaArsGrY6M9wnuTMxWfp1RTN9Xga8no+kF5Vsb",
            out);
    });
    assert(!strcmp(a.publicKey(), "79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798"));
    assert(a.setPeerCacheSize(2) && b.setPeerCacheSize(2));
    Text event, plain, cipher;
    const char *content = "hi \"\r\n\t\\ ♡ 🚀";
    const char *tag[] = {"p", b.publicKey(), "", "mention", nullptr};
    Tag tags[] = {tag, nullptr};
    assert(signEvent(a, 65535, 1700000000, content, tags, event));
    assert(verifyEvent(event.c_str(), event.size()));
    for (size_t i = 0; i < event.size(); ++i)
        assert(!verifyEvent(event.c_str(), i));
    std::string full = event.c_str();
    full.replace(full.find("🚀"), 4, "\\ud83d\\ude80");
    assert(verifyEvent(full.data(), full.size()));
    for (const std::string &badJson :
         {full + "x", full.substr(0, 1) + "\"kind\":65535," + full.substr(1), full.substr(1)})
        assert(!verifyEvent(badJson.data(), badJson.size()));
    event.data()[9] ^= 1;
    assert(!verifyEvent(event.c_str(), event.size()));
    for (int n : {1, 31, 32, 33, 255, 256, 257, 1025, 65535, 65536}) {
        std::string s(n, 'z');
        assert(Nip44::encrypt(a, b.publicKey(), s.c_str(), cipher));
        assert(Nip44::decrypt(b, a.publicKey(), cipher.c_str(), plain) && s == plain.c_str());
        assert(!Nip44::decrypt(x, a.publicKey(), cipher.c_str(), plain) && !plain);
        cipher.data()[50] = cipher.data()[50] == 'A' ? 'B' : 'A';
        assert(!Nip44::decrypt(b, a.publicKey(), cipher.c_str(), plain));
    }
    assert(!Nip44::encrypt(a, b.publicKey(), "", cipher));
    for (auto bad64 : {"AAAA=", "AAA?", "=XXX", "A===", "AB==", "AA=A"})
        assert(!decode64(bad64, strlen(bad64), plain));
    char author[65], id[65], previous[65] = {};
    uint64_t ts;
    for (bool self : {false, true}) {
        assert(Nip17::wrap(a, b.publicKey(), content, 1700000000, event, 8192, self));
        assert(Nip17::unwrap(self ? a : b, event.c_str(), event.size(), plain, author, id, ts));
        assert(!strcmp(author, a.publicKey()) && !strcmp(plain.c_str(), content) && ts == 1700000000);
        if (self)
            assert(!strcmp(id, previous));
        else
            strcpy(previous, id);
        assert(!Nip17::unwrap(x, event.c_str(), event.size(), plain, author, id, ts));
    }
    // A valid seal signed by a different key must not speak for the rumor author.
    Text rumor, seal;
    assert(build(a, Kinds::ChatMessage, 1700000000, content, tags, rumor, 8192, true));
    assert(Nip44::encrypt(x, b.publicKey(), rumor.c_str(), cipher));
    assert(signEvent(x, Kinds::Seal, 1699999900, cipher.c_str(), nullptr, seal));
    assert(Nip44::encrypt(a, b.publicKey(), seal.c_str(), cipher));
    assert(signEvent(a, Kinds::GiftWrap, 1699999800, cipher.c_str(), tags, event));
    assert(!Nip17::unwrap(b, event.c_str(), event.size(), plain, author, id, ts) && !plain);
    assert(!Nip17::wrap(a, b.publicKey(), std::string(8192, 'x').c_str(), 1700000000, event, 8192));
    // Verify JSON escaping and every possible TLS split of a valid event.
    assert(signEvent(a, 1, 1700000000, content, tags, event));
    auto bytes = frame(1, event.size());
    bytes.replace(bytes.size() - event.size(), event.size(), event.c_str());
    Pool p1;
    Config small;
    assert(p1.init(small));
    for (size_t cut = 1; cut < bytes.size(); ++cut) {
        Receiver sink;
        Reader rx;
        auto data = reinterpret_cast<const uint8_t *>(bytes.data());
        assert(rx.feed(p1, sink, 0, 0, data, cut) && !sink.count);
        assert(rx.feed(p1, sink, 0, 1, data + cut, bytes.size() - cut));
        assert(sink.count == 1 && verifyEvent(sink.bytes.data(), sink.bytes.size()));
    }
    // Ordered recent-ID history is bounded and permits new delivery after eviction.
    History recent;
    for (unsigned i = 0; i < 17; i++) {
        char h[65];
        uint8_t d[32] = {};
        d[0] = i;
        hex(d, 32, h);
        assert(!recent.seen(h) && recent.seen(h));
    }
    assert(!recent.seen(std::string(64, '0').c_str()));
#ifdef NOSTR_ENABLE_NIP04
    failEachAllocation([&] {
        Text out;
        return Nip04::encrypt(a, b.publicKey(), "fixture", out);
    });
    for (unsigned n = 0; n < 64; n++) {
        std::string value(n, 'z');
        assert(Nip04::encrypt(a, b.publicKey(), value.c_str(), cipher));
        assert(signEvent(a, 4, 1700000000, cipher.c_str(), tags, event));
        Parser parser(event.data(), event.size());
        Fields fields;
        Event e;
        assert(parser.event(e, fields) && Nip04::decrypt(b, e, plain) && value == plain.c_str());
        if (n == 16)
            failEachAllocation([&] {
                Text out;
                return Nip04::decrypt(b, e, out);
            });
    }
    for (const char *input :
         {"", "?iv=AA==", "AAAA?iv=!!!", "AAAA?iv=AA==", "AAAAAAAAAAAAAAAAAAAAAA==?iv=AA=="}) {
        assert(signEvent(a, 4, 1700000000, input, tags, event));
        Parser parser(event.data(), event.size());
        Fields fields;
        Event e;
        assert(parser.event(e, fields) && !Nip04::decrypt(b, e, plain) && !plain);
    }
    for (auto value : {"", " spaces \r\n", "0123456789abcdef", "你好"}) {
        assert(Nip04::encrypt(a, b.publicKey(), value, cipher));
        assert(signEvent(a, 4, 1700000000, cipher.c_str(), tags, event));
        Parser p(event.data(), event.size());
        Fields f;
        Event e;
        assert(p.event(e, f) && Nip04::decrypt(b, e, plain) && !strcmp(value, plain.c_str()));
        assert(!Nip04::decrypt(x, e, plain));
        e.sig = "";
        assert(!Nip04::decrypt(b, e, plain));
    }
#endif
    puts("Wire, JSON, event, encryption checks passed");
}
