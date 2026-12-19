# Arduino Nostr v2

Read Nostr events, publish notes and exchange private messages from an ESP32 sketch over secure WebSockets. The same C++ core runs on a computer.

**Development build.** The standard ESP32 passed the six-hour lab test. The three-relay ESP32-S3 run met the memory limits but failed the delivery and recovery checks. See [hardware measurements](https://lnbits.github.io/arduino-nostr/results.md#six-hour-hardware-results) before choosing a profile.

## What's new in v2

`Nostr::Client` replaces the 0.2.x relay manager and message queue. The [migration guide](https://lnbits.github.io/arduino-nostr/migration.md) maps the old API to the new one.

* **ESP32 builds** no longer require `links2004/WebSockets`, `ArduinoJson` or `uBitcoin`. V2 handles WebSocket framing and JSON parsing directly, bundles Bitcoin Core’s [libsecp256k1](https://lnbits.github.io/arduino-nostr/dependencies.md) and uses Mbed TLS from the ESP32 core.
* **Fragmented WebSocket messages** are reassembled before parsing. The default limit per complete message is 8 KiB on Standard and 32 KiB on PSRAM. If memory permits, use `Config::maxMessage` to [raise the limit to 256 KiB](https://lnbits.github.io/arduino-nostr/api.md#relay-pool-and-wire-limits).
* **Event callbacks** receive a parsed `Nostr::Event` after the client verifies the event ID and Schnorr signature and checks your filter.
* **Relay pools** restore subscriptions after a disconnect and can switch to a backup relay. When you publish, [`onDelivery`](https://lnbits.github.io/arduino-nostr/api.md#publishing) reports a separate result for each relay.
* **Private messages** use [NIP-17 with NIP-44 encryption](https://lnbits.github.io/arduino-nostr/api.md#encryption-and-authentication). You can also [enable NIP-42 authentication](https://lnbits.github.io/arduino-nostr/examples.md#relayauth) for individual relays.

## Read a public note

You need an ESP32, Wi-Fi with Internet access and Arduino IDE. No signing key is required.

1. In Boards Manager install **esp32 by Espressif Systems 2.0.17**. Select your board and serial port.
2. Install the library ZIP using **Sketch → Include Library → Add .ZIP Library**. For a source checkout, copy the folder containing `library.properties` and `src` into your sketchbook’s `libraries` directory. Remove older copies of Nostr and reopen the IDE.
3. Open **File → Examples → Nostr → ReadNote**. Save a local copy and set `ssid` and `password` in that copy. Keep it private.
4. Upload and open Serial Monitor at **115200 baud**. Allow time for Wi-Fi and clock synchronization. You should see a relay URL, eight characters of an author’s public key and a note preview. Public content comes from other people.
5. Change `notes.limit` from `1` to `0` to request only live events. A quiet relay may take time to produce a result.

The [complete sketch](https://lnbits.github.io/arduino-nostr/examples.md#readnote) calls `nostr.begin(relay)`, installs an error callback, subscribes with a `Nostr::Filter` and calls `nostr.loop()` every pass. A successful `begin` reserves local resources. Check `nostr.stats().connected` for open connections.

PlatformIO users can copy the library into `lib/Nostr`, select `platform = platformio/espressif32@6.12.0` and `framework = arduino`, and use a sketch as `src/main.ino`.

## Choose the memory profile

| Setting | Active relays | Default complete message | Receive storage |
| --- | ---: | ---: | --- |
| Default `Nostr::Profile::Standard` | 2 | 8 KiB | One shared full-size buffer |
| `Nostr::Profile::Psram` | 3 | 32 KiB | Three external buffers totalling 96 KiB |

The limit includes tags, signatures, envelopes and encryption overhead. Each connection can also receive short messages up to 512 bytes without taking a large buffer. If the pool is full, the library skips that message, reports the source and continues. A board with PSRAM still needs internal memory for TLS, Wi-Fi and the loop stack.

`begin()` reserves the entire selected receive pool, even with a single relay. On the PSRAM profile this requests 98,307 external bytes including three string terminators. `stats().reservedRx` reports the 98,304 payload bytes. `end()` releases the pool. Choose Standard for a small sketch on either board, or lower `Config::maxMessage` before starting. See [allocation details](https://lnbits.github.io/arduino-nostr/api.md#relay-pool-and-wire-limits).

Enable external RAM in the board settings for the PSRAM profile. The tested T-Display-S3 AMOLED Touch has 8 MiB of OPI PSRAM and 16 MiB of flash. The examples use a 16 KiB Arduino loop stack. See the [API and limits](https://lnbits.github.io/arduino-nostr/api.md) before increasing buffers or adding work in callbacks.

For repeated encrypted exchanges, each `Nostr::Key` caches two peer keys by default. The first successful exchange allocates 160 bytes of internal RAM on the tested ESP32 boards, plus allocator overhead. Signing or reading public notes alone uses no cache storage. Use `key.setPeerCacheSize(0)` to disable it. See [peer caching](https://lnbits.github.io/arduino-nostr/api.md#repeated-exchanges-with-a-peer) for expiry and cleanup.

## Examples

The [project guide](https://lnbits.github.io/arduino-nostr/projects.md) covers a relay monitor, a desk display and a pair of ESP32s exchanging encrypted readings. The [sketch guide](https://lnbits.github.io/arduino-nostr/examples.md) lists the settings, controls and expected output for each project.

| Sketch | What to try |
| --- | --- |
| [ReadNote](https://lnbits.github.io/arduino-nostr/examples.md#readnote) | Read a public note, change the history limit and inspect connection errors. |
| [Simple](https://lnbits.github.io/arduino-nostr/examples.md#simple) | Read by default. With a disposable identity, type **P** in Serial Monitor to publish one public note. |
| [SubscribeRequest](https://lnbits.github.io/arduino-nostr/examples.md#subscriberequest) | Set two primaries, a backup and a catch-up limit. Watch duplicates and memory counters. |
| [LilyGoTDisplay](https://lnbits.github.io/arduino-nostr/examples.md#lilygotdisplay) | Install **GFX Library for Arduino 1.4.7**. On a 1.91 inch AMOLED Touch, tap to switch between Nostr statistics and memory, uptime and Wi-Fi signal in dBm. |
| [RelayAuth](https://lnbits.github.io/arduino-nostr/examples.md#relayauth) | Grant NIP-42 permission only to a relay and identity you have chosen. The default is off. |
| [EncryptedEvent](https://lnbits.github.io/arduino-nostr/examples.md#encryptedevent) | Use NIP-44 for a signed application event. Type **E** to publish. |
| [DeviceTelemetry](https://lnbits.github.io/arduino-nostr/examples.md#devicetelemetry) | Pair two ESP32s and send encrypted Wi-Fi, uptime and free heap readings. Press **T** for one report. |
| [PrivateMessages](https://lnbits.github.io/arduino-nostr/examples.md#privatemessages) | Set up an inbox and send a NIP-17 private text with **D**. |
| [LegacyNip04](https://lnbits.github.io/arduino-nostr/examples.md#legacynip04) | Explicitly enable deprecated kind 4 support to talk to an older peer. |

Signing examples accept a 64-character lowercase hexadecimal secret. Use disposable identities for experiments. Compiled sketches can expose embedded secrets. Keep real account keys out of examples and credentials out of version control.

## Troubleshooting

| Observation | Next check |
| --- | --- |
| Missing `Nostr.h` or an old class name | Check the installation folder and remove duplicate versions. Use `Nostr::Client` alongside Arduino's `Client`. |
| Clock sync failed | Check access to the time service. Certificate checks require an accurate clock. |
| No events | Inspect the URL, connection count, history limit, author and relay authentication policy. |
| Skipped messages | Inspect `oversize`, `exhausted`, `invalid`, `timeouts` and `gaps`. Reduce concurrency or use a supported PSRAM configuration. |
| Black LilyGo screen | Check the model. This example drives the 536 × 240 AMOLED panel. The 320 × 170 LCD has different wiring. |

## Development

Run **`tools/check.sh`** for native tests, the relay simulator and an independent local WSS exchange. No ESP32 is needed. See [testing and release checks](https://lnbits.github.io/arduino-nostr/testing.md), [the API reference](https://lnbits.github.io/arduino-nostr/api.md) and [source licenses](https://lnbits.github.io/arduino-nostr/dependencies.md).
