Bitcoin Core libsecp256k1 v0.7.1, commit 1a53f4961f337b4d166c25fce72ef0dc88806618.
https://github.com/bitcoin-core/secp256k1/tree/v0.7.1
Unmodified upstream headers and three compilation units. MIT license in COPYING.
32-bit multiplication, verification window 4, signing comb 11/6.

Imported via lnbits/nsec-remote-signer at 0ec8551, lib/secp256k1.
The three upstream C sources have .inc extensions so Arduino only compiles
the configured wrappers. Enable ECDH in addition to Schnorr and x-only keys.
Test programs and unrelated build files are omitted.
