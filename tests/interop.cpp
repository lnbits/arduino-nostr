#include "Nostr.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>

using namespace Nostr;
static int incoming, confirmed, notes, denied;
static int publicReceipts;
#ifdef NOSTR_ENABLE_NIP04
static const Key *legacyKey;
static int legacyValid, legacyInvalid;
static void legacyMessage(const Event &e, const char *) {
    Text plain;
    if (Nip04::decrypt(*legacyKey, e, plain)) {
        assert(!strcmp(plain.c_str(), "legacy reply"));
        ++legacyValid;
    } else {
        assert(!plain);
        ++legacyInvalid;
    }
}
#endif
static void onDelivery(const char *, const char *, Delivery outcome, const char *, Copy c) {
    if (outcome != Delivery::Accepted)
        std::cerr << "Delivery status=" << int(outcome) << " copy=" << int(c)
                  << " disconnects=" << denied << " notes=" << notes << " messages=" << incoming
                  << std::endl;
    assert(outcome == Delivery::Accepted);
    if (c != Copy::Public)
        ++confirmed;
    else
        ++publicReceipts;
}
static void onNote(const Event &, const char *) { ++notes; }
static void got(const char *, const char *text, uint64_t) {
    assert(!strcmp(text, "from nostr-tools 🔑"));
    ++incoming;
}
static void onError(Error e, const char *) {
    if (e == Error::Disconnected)
        ++denied;
    if (e != Error::Disconnected && e != Error::Gap)
        std::cerr << "unexpected error " << int(e) << " disconnects=" << denied << std::endl;
}
int main(int argc, char **argv) {
    assert(argc == 6);
    std::ifstream ca(argv[1]);
    std::string pem((std::istreambuf_iterator<char>(ca)), {});
    assert(!pem.empty());
    Config cfg;
    cfg.caCertificate = pem.c_str();
    cfg.timeoutMs = 3000;
    Key key;
    assert(key.load((std::string(63, '0') + "1").c_str()));
    Client c;
    bool negative = !strcmp(argv[4], "reject");
    if (!strcmp(argv[5], "roots"))
        cfg.caCertificate = nullptr;
    assert(c.begin(argv[2], cfg));
    c.onError(onError);
    c.onDelivery(onDelivery);
    assert(c.identity(key) && c.listenDirect(got) && c.subscribe(Filter(), onNote));
#ifdef NOSTR_ENABLE_NIP04
    legacyKey = &key;
    assert(c.subscribe(Filter(Kinds::LegacyDM), legacyMessage));
    bool legacySent = false;
#endif
    bool sent = false;
    auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
        c.loop();
        if (negative) {
            assert(!c.stats().connected);
            if (denied)
                return 0;
        } else if (incoming && !sent) {
            assert(c.sendDirectMessage(argv[3], "from Arduino Nostr 🔑"));
            sent = true;
        } else if (confirmed == 2 && notes == 1 && c.stats().connected == 1) {
            assert(incoming == 2 && c.stats().duplicates >= 1);
#ifdef NOSTR_ENABLE_NIP04
            if (!legacySent) {
                const char *tag[] = {"p", argv[3], nullptr};
                Tag tags[] = {tag, nullptr};
                Text cipher, json;
                assert(Nip04::encrypt(key, argv[3], "legacy request", cipher));
                assert(signEvent(key, Kinds::LegacyDM, 1700000000, cipher.c_str(), tags, json));
                assert(c.publish(json.c_str()));
                legacySent = true;
            }
            if (!publicReceipts)
                continue;
            assert(legacyValid == 1 && legacyInvalid == 2);
#endif
            std::cout << "Verified incoming rumor, dedup, two outbound copies and uninterrupted "
                         "primary subscription\n";
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::cerr << "Timeout notes=" << notes << " incoming=" << incoming << " receipts=" << confirmed
              << " disconnects=" << denied << std::endl;
    return 1;
}
