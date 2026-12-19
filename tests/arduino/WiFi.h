#pragma once
// Host stand-ins for the Arduino peripherals used by the example sketches. The actual
// sketch, desktop TLS transport, event handling and cryptography run unchanged.
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#define SET_LOOP_TASK_STACK_SIZE(bytes)
enum { WIFI_STA, WL_CONNECTED };
static struct {
    void mode(int) {}
    void begin(const char *, const char *) {}
    bool connected = true;
    unsigned retries = 0;
    int status() const { return connected ? WL_CONNECTED : 0; }
    bool reconnect() {
        ++retries;
        return true;
    }
    int signal = -55;
    int RSSI() const { return signal; }
} WiFi;
static struct {
    unsigned getFreeHeap() const { return 82144; }
} ESP;
static struct {
    std::string output;
    int next = -1;
    void begin(unsigned) {}
    int read() {
        int value = next;
        next = -1;
        return value;
    }
    void println(const char *line) { output += std::string(line) + "\n"; }
    template <typename... Args> void printf(const char *format, Args... args) {
        char line[256];
        std::snprintf(line, sizeof line, format, args...);
        output += line;
    }
} Serial;
static void configTime(int, int, const char *) {}
static unsigned long uptime = 48000;
static unsigned long millis() { return uptime; }
static void delay(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
