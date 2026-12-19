#include "screen.h"
#include "detail/Wire.h"
using namespace Nostr;
using namespace Nostr::detail;
struct Trial : Sink {
    Pool pool;
    Socket s[3];
    Transport *t = nullptr;
    Config config{Profile::Psram};
    unsigned req = 0;
    void message(unsigned i, char *p, size_t n) override {
        if (!strncmp(p, "[\"EVENT\"", 8)) {
            ++lab::messages;
            Serial.printf("TEST,event,%u,%u\n", i, unsigned(n));
        }
    }
    void error(unsigned i, Error e) override {
        if (e == Error::Oversize)
            ++lab::drops;
        else
            ++lab::errors;
        Serial.printf("TEST,error,%u,%u\n", i, unsigned(e));
    }
    void start() {
        t = platform();
        if (!t || !pool.init(config)) {
            lab::stage = "Allocation failed";
            return;
        }
        config.caCertificate = LAB_CA;
        lab::stage = "WSS handshake";
        for (unsigned i = 0; i < 3; ++i) {
            char url[120];
            snprintf(url, sizeof url, "wss://" LAB_HOST ":18443/lab/%u?test=1", i);
            s[i].endpoint.parse(url);
            s[i].started = millis();
            s[i].link = Link::Connecting;
        }
    }
    void tick() {
        if (!t || !pool.buffers[2])
            return;
        for (unsigned i = 0; i < 3; i++) {
            Socket &sock = s[i];
            if (sock.link == Link::Idle)
                continue;
            if (!sock.pump(*t, pool, *this, i, config)) {
                error(i, Error::Disconnected);
                sock.close(*t, pool, i);
                lab::stage = "WSS failed";
            }
        }
        lab::connected = pool.stats.connected;
        lab::peakBytes = pool.stats.peakRx;
        if (lab::connected == 3 && !req) {
            ++req;
            lab::stage = "32 KiB WSS trial";
            const char *request = "[\"REQ\",\"base\",{\"kinds\":[1],\"limit\":1}]";
            for (auto &sock : s)
                sock.send(request, strlen(request), millis());
        }
        if (millis() > 48000) {
            for (unsigned i = 0; i < 3; i++)
                s[i].close(*t, pool, i);
            lab::connected = 0;
            lab::finish("Trial complete");
            while (true) {
                lab::stats();
                delay(5);
            }
        }
    }
};
Trial test;
void setup() {
    lab::start();
    test.start();
}
void loop() {
    test.tick();
    lab::stats();
    delay(1);
}
