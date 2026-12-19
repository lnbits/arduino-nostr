# Example sketches

Start with **ReadNote** to check Wi-Fi and relay access without a key. Each example includes an Arduino sketch and a PlatformIO project. Use Serial Monitor at **115200 baud**.

## Run a sketch

### Arduino IDE

Install the Nostr ZIP using **Sketch → Include Library → Add .ZIP Library**. Open **File → Examples → Nostr**, choose a sketch and save a private copy. Set `ssid` and `password`, select your [board and port](dependencies.md#esp32-setup) and upload.

### PlatformIO

Open the extracted project folder and set `ssid` and `password` in `src/main.cpp`. Each ZIP includes the matching library under `lib/Nostr`. Choose the environment for your board in `platformio.ini` or use the commands below.

```sh
pio run -e esp32dev
pio device list
pio run -e esp32dev -t upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

Replace `PORT` with your board’s port. For the LilyGo S3, replace `esp32dev` with `lilygo-t-display-s3` in both build commands. The display project supports only the LilyGo.

If you have the repository source, create an Arduino project for your board with `platform = platformio/espressif32@6.12.0`. Copy `library.json` and `src/` into `lib/Nostr/` and place the chosen sketch in the project’s `src/` as `main.ino`. The [display example](dependencies.md#lilygo-display) needs one extra library.

### Keys and relay responses

Keep Wi-Fi settings and private keys out of shared sketches and firmware. For signing, use a disposable private key in `testSecretHex`. Fields such as `peerHex` and `recipient` take the other party’s **public** key. Use 64 lowercase hexadecimal characters for each key.

Some sketches print a numbered `outcome` after publishing. **0** means accepted by the relay, **1** rejected, **2** unsent and **3** delivery unknown. A missing acknowledgement can mean the relay received the message but its reply was lost. Check [delivery results](index.md#publishing) before retrying. For messages such as `reported code 7`, use the separate [error codes](index.md#diagnostics).

## ReadNote

**Read only.** [ReadNote.ino](../examples/ReadNote/ReadNote.ino) requests one stored note and keeps listening. Look for a URL, an author prefix and a short preview at 115200 baud. Set `notes.limit = 0` for live traffic only. Check the clock if the TLS handshake fails.

## SubscribeRequest

**Read only.** [SubscribeRequest.ino](../examples/SubscribeRequest/SubscribeRequest.ino) monitors two primaries with one standby. Every ten seconds it reports connections, duplicates, drops and peak receive bytes. Start with the [relay monitor](projects.md#monitor-two-relays) to try an author filter and failover.

## LilyGoTDisplay

**Read only.** [LilyGoTDisplay.ino](../examples/LilyGoTDisplay/LilyGoTDisplay.ino) targets the 536 × 240 AMOLED Touch. Install GFX Library for Arduino 1.4.7 in Arduino IDE. Enable OPI PSRAM. Tap to switch between the relay and device views. See the [display setup](projects.md#build-a-desk-display) if the panel stays dark.

## Simple

**Optional public post.** [Simple.ino](../examples/Simple/Simple.ino) reads without a key. To post a public test note, choose a suitable relay, set `testSecretHex` and press **P** once. Look for `outcome 0` alongside the event ID prefix.

## DeviceTelemetry

**Two devices.** [DeviceTelemetry.ino](../examples/DeviceTelemetry/DeviceTelemetry.ino) sends signed, encrypted device readings. Use the [pairing steps](projects.md#send-telemetry-between-esp32s) to set `relay`, `testSecretHex` and `peerHex`. Press **T** to send. Read the other board's serial monitor to confirm decryption.

## EncryptedEvent

**Application data.** [EncryptedEvent.ino](../examples/EncryptedEvent/EncryptedEvent.ino) uses NIP-44 to encrypt a kind 3000 event. Set `testSecretHex` and `recipient` on both boards. Press **E** to send. A matching receiver prints a confirmation without printing the plaintext. Restrict the filter's author before using received data.

## PrivateMessages

**Private text.** [PrivateMessages.ino](../examples/PrivateMessages/PrivateMessages.ino) sends one-to-one NIP-17 messages. Set `testSecretHex` and the recipient's hex public key in `recipient`. Both parties need signed kind 10050 inbox lists visible to the discovery relay. Monitor your listed inbox to receive. See [inbox discovery](index.md#encryption-and-authentication).

Press **D** once. Serial Monitor shows the result for the recipient's copy, then your sender copy. If the client cannot find a recipient inbox, neither copy is sent. Check the recipient's inbox list. If only the sender copy fails, the recipient's relay may already have accepted the message.

Wait for the next **Press D** prompt. The sketch ignores extra requests while busy. If you see `delivery unknown`, it leaves the decision to send another message to you.

## RelayAuth

**Relay identity.** [RelayAuth.ino](../examples/RelayAuth/RelayAuth.ino) demonstrates a NIP-42 challenge. Choose your test relay and `testSecretHex`. Leave `approve` false. A challenge should produce error 9 without signing. After deciding to disclose this identity to that URL, set `approve` true and upload again. Relays that do not challenge clients may simply deliver notes.

## LegacyNip04

**Legacy compatibility.** [LegacyNip04.ino](../examples/LegacyNip04/LegacyNip04.ino) talks to older kind 4 peers. The PlatformIO download enables this module. Arduino users need the [library-wide compiler setting](migration.md#private-messaging). The default build prints a disabled message. When enabled, set `testSecretHex` and `recipient` and press **E**. Prefer NIP-44 or NIP-17 for new applications.
