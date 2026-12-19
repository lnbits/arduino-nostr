// Controlled hardware workload. All keys here are disposable public fixtures.
#include "screen.h"
#include "../DirectProgress.h"
#include "../vector.h"
#include <Nostr.h>
#include <detail/PeerKey.h>
SET_LOOP_TASK_STACK_SIZE(16384);
#ifndef LAB_DURATION
#define LAB_DURATION 120
#endif
// Exercise both directions of failover during the two-minute preflight.
static constexpr uint32_t switchInterval = LAB_DURATION == 120 ? 55 : 600;
static constexpr uint32_t inboxInterval = LAB_DURATION == 120 ? 7000 : 60000;
static constexpr uint32_t quietAfterInbox = LAB_DURATION == 120 ? 3000 : 8000;
#ifdef LAB_STANDARD
#define ROOT "wss://" LAB_HOST ":18444/standard"
static constexpr unsigned slots = 2;
static constexpr auto profile = Nostr::Profile::Standard;
#else
#define ROOT "wss://" LAB_HOST ":18444/psram"
static constexpr unsigned slots = 3;
static constexpr auto profile = Nostr::Profile::Psram;
#endif
static const char *peer = "c6047f9441ed7d6d3045406e95c07cd85c778e4b8cef3ca7abac09b95c709ee5";
static Nostr::Client client;
static Nostr::Key key;
static lab::DirectProgress direct;
static uint32_t incoming, lastSend, lastDM, lastNote, started;
static uint32_t maxText, acceptedNotes, expectedNotes;
static uint32_t switchAt, recovered, maxRecovery;
static bool backupActive, disconnectSeen;
static bool stopped;
// Only synthetic identities. Time the payload APIs separately from WSS and signing.
static bool benchmark() {
    Nostr::Key a, b;
    if (!a.load("0000000000000000000000000000000000000000000000000000000000000001") ||
        !b.load("0000000000000000000000000000000000000000000000000000000000000002"))
        return false;
    char data[257];
    memset(data, 'x', sizeof data - 1);
    data[256] = 0;
    Serial.printf("TEST,cache_entry,%u\n", unsigned(sizeof(Nostr::detail::PeerEntry)));
    for (int mode = 1; mode >= 0; --mode) {
        if (!mode && (!a.setPeerCacheSize(0) || !b.setPeerCacheSize(0)))
            return false;
        for (unsigned i = 0; i < 16; ++i) {
            Nostr::Text cipher, clear;
            const uint32_t t = micros();
            if (!Nostr::Nip44::encrypt(a, b.publicKey(), data, cipher))
                return false;
            const uint32_t mid = micros();
            if (!Nostr::Nip44::decrypt(b, a.publicKey(), cipher.c_str(), clear))
                return false;
            const uint32_t end = micros();
            if (clear.size() != 256 || memcmp(clear.c_str(), data, 256))
                return false;
            Serial.printf("TEST,crypto_us,%d,%u,%u,%u\n", mode, i, mid - t, end - mid);
            lab::stats();
            delay(1);
        }
    }
    return true;
}
static void onEvent(const Nostr::Event &e, const char *url) {
    unsigned n = url[strlen(url) - 1] - '0';
    const bool backup = !strcmp(url, ROOT "/backup");
    if (backup)
        n = 1;
    if (n == 1 && switchAt && disconnectSeen && backup != backupActive) {
        uint32_t elapsed = millis() - switchAt;
        maxRecovery = max(maxRecovery, elapsed);
        Serial.printf("TEST,recovered,%u,%u,%u\n", ++recovered, backup, elapsed);
        switchAt = 0;
        backupActive = backup;
        disconnectSeen = false;
    }
    if (n < slots)
        ++lab::received[n];
    ++lab::messages;
    lastNote = millis();
    if (e.kind != 1)
        ++lab::errors;
}
static void onMessage(const char *who, const char *content, uint64_t) {
    if (strcmp(who, peer) || strcmp(content, "nostr-tools to board"))
        ++lab::errors;
    else
        ++incoming;
    Serial.printf("TEST,inbound,%u\n", incoming);
}
static void error(Nostr::Error e, const char *url) {
    if (e == Nostr::Error::Disconnected && switchAt && !disconnectSeen &&
        !strcmp(url, backupActive ? ROOT "/backup" : ROOT "/1")) {
        disconnectSeen = true;
        return;
    }
    if (e == Nostr::Error::Oversize || e == Nostr::Error::PoolFull)
        ++lab::drops;
    else {
        ++lab::errors;
        Serial.printf("TEST,failure,%u\n", unsigned(e));
    }
}
static void ack(const char *url, const char *, Nostr::Delivery status, const char *, Nostr::Copy copy) {
    direct.record(url, status, copy);
    if (status != Nostr::Delivery::Accepted) {
        ++lab::errors;
        Serial.printf("TEST,delivery,%d\n", int(status));
        return;
    }
    if (copy == Nostr::Copy::Recipient) {
        if (strcmp(url, ROOT "/inbox"))
            ++lab::errors;
    } else if (copy == Nostr::Copy::Sender) {
        if (strcmp(url, ROOT "/0"))
            ++lab::errors;
    } else
        ++acceptedNotes;
    ++lab::confirmed;
}
static bool measure(size_t limit) {
    Nostr::Text source, wrap;
    size_t low = 0, high = limit;
    // Keep TLS sockets moving between trials and restart poll timing afterwards.
    while (low + 1 < high) {
        source.reset();
        wrap.reset();
        client.loop();
        lab::stats();
        size_t n = (low + high) / 2;
        if (!source.resize(n))
            return false;
        memset(source.data(), 'a', n);
        if (Nostr::Nip17::wrap(key, peer, source.c_str(), time(nullptr), wrap, limit - 10))
            low = n;
        else
            high = n;
    }
    if (!low || !source.resize(low))
        return false;
    memset(source.data(), 'a', low);
    if (!Nostr::Nip17::wrap(key, peer, source.c_str(), time(nullptr), wrap, limit - 10))
        return false;
    maxText = low;
    Serial.printf("TEST,private_limit,%u,%u,%u\n", unsigned(low), unsigned(wrap.size() + 10),
                  unsigned(limit));
    return true;
}
static bool prepare() {
    Nostr::Config cfg(profile);
    cfg.caCertificate = LAB_CA;
    Nostr::RelayPool relays;
    if (!relays.primary(ROOT "/0") || !relays.primary(ROOT "/1") ||
        (slots == 3 && !relays.primary(ROOT "/2")) || !relays.backup(ROOT "/backup"))
        return false;
    if (!key.load("0000000000000000000000000000000000000000000000000000000000000001") || !nip44Vector())
        return false;
    const unsigned before = ESP.getFreePsram();
    if (!client.begin(relays, cfg))
        return false;
    lab::reservedRx = client.stats().reservedRx;
    Serial.printf("TEST,rx_pool,%u,%u,%u\n", lab::reservedRx, before, ESP.getFreePsram());
    if (lab::reservedRx != (slots == 3 ? 98304u : 8192u) || !client.identity(key) ||
        !client.allowAuth(ROOT "/0", key.publicKey()))
        return false;
    client.onError(error);
    client.onDelivery(ack);
    return client.listenDirect(onMessage) && client.subscribe(Nostr::Filter(), onEvent);
}
static void done(bool ok) {
    Serial.printf("TEST,final,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", ok, lab::received[0], lab::received[1],
                  lab::received[2], incoming, direct.recipient, direct.sender, acceptedNotes,
                  lab::confirmed, lab::expected);
    lab::finish(ok ? "Checks passed" : "Check failed");
    client.end();
    stopped = true;
}
void setup() {
    lab::duration = LAB_DURATION;
    lab::start();
    lab::stage = "NIP-44 benchmark";
    lab::stats(true);
    if (!benchmark() || !prepare()) {
        ++lab::errors;
        done(false);
        return;
    }
    started = millis();
    lastNote = lastDM = lastSend = started;
    lab::stage = "Relay authentication";
}
void loop() {
    if (stopped) {
        lab::stats();
        delay(5);
        return;
    }
    client.loop();
    auto &s = client.stats();
    uint32_t now = millis(), age = (now - started) / 1000;
    lab::peakBytes = s.peakRx;
    lab::connected = s.connected;
    // First test all monitoring slots together. An inbox switch deliberately takes
    // one of them offline and can otherwise interrupt every overlap in a short run.
    if (!maxText && age >= 45) {
        ++lab::errors;
        Serial.println("TEST,setup_timeout");
        done(false);
        return;
    }
    if (s.connected == slots && incoming && !maxText) {
        lab::stage = "Receive overlap";
        if (slots == 3 ? s.peakRx < 98304u : s.peakRx < 8192u || !s.exhausted) {
            lab::stats();
            delay(1);
            return;
        }
        Serial.printf("TEST,overlap,%u,%u\n", unsigned(s.peakRx), s.exhausted);
        lab::stage = "Private message size";
        lab::stats(true);
        if (!measure(slots == 3 ? 32768 : 8192)) {
            ++lab::errors;
            done(false);
            return;
        }
        Serial.printf("TEST,measurement_gap,%u\n", lab::peakGap);
        lab::previous = millis();
        lab::peakGap = 0;
        lab::stage = "Verifying events";
        started = lastSend = lastDM = lastNote = millis();
        Serial.printf("TEST,start,%u,%u,%u\n", started, LAB_DURATION, ESP.getPsramSize());
        Serial.printf("TEST,schedule,%u,%u\n", switchInterval, inboxInterval);
        return;
    }
    if (maxText && !switchAt && s.connected == slots && age + 30 < LAB_DURATION && !s.pendingResults &&
        !direct.waiting) {
        if (age >= 25 + recovered * switchInterval) {
            if (client.publishNote("lab switch", backupActive ? ROOT "/backup" : ROOT "/1", 1)) {
                switchAt = now;
                ++expectedNotes;
                ++lab::expected;
            } else
                ++lab::errors;
        } else if (!direct.started || now - lastDM > inboxInterval) {
            lab::stage = "Inbox switch";
            if (client.sendDirectMessage(peer, "board to nostr-tools")) {
                lastDM = now;
                lab::expected += 2;
                direct.begin();
            } else
                ++lab::errors;
        } else if (now - lastSend > 15000 && now - lastDM > quietAfterInbox) {
            if (client.publishNote("Local test")) {
                expectedNotes += slots;
                lab::expected += slots;
                lastSend = now;
            } else
                ++lab::errors;
        }
    }
    if (!direct.waiting)
        lab::stage = "Verifying events";
    if (switchAt)
        lab::stage = backupActive ? "Restore primary" : "Promote backup";
    if (maxText && age > 0 && age % 60 == 0) {
        static uint32_t lastReport = 0;
        if (lastReport != age) {
            lastReport = age;
            Serial.printf("TEST,rssi,%u,%d\n", age / 60, lab::signalDbm);
            Serial.printf("TEST,minute,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", age / 60, lab::received[0],
                          lab::received[1], lab::received[2], direct.sender, direct.recipient,
                          s.duplicates, s.oversize, s.exhausted);
        }
    }
    if (now - lastNote > 40000) {
        ++lab::errors;
        lastNote = now;
    }
    lab::stats();
    if (age >= LAB_DURATION) {
        bool ok = !lab::errors && lab::connected == slots && lab::expected == lab::confirmed &&
                  incoming == 1 && direct.passed() && acceptedNotes == expectedNotes && expectedNotes &&
                  s.duplicates && s.oversize && (slots == 3 ? !s.exhausted : s.exhausted > 0) &&
                  s.peakRx >= (slots == 3 ? 98304u : 8192u) && recovered && !switchAt &&
                  maxRecovery <= 15000 && lab::peakGap <= 2000 && lab::device.low >= 32768 &&
                  lab::device.largest >= 16384 && lab::device.stack >= 2048;
        for (unsigned i = 0; i < slots; i++)
            ok = ok && lab::received[i] >= 5;
        done(ok);
    }
    delay(1);
}
