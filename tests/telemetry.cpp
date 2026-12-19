#include <cassert>
#include <algorithm>
#include <iostream>
#include "../examples/DeviceTelemetry/DeviceTelemetry.ino"

// Each process is one board. Keep the two sensors distinct so a loopback to
// the sender cannot be mistaken for a successful reading from its peer.
int main(int argc, char **argv) {
    assert(argc == 7);
    const unsigned downtime = std::stoul(argv[5]);
    const unsigned outages = std::stoul(argv[4]);
    const bool silent = std::string(argv[6]) == "silent";
    const unsigned disconnects = silent ? 0 : outages;
    const unsigned attempts = outages + 2;
    const std::string secret = std::string(63, '0') + argv[2];
    WiFi.signal = *argv[2] == '1' ? -54 : -61;
    ssid = "loopback";
    relay = argv[1];
    testSecretHex = secret.c_str();
    peerHex = argv[3];
    WiFi.connected = false;
    uptime = 0;
    setup();
    assert(configured && !ready);
    uptime += 29999;
    loop();
    assert(!ready && WiFi.retries == 0);
    ++uptime;
    loop();
    loop();
    assert(!ready && WiFi.retries == 1);
    WiFi.connected = true;
    uptime = 48000;
    loop();
    assert(ready && maintainWifi());
    // A second radio interruption crosses the 32-bit millis() wrap.
    uptime = UINT32_MAX - 10000;
    assert(maintainWifi());
    WiFi.connected = false;
    uptime = 19998;
    assert(!maintainWifi() && WiFi.retries == 1);
    ++uptime;
    assert(!maintainWifi() && WiFi.retries == 2);
    assert(!maintainWifi() && WiFi.retries == 2);
    WiFi.connected = true;
    uptime = 48000;
    assert(maintainWifi());
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto deadline = start + std::chrono::seconds(25);
    unsigned sent = 0;
    while (Clock::now() < deadline) {
        const auto &stats = nostr.stats();
        // The two invalid events gate each round until both subscriptions
        // exist again. After the last outage send two readings as usual.
        if (sent < attempts && !stats.pendingResults &&
            stats.invalid == 2 * (1 + std::min(sent, disconnects))) {
            Serial.next = 'T';
            ++sent;
        }
        loop();
        if (sent == attempts && !stats.pendingResults && stats.duplicates == attempts)
            break;
    }
    std::cout << Serial.output << std::flush;
    const auto &stats = nostr.stats();
    assert(sent == attempts && !stats.pendingResults && stats.invalid == 2 * (1 + disconnects));
    assert(stats.delivered == attempts && stats.duplicates == attempts);
    const std::string expected = "Peer " + std::string(peerHex, 8) +
                                 "  uptime=48s rssi=" + (WiFi.signal == -54 ? "-61" : "-54") +
                                 "dBm heap=82144B";
    auto count = [](const std::string &line) {
        unsigned n = 0;
        for (size_t pos = 0; (pos = Serial.output.find(line, pos)) != std::string::npos;
             pos += line.size())
            ++n;
        return n;
    };
    assert(count(expected) == attempts);
    assert(count("Relay accepted ") == 2);
    assert(count("Delivery is unknown.") == outages);
    assert(count("Waiting for relay.") == disconnects);
    assert(count("Connected. Press T") == 1 + disconnects);
    assert(!count("Reading skipped."));
    if (silent) {
        assert(!stats.reconnects && Clock::now() - start >= std::chrono::seconds(15));
    }
    if (downtime) {
        assert(Clock::now() - start >= std::chrono::milliseconds(downtime));
        assert(stats.reconnects > outages); // At least one attempt while the listener was down.
    }
    nostr.end();
}
