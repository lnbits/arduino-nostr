#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include "lab.h"
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
#include "panel.h"
#endif
namespace lab {
static const unsigned ram = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
static uint32_t previous, peakGap, connected, messages, errors, drops, peakBytes;
static uint32_t confirmed, expected, received[3], duration, elapsed, cycles;
static uint32_t reservedRx;
static int signalDbm;
static const char *stage = "Boot";
struct Device {
    unsigned available, low, largest, external, stack;
};
static Device device;
static bool frozen;
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
static Arduino_Canvas canvas(536, 240, &lcd);
static bool devicePage, ready;
inline void draw() {
    if (!ready)
        return;
    const uint16_t aqua = 0x573f, green = 0x5f30, muted = 0x9d36, amber = 0xfd88;
    const uint16_t accent = errors ? amber : (frozen ? green : aqua);
    canvas.fillScreen(BLACK);
    canvas.setTextSize(2);
    canvas.setTextWrap(false);
    canvas.setTextColor(accent);
    canvas.setCursor(12, 8);
    canvas.print(stage);
    canvas.setTextColor(WHITE);
    canvas.setCursor(396, 8);
    canvas.printf("%02u:%02u:%02u", elapsed / 3600, elapsed / 60 % 60, elapsed % 60);
    canvas.fillRect(12, 32, 510, 3, 0x18e4);
    if (duration)
        canvas.fillRect(12, 32, min(510U, unsigned(uint64_t(elapsed) * 510 / duration)), 3, accent);
    auto metric = [&](int row, int col, const char *label, uint32_t value, const char *unit,
                      uint16_t color) {
        int x = 12 + col * 262, y = 46 + row * 55;
        canvas.setTextSize(2);
        canvas.setCursor(x, y);
        canvas.setTextColor(muted);
        canvas.print(label);
        canvas.setTextSize(3);
        canvas.setTextColor(color);
        canvas.setCursor(x, y + 19);
        canvas.printf("%u%s", value, unit);
    };
    if (devicePage) {
        metric(0, 0, "Internal free", device.available, " B", WHITE);
        metric(0, 1, "Internal low", device.low, " B", WHITE);
        metric(1, 0, "Largest block", device.largest, " B", WHITE);
        metric(1, 1, "PSRAM free", device.external / 1024, " KiB", aqua);
        metric(2, 0, "Stack margin", device.stack, " B", device.stack < 2048 ? amber : green);
        metric(2, 1, "Longest poll gap", peakGap, " ms", WHITE);
    } else {
        metric(0, 0, frozen ? "Relays at finish" : "Relays online", connected, "", aqua);
        metric(0, 1, "Verified events", messages, "", WHITE);
        metric(1, 0, "Publish ACKs", confirmed, "", confirmed == expected ? green : amber);
        metric(1, 1, "Peak receive", peakBytes, " B", WHITE);
        metric(2, 0, "Expected drops", drops, "", muted);
        metric(2, 1, "Failures", errors, "", errors ? amber : green);
    }
    canvas.setTextSize(2);
    canvas.setTextColor(aqua);
    canvas.setCursor(12, 219);
    canvas.print(devicePage ? "Device 2/2   Tap for Nostr" : "Nostr 1/2    Tap for device");
    canvas.setCursor(340, 219);
    if (devicePage) {
        if (signalDbm)
            canvas.printf("Wi-Fi %d dBm", signalDbm);
        else
            canvas.print("Wi-Fi offline");
    }
    if (!devicePage && reservedRx)
        canvas.printf("Pool %u KiB", reservedRx / 1024);
    canvas.flush();
}
#endif
inline void stats(bool force = false) {
    uint32_t now = millis();
    static uint32_t last;
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
    if (frozen && now - last >= 1000) {
        last = now;
        signalDbm = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
        if (devicePage)
            draw();
    }
    if (tapped()) {
        devicePage = !devicePage;
        Serial.printf("TEST,page,%s\n", devicePage ? "device" : "nostr");
        draw();
    }
#endif
    if (frozen)
        return;
    if (previous)
        peakGap = max(peakGap, now - previous);
    previous = now;
    if (!force && now - last < 1000)
        return;
    last = now;
    elapsed = now / 1000;
    // A station may stop retrying after its access point goes away. A retry
    // must never reset the test clock, erase a failure or hide a disconnect.
    static uint32_t lastWifi = 0;
    const bool joined = WiFi.status() == WL_CONNECTED;
    signalDbm = joined ? WiFi.RSSI() : 0;
    if (joined)
        lastWifi = now;
    else if (now - lastWifi >= 30000) {
        lastWifi = now;
        Serial.println("TEST,wifi_retry");
        WiFi.reconnect();
    }
    device = {unsigned(heap_caps_get_free_size(ram)), unsigned(heap_caps_get_minimum_free_size(ram)),
              unsigned(heap_caps_get_largest_free_block(ram)), ESP.getFreePsram(),
              unsigned(uxTaskGetStackHighWaterMark(nullptr))};
    Serial.printf("LAB,%u,%s,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n", now, stage, connected, messages,
                  errors, device.available, device.low, device.largest, device.external, device.stack,
                  peakGap, peakBytes, drops, confirmed, expected);
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
    draw();
#endif
}
inline void finish(const char *status) {
    stage = status;
    stats(true);
    frozen = true;
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
    draw();
#endif
}
inline void start() {
    Serial.begin(115200);
#ifdef ARDUINO_LILYGO_T_DISPLAY_S3
    ready = startPanel() && psramFound() && canvas.begin(GFX_SKIP_OUTPUT_BEGIN);
    Serial.printf("TEST,display,%d,touch,%d\n", ready, chip);
    if (!ready) {
        stage = "Display or PSRAM failed";
        while (true) {
            stats();
            delay(20);
        }
    }
#endif
    stage = "Connecting Wi-Fi";
    stats(true);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    WiFi.begin(LAB_SSID, LAB_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        stats();
        delay(20);
    }
    Serial.printf("TEST,radio,%d,%d\n", int(WiFi.channel()), int(WiFi.RSSI()));
    // Local fixture clock only. Public examples use network time.
    timeval t = {LAB_TIME, 0};
    settimeofday(&t, nullptr);
    previous = peakGap = 0;
    stage = "Ready";
    stats(true);
}
} // namespace lab
