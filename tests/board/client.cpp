#include "screen.h"
#include <Nostr.h>
SET_LOOP_TASK_STACK_SIZE(16384);
using namespace Nostr;
Nostr::Client client;
Key key, peer;
using lab::received;
static uint32_t &acks = lab::confirmed;
#ifndef LAB_DURATION
#define LAB_DURATION 90
#endif
static bool finished;
static unsigned lastCheck;
static void onNote(const Event &e, const char *url) {
    unsigned i = strstr(url, "/lab/1") ? 1 : strstr(url, "/lab/2") ? 2 : 0;
    ++received[i];
    if (strlen(e.content) > 30000)
        Serial.printf("TEST,verified,%u,%u\n", i, unsigned(strlen(e.content)));
}
static void onError(Error e, const char *) {
    if (e == Error::Oversize || e == Error::PoolFull)
        ++lab::drops;
    else
        ++lab::errors;
    Serial.printf("TEST,error,%u\n", unsigned(e));
}
static void onResult(const char *, const char *, Delivery result, const char *, Copy) {
    if (result == Delivery::Accepted)
        ++acks;
    else {
        ++lab::errors;
        Serial.printf("TEST,outcome,%u\n", unsigned(result));
    }
}
bool crypto() {
    Text wrapped, plain;
    char author[65], id[65];
    uint64_t timestamp = 0;
    return Nip17::wrap(key, peer.publicKey(), "LilyGo loopback", time(nullptr), wrapped) &&
           Nip17::unwrap(peer, wrapped.c_str(), wrapped.size(), plain, author, id, timestamp) &&
           !strcmp(plain.c_str(), "LilyGo loopback") && !strcmp(author, key.publicKey());
}
bool initClient() {
    RelayPool pool;
    Config cfg(Profile::Psram);
    cfg.caCertificate = LAB_CA;
    return key.generate() && peer.generate() && crypto() &&
           pool.primary("wss://" LAB_HOST ":18443/lab/0?test=1") &&
           pool.primary("wss://" LAB_HOST ":18443/lab/1?test=1") &&
           pool.primary("wss://" LAB_HOST ":18443/lab/2?test=1") && client.begin(pool, cfg) &&
           client.identity(key) && client.subscribe(Filter(Kinds::TextNote), onNote);
}
void setup() {
    lab::duration = LAB_DURATION;
    lab::start();
    lab::stage = "NIP-17 self-test";
    lab::stats(true);
    if (!initClient()) {
        ++lab::errors;
        lab::stage = "Setup failed";
        lab::stats(true);
        while (true)
            delay(500);
    }
    client.onError(onError);
    client.onDelivery(onResult);
    lab::stage = "Three WSS relays";
    lab::stats(true);
}
void loop() {
    if (finished) {
        lab::stats();
        delay(5);
        return;
    }
    client.loop();
    auto &s = client.stats();
    lab::connected = s.connected;
    lab::messages = s.delivered;
    lab::peakBytes = s.peakRx;
    if (millis() / 1000 + 12 < lab::duration && s.connected == 3 && s.delivered >= 3 &&
        !s.pendingResults && millis() - lastCheck > 10000) {
        lastCheck = millis();
        lab::stage = "NIP-17 self-test";
        lab::stats(true);
        if (!crypto() || !client.publishNote("Local development fixture"))
            ++lab::errors;
        else
            lab::expected += 3;
        lab::stage = "Verifying events";
        Serial.printf("TEST,progress,%u,%u,%u,%u,%u,%u\n", received[0], received[1], received[2], acks,
                      unsigned(s.liveRx), unsigned(s.liveTx));
    }
    lab::stats();
    if (millis() / 1000 >= lab::duration) {
        bool ok = !lab::errors && acks >= 3 && acks == lab::expected && !s.liveTx && s.connected == 3 &&
                  received[0] > 10 && received[1] > 10 && received[2] > 10 && s.peakRx >= 2 * 32768 &&
                  s.oversize > 0;
        lab::stage = ok ? "Checks passed" : "Check failed";
        Serial.printf("TEST,final,%u,%u,%u,%u,%u\n", ok, received[0], received[1], received[2], acks);
        lab::finish(lab::stage);
        client.end();
        finished = true;
    }
    delay(1);
}
