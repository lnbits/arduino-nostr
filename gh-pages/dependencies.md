# Boards and libraries

## ESP32 setup

Use an ESP32 with Wi-Fi and the Arduino framework. [ReadNote](https://lnbits.github.io/arduino-nostr/examples.md#readnote) runs on a standard ESP32 without a display, PSRAM or signing key.

| Tool | Configuration used by the examples |
| --- | --- |
| Arduino IDE | Install **esp32 by Espressif Systems 2.0.17** in Boards Manager, then select your board and port. |
| PlatformIO | Use `platform = platformio/espressif32@6.12.0` and `framework = arduino`. The example projects include these settings. |
| Serial Monitor | Set **115200 baud**. For native USB on the LilyGo S3, enable **USB CDC On Boot**. |

The ESP32 Arduino core provides Wi-Fi, TLS and the default certificate store. The examples set the clock over the network before connecting to a relay. If the clock fails to sync, check that the network allows access to the time service.

The Nostr library includes its WebSocket, JSON and signing code. You can run the examples without installing a separate WebSocket, JSON or Bitcoin library.

## LilyGo display

Only [LilyGoTDisplay](https://lnbits.github.io/arduino-nostr/projects.md#build-a-desk-display) needs **GFX Library for Arduino 1.4.7**. Install it in Library Manager when using Arduino IDE. The PlatformIO project includes the dependency.

Use the **LilyGo T-Display-S3** board setting with **OPI PSRAM** enabled for the 1.91-inch AMOLED Touch. The sketch uses the RM67162 controller on the 536 × 240 panel. The LCD version needs a different driver and pin map.

## Licenses and credits

Arduino Nostr uses the [MIT license](https://github.com/lnbits/arduino-nostr/blob/main/LICENSE). The distribution includes these components and their license notices.

* [Bitcoin Core libsecp256k1](https://github.com/bitcoin-core/secp256k1/tree/v0.7.1) provides signing, signature verification and shared secret derivation. See its [license](https://github.com/lnbits/arduino-nostr/blob/main/src/detail/secp/COPYING) and [source information](https://github.com/lnbits/arduino-nostr/blob/main/src/detail/secp/ORIGIN.md).
* The ChaCha20 implementation comes from the [LNbits remote signer](https://github.com/lnbits/nsec-remote-signer/tree/0ec8551/lib/nostr/nip44). See its [license](https://github.com/lnbits/arduino-nostr/blob/main/src/detail/chacha/LICENSE.md) and [adaptation notes](https://github.com/lnbits/arduino-nostr/blob/main/src/detail/chacha/ORIGIN.md).
* The display example uses [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) and [LilyGo’s AMOLED pin assignments](https://github.com/Xinyuan-LilyGO/LilyGo-AMOLED-Series).
