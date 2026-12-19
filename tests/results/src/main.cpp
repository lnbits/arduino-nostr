// Standalone offline summary. Show the strict verdict on every page.
#include <Arduino.h>
struct Summary {
    unsigned hours, relays, events, receipts, peakRx, drops, errors, recoveries;
    unsigned minimum, largest, psramKiB, stack, pollGap, recovery;
    int signal;
    bool passed;
    unsigned expected;
};
#include "soak_results.h"

#ifdef SHOW_RESULTS
#include "../../board/panel.h"
static Arduino_Canvas canvas(536, 240, &lcd);
static unsigned page = 0;
static bool panelReady, dimmed;
static uint32_t activity;
static void brightness(uint8_t level) {
    bus.beginWrite();
    bus.writeC8D8(RM67162_BRIGHTNESS, level);
    bus.endWrite();
}
static void draw() {
    const Summary &s = results[page / 2];
    const bool device = page % 2;
    const uint16_t aqua = 0x573f, status = s.passed ? 0x5f30 : 0xfd88, muted = 0x9d36;
    canvas.fillScreen(BLACK);
    canvas.setTextSize(2);
    canvas.setTextWrap(false);
    canvas.setTextColor(WHITE);
    canvas.setCursor(12, 8);
    canvas.printf("%s  /  %s", page < 2 ? "ESP32-S3" : "ESP32", device ? "Device" : "Nostr");
    canvas.setTextColor(status);
    canvas.setCursor(270, 8);
    canvas.printf("%uh %s  %u error%s", s.hours, s.passed ? "passed" : "FAILED", s.errors,
                  s.errors == 1 ? "" : "s");
    canvas.fillRect(12, 32, 510, 3, status);
    auto metric = [&](int row, int col, const char *label, unsigned value, const char *unit) {
        int x = 12 + col * 262, y = 46 + row * 55;
        canvas.setTextSize(2);
        canvas.setCursor(x, y);
        canvas.setTextColor(muted);
        canvas.print(label);
        canvas.setTextSize(3);
        canvas.setCursor(x, y + 19);
        canvas.setTextColor(col ? aqua : WHITE);
        canvas.printf("%u%s", value, unit);
    };
    if (device) {
        metric(0, 0, "Lowest free RAM", s.minimum, " B");
        metric(0, 1, "Min largest block", s.largest, " B");
        metric(1, 0, "Stack margin", s.stack, " B");
        metric(1, 1, "PSRAM at finish", s.psramKiB, " KiB");
        metric(2, 0, "Longest poll gap", s.pollGap, " ms");
        metric(2, 1, "Longest recovery", s.recovery, " ms");
    } else {
        metric(0, 0, "Relays at finish", s.relays, "");
        metric(0, 1, "Verified events", s.events, "");
        char total[14];
        snprintf(total, sizeof total, "/%u", s.expected);
        metric(1, 0, "Publish ACKs", s.receipts, total);
        metric(1, 1, "Peak receive", s.peakRx, " B");
        metric(2, 0, "Expected drops", s.drops, "");
        metric(2, 1, "Planned recoveries", s.recoveries, "");
    }
    canvas.setTextSize(2);
    canvas.setTextColor(aqua);
    canvas.setCursor(12, 219);
    canvas.printf("Report %u/4   Tap for next", page + 1);
    canvas.setCursor(330, 219);
    if (s.signal)
        canvas.printf("Last RSSI %d dBm", s.signal);
    canvas.flush();
}
#endif

void setup() {
    Serial.begin(115200);
#ifdef SHOW_RESULTS
    panelReady = startPanel() && psramFound() && canvas.begin(GFX_SKIP_OUTPUT_BEGIN);
    if (panelReady)
        draw();
    activity = millis();
#endif
}

void loop() {
    static uint32_t last;
    static bool first = true;
    if (first || millis() - last >= 10000) {
        last = millis();
        first = false;
#ifdef SHOW_RESULTS
        const Summary &s = results[0];
        Serial.printf("REPORT,panel,%u,touch,%d\n", unsigned(panelReady), chip);
#else
        const Summary &s = results[1];
#endif
        Serial.printf(
            "REPORT,%uh,%s,events,%u,receipts,%u/%u,errors,%u,recoveries,%u,minRAM,%u,block,%u,"
            "lastRSSI,%d\n",
            s.hours, s.passed ? "passed" : "FAILED", s.events, s.receipts, s.expected, s.errors,
            s.recoveries, s.minimum, s.largest, s.signal);
    }
#ifdef SHOW_RESULTS
    if (panelReady && tapped()) {
        activity = millis();
        brightness(170);
        if (!dimmed)
            page = (page + 1) % 4;
        dimmed = false;
        draw();
    }
    if (panelReady && !dimmed && millis() - activity >= 90000) {
        brightness(35);
        dimmed = true;
    }
#endif
    delay(10);
}
