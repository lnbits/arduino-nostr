# Arduino Nostr for ESP32

Read public notes, publish updates and exchange private messages from an ESP32 using Arduino IDE or PlatformIO. Start with **ReadNote**. It needs Wi-Fi and internet access but no Nostr account or private key.

[Arduino library ZIP](https://lnbits.github.io/arduino-nostr/downloads/Nostr-2.0.0.zip) · [ReadNote for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/ReadNote-PlatformIO.zip)

## Read a public note

A Nostr relay is a server that passes events between clients. The [ReadNote sketch](https://lnbits.github.io/arduino-nostr/examples.md#readnote) connects to one relay over a secure WebSocket, requests one recent note and listens for new ones.

### Arduino IDE

1. Install **esp32 by Espressif Systems 2.0.17** in Boards Manager. Select your board and port.
2. Choose **Sketch → Include Library → Add .ZIP Library** and select the Nostr library ZIP. If you downloaded the source instead, copy the folder containing `library.properties` and `src/` into your sketchbook’s `libraries/` directory as `Nostr`. Reopen the IDE.
3. Open **File → Examples → Nostr → ReadNote**. Save a private copy, fill in `ssid` and `password`, then upload it.

### PlatformIO

1. Extract the **ReadNote** PlatformIO project and open the folder containing `platformio.ini`. The project includes the library.
2. Set `ssid` and `password` in `src/main.cpp`. Choose `esp32dev` for a generic ESP32 or `lilygo-t-display-s3` for the LilyGo S3, then upload. See [PlatformIO commands and setup from source](https://lnbits.github.io/arduino-nostr/examples.md#platformio).

### Check the output

Open Serial Monitor at **115200 baud**. After Wi-Fi and clock sync, each line shows the relay address, the first eight characters of the author’s public key and a preview of the note. A quiet relay may take a while to respond.

To receive only new notes, change `notes.limit = 1` to `notes.limit = 0` and upload again. In your own sketch, keep calling `nostr.loop()` on every pass through `loop()` so the client can receive messages and reconnect.

## Choose an example

| What you want to do | Sketch |
| --- | --- |
| Read a public note without a key | [ReadNote](https://lnbits.github.io/arduino-nostr/examples.md#readnote) |
| Publish a note from Serial Monitor | [Simple](https://lnbits.github.io/arduino-nostr/examples.md#simple) |
| Monitor two relays and configure a backup | [SubscribeRequest](https://lnbits.github.io/arduino-nostr/examples.md#subscriberequest) |
| Display relay activity and Wi-Fi strength on an AMOLED touchscreen | [LilyGoTDisplay](https://lnbits.github.io/arduino-nostr/examples.md#lilygotdisplay) |
| Send encrypted readings between two boards | [DeviceTelemetry](https://lnbits.github.io/arduino-nostr/examples.md#devicetelemetry) |
| Send and receive private text messages with NIP-17 | [PrivateMessages](https://lnbits.github.io/arduino-nostr/examples.md#privatemessages) |
| Encrypt a custom event with NIP-44 | [EncryptedEvent](https://lnbits.github.io/arduino-nostr/examples.md#encryptedevent) |
| Authenticate to a chosen relay with NIP-42 | [RelayAuth](https://lnbits.github.io/arduino-nostr/examples.md#relayauth) |
| Talk to an older client that requires NIP-04 | [LegacyNip04](https://lnbits.github.io/arduino-nostr/examples.md#legacynip04) |

See the [example guide](https://lnbits.github.io/arduino-nostr/examples.md) for controls and expected output, or follow the [project guides](https://lnbits.github.io/arduino-nostr/projects.md) to build a relay monitor, desk display or sensor link.

**Keep credentials private.** Use disposable keys for signing examples. Anyone with the sketch or firmware may be able to recover an embedded secret.

## Choose a memory profile

Start with **Standard**. Choose **PSRAM** if you need a third active relay or larger messages and your board has external RAM enabled.

| Profile | Max active relays | Default message limit | Receive buffers |
| --- | ---: | ---: | --- |
| Standard | 2 | 8 KiB | One shared buffer |
| PSRAM | 3 | 32 KiB | Three external buffers, 96 KiB total |

`nostr.begin(relay)` uses Standard, even on a board with PSRAM. To switch, declare `Nostr::Config config(Nostr::Profile::Psram);` before the call and use `nostr.begin(relay, config)`.

The client reserves the full receive pool at startup, even for one relay. The limit covers the whole message, including tags, signatures and encryption. Fragmented messages are reassembled automatically. If a message is too large or all suitable buffers are busy, the client skips that message and reports an error. See [buffer sizes and limits](https://lnbits.github.io/arduino-nostr/api.md#relay-pool-and-wire-limits).

## Troubleshooting

| What you see | What to check |
| --- | --- |
| Missing `Nostr.h` or an old class name | Check for duplicate library installations. For an older sketch, follow the [v2 migration guide](https://lnbits.github.io/arduino-nostr/migration.md). |
| Wi-Fi or clock sync failed | Check the network name, password and internet access, then reset the board. The clock must be set before the secure connection opens. |
| No notes appear | Try a relay that allows public reads. Check the history limit and any author filter. `nostr.stats().connected` gives the number of open connections. |
| A relay error number | Look up the code in [Diagnostics](https://lnbits.github.io/arduino-nostr/api.md#diagnostics). |
| Blank LilyGo screen | Check the [display model and board settings](https://lnbits.github.io/arduino-nostr/dependencies.md#lilygo-display). |

See the [API reference](https://lnbits.github.io/arduino-nostr/api.md), [upgrade guide for v2](https://lnbits.github.io/arduino-nostr/migration.md) and [boards, libraries and licenses](https://lnbits.github.io/arduino-nostr/dependencies.md).
