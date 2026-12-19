#pragma once
#include <Nostr.h>
// NIP-44 v2, keys 1 and 2, nonce 1, plaintext "a". Also checked with nostr-tools 2.26.1.
inline bool nip44Vector() {
    Nostr::Key test;
    Nostr::Text plain;
    return test.load("0000000000000000000000000000000000000000000000000000000000000001") &&
           Nostr::Nip44::decrypt(
               test, "c6047f9441ed7d6d3045406e95c07cd85c778e4b8cef3ca7abac09b95c709ee5",
               "AgAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABee0G5VSK0/"
               "9YypIObAtDKfYEAjD35uVkHyB0F4DwrcNaCXlCWZKaArsGrY6M9wnuTMxWfp1RTN9Xga8no+kF5Vsb",
               plain) &&
           !strcmp(plain.c_str(), "a");
}
