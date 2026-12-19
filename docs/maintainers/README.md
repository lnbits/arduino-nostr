# Maintaining Arduino Nostr

This directory is part of the public source repository. The [user guides](../../README.md) and examples ship separately from the development records here. Keep private configuration, firmware and unfiltered logs outside Git.

| Task | Guide |
| --- | --- |
| Run the desktop tests and simulator | [Set up the host toolchain](testing.md#desktop) and [replay a workload](testing.md#replay-and-memory) |
| Build the examples and package | [Compile and package](testing.md#compile-and-package) |
| Check an ESP32 build | [Controlled board lab](testing.md#controlled-board-lab) and [continuous qualification](testing.md#final-continuous-qualification) |
| Compare measured builds | [Hardware results, memory trends and coverage](results/README.md) |
| Update the site and downloads | [Documentation workflow](generating-docs.md) |

The Arduino adapter and desktop simulator use the same C++ library. The simulator can reproduce transport and memory pressure with synthetic events. Use a board to measure the actual heap, TLS buffers and loop stack.

## Implementation and source history

* The project retains its [MIT license](../../LICENSE). The 0.2.0 baseline is commit `6ee395d`. Its raw AES, queue and relay code have been retired.
* [Bitcoin Core libsecp256k1 v0.7.1](https://github.com/bitcoin-core/secp256k1/tree/v0.7.1) comes from the [reference signer](https://github.com/lnbits/nsec-remote-signer/tree/0ec8551/lib/secp256k1). See [COPYING](../../src/detail/secp/COPYING), [origin](../../src/detail/secp/ORIGIN.md) and [build options](../../src/detail/secp/config.h). The adapter enables ECDH, x-only keys and Schnorr. Keep upstream files separate from wrappers when updating.
* The ChaCha20 implementation was adapted from [the signer’s NIP-44 module](https://github.com/lnbits/nsec-remote-signer/tree/0ec8551/lib/nostr/nip44). Its [license](../../src/detail/chacha/LICENSE.md) and [change note](../../src/detail/chacha/ORIGIN.md) accompany the code. The Nostr protocol, JSON, memory, scheduler and framing layers are implemented in this repository.
* The ESP32 adapter uses [Mbed TLS](https://mbed-tls.readthedocs.io/projects/api/en/v2.28.6/api/file/ssl_8h/), the [ESP-IDF certificate bundle](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/protocols/esp_crt_bundle.html) or a supplied PEM, hardware randomness and ESP-IDF heap APIs supplied by Arduino-ESP32 2.0.17. The host adapter uses OpenSSL. The display test and LilyGo sketch use [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) 1.4.7. The board pin map follows [LilyGo’s AMOLED documentation](https://github.com/Xinyuan-LilyGO/LilyGo-AMOLED-Series).
* [nostr-tools](https://github.com/nbd-wtf/nostr-tools) and [ws](https://github.com/websockets/ws) are test-only dependencies. The source checkout pins them in `tests/relay/package-lock.json`. Firmware and public library packages exclude them.
* Native tests include 35 valid and eight invalid conversation-key cases plus ten decryption fixtures from the [NIP-44 v2 vectors](https://github.com/paulmillr/nip44/blob/main/nip44.vectors.json), using the signer's copy at `0ec8551`. The original JSON digest is recorded in `tests/nip44_cases.h`.

Protocol references include [NIP-01](https://github.com/nostr-protocol/nips/blob/master/01.md), [NIP-42](https://github.com/nostr-protocol/nips/blob/master/42.md), [NIP-44](https://github.com/nostr-protocol/nips/blob/master/44.md), [NIP-17](https://github.com/nostr-protocol/nips/blob/master/17.md), [NIP-59](https://github.com/nostr-protocol/nips/blob/master/59.md) and the [deprecated NIP-04](https://github.com/nostr-protocol/nips/blob/master/04.md).

## Reference signer performance changes

The [signer cache](https://github.com/lnbits/nsec-remote-signer/blob/0ec8551/lib/nostr/crypto_cache.cpp) informed the five-minute expiry and least-recently-used eviction policy. V2 keeps a small cache per identity. It avoids the signer's global table of private-key objects. Each `Key` holds its own validated secret and public key. NIP-44 entries retain the extracted conversation key. Legacy AES entries are separate. The signing adapter reuses a preallocated, randomized secp256k1 context.

The parser works in the bounded receive buffer. The writer streams canonical data to the hash function. Encryption expands Base64 in place. The [measurements](results/README.md) compare v2 with caching enabled and disabled on the same hardware.
