#include <cassert>
#include <iostream>
#include "../examples/PrivateMessages/PrivateMessages.ino"

// Exercise the sketch via the same serial input a user would type. The local
// relay controls which inboxes exist and which publishes get an OK.
int main(int argc, char **argv) {
    assert(argc == 3);
    const std::string secret = std::string(63, '0') + "1";
    ssid = "loopback";
    relay = argv[1];
    testSecretHex = secret.c_str();
    setup();
    auto pressD = [] {
        Serial.next = 'D';
        loop();
    };
    pressD(); // The default blank recipient cannot start a send.
    assert(!sending && Serial.output.find("Check recipient") != std::string::npos);
    recipient = argv[2];
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(30);
    auto attempt = [&](const char *first, const char *second) {
        Serial.output.clear();
        pressD();
        assert(sending && !nostr.stats().pendingResults);
        pressD(); // Discovery is in progress even though no receipt is pending yet.
        assert(sending && Serial.output.find("Still sending") != std::string::npos);
        while (sending && Clock::now() < deadline)
            loop();
        std::cout << Serial.output << std::flush;
        assert(!sending && !nostr.stats().pendingResults);
        assert(Serial.output.find("Press D to send a new message.") != std::string::npos);
        const auto a = Serial.output.find(first);
        assert(a != std::string::npos);
        if (second) {
            const auto b = Serial.output.find(second);
            assert(b != std::string::npos && a < b);
        } else {
            assert(Serial.output.find("Sender copy") == std::string::npos);
        }
        assert(Serial.output.find("Test message") == std::string::npos);
    };
    attempt("Recipient copy accepted", "Sender copy delivery unknown");
    attempt("Recipient copy not sent. No inbox found.", nullptr);
    attempt("Recipient copy rejected", "Sender copy accepted");
    attempt("Recipient copy accepted", "Sender copy not sent. No inbox found.");

    // A keypress during the last callback still belongs to the busy interval.
    nostr.onDelivery([](const char *url, const char *id, Nostr::Delivery status,
                        const char *reason, Nostr::Copy copy) {
        if (copy == Nostr::Copy::Sender)
            Serial.next = 'D';
        onResult(url, id, status, reason, copy);
    });
    attempt("Recipient copy accepted", "Sender copy accepted");
    loop();
    assert(!sending);
    nostr.end();
}
