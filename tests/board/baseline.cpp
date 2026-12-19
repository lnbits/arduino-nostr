#include "screen.h"
#include <NostrRelayManager.h>
using namespace lab;
NostrRelayManager legacy;
NostrQueueProcessor unusedQueue;
static uint32_t started;
static int target;
void setup() {
    lab::start();
    legacy.setEventCallback(1, [](const std::string &, const char *) { ++messages; });
}
void loop() {
    if (!target || millis() - started >= 30000) {
        if (target)
            legacy.disconnect();
        if (target == 3) {
            stage = "Baseline complete";
            connected = 0;
            stats(true);
            while (true)
                delay(500);
        }
        ++target;
        stage = target == 1 ? "Baseline 1" : target == 2 ? "Baseline 2" : "Baseline 3";
        std::vector<String> urls;
        for (int i = 0; i < target; ++i)
            urls.push_back(String(LAB_HOST) + "/lab/" + String(i));
        legacy.setRelays(urls);
        connected = 0;
        legacy.connect([](WStype_t type, uint8_t *, size_t n) {
            if (type == WStype_CONNECTED)
                ++connected;
            if (type == WStype_DISCONNECTED && connected)
                --connected;
            if (type == WStype_ERROR)
                ++errors;
            if (type == WStype_TEXT)
                peakBytes = max(peakBytes, (uint32_t)n);
            stats(true);
        });
        legacy.setMinRelaysAndTimeout(target, 12000);
        for (int n = 0; n < 5; ++n)
            legacy.enqueueMessage("[\"REQ\",\"base\",{\"kinds\":[1],\"limit\":1}]");
        started = millis();
    }
    legacy.loop();
    legacy.broadcastEvents();
    stats();
    delay(1);
}
