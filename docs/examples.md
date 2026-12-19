# Example sketches

Start with **ReadNote**. If it works, you have tested the network, clock, certificate trust and relay before introducing signing or encryption.

## Run a sketch

**Arduino IDE** — Install the Nostr ZIP in **Sketch → Include Library → Add .ZIP Library**. Open **File → Examples → Nostr** and save the chosen sketch in a private folder. Select the matching ESP32 board. Use Espressif's 2.0.17 core for the tested setup.

**PlatformIO** — Extract the chosen project ZIP, open its folder and edit `src/main.cpp`. It includes a matching library under `lib/Nostr`. Select `esp32dev` or `lilygo-t-display-s3` in `platformio.ini`. The display project offers only the LilyGo environment.

```sh
pio run -e esp32dev
pio device list
pio run -e esp32dev -t upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

Replace `PORT` with the port you verified. Uploading replaces the board's firmware. For an S3 change the environment name in both build commands. Set `ssid` and `password` in a local copy of every project. Keep test secrets out of shared code and firmware. Use different disposable identities when testing two devices.

## ReadNote

**Beginner · Read only.** [ReadNote.ino](../examples/ReadNote/ReadNote.ino) requests one stored note and keeps listening. Look for a URL, an author prefix and a short preview at 115200 baud. Set `notes.limit = 0` for live traffic only. Check the clock if the TLS handshake fails.

## SubscribeRequest

**Beginner · Read only.** [SubscribeRequest.ino](../examples/SubscribeRequest/SubscribeRequest.ino) monitors two primaries with one standby. Every ten seconds it reports connections, duplicates, drops and peak receive bytes. Start with the [relay monitor](projects.md#monitor-two-relays) to try an author filter and failover.

## LilyGoTDisplay

**Beginner · Read only.** [LilyGoTDisplay.ino](../examples/LilyGoTDisplay/LilyGoTDisplay.ino) targets the 536 × 240 AMOLED Touch. Install GFX Library for Arduino 1.4.7 in Arduino IDE. Enable OPI PSRAM. Tap to switch between the relay and device views. See the [display setup](projects.md#build-a-desk-display) if the panel stays dark.

## Simple

**Beginner · Optional public post.** [Simple.ino](../examples/Simple/Simple.ino) reads without a key. To post a public test note, choose a suitable relay, set `testSecretHex` and press **P** once. A delivery callback gives the event ID prefix and relay outcome. An unknown outcome means the event might have reached the relay.

## DeviceTelemetry

**Intermediate · Two devices.** [DeviceTelemetry.ino](../examples/DeviceTelemetry/DeviceTelemetry.ino) sends signed, encrypted device readings. Use the [pairing steps](projects.md#send-telemetry-between-esp32s) to set `relay`, `testSecretHex` and `peerHex`. Press **T** to send. Read the other board's serial monitor to confirm decryption.

## EncryptedEvent

**Intermediate · Application data.** [EncryptedEvent.ino](../examples/EncryptedEvent/EncryptedEvent.ino) uses NIP-44 to encrypt a kind 3000 event. Set `testSecretHex` and `recipient` to the local secret and the other party's hex public key respectively. Press **E** to send. A matching receiver prints a confirmation without printing the plaintext. Restrict the filter's author before using received data.

## PrivateMessages

**Intermediate · Private text.** [PrivateMessages.ino](../examples/PrivateMessages/PrivateMessages.ino) sends one-to-one NIP-17 messages. Set `testSecretHex` and `recipient`. Both parties need signed kind 10050 inbox lists visible to the discovery relay. Monitor your listed inbox to receive. Press **D** to send. Check both recipient and sender-copy results. See [inbox discovery](index.md#encryption-and-authentication).

## RelayAuth

**Intermediate · Relay identity.** [RelayAuth.ino](../examples/RelayAuth/RelayAuth.ino) demonstrates a NIP-42 challenge. Choose your test relay and `testSecretHex`. Leave `approve` false to observe a challenge without signing. After deciding to disclose this identity to that URL, set `approve` true and upload again. Relays that do not challenge clients may simply deliver notes.

## LegacyNip04

**Legacy · Compatibility only.** [LegacyNip04.ino](../examples/LegacyNip04/LegacyNip04.ino) talks to older kind 4 peers. The PlatformIO download enables this module. Arduino users need the [library-wide compiler setting](migration.md#private-messaging). The default build prints a disabled message. When enabled, set `testSecretHex` and `recipient` and press **E**. Prefer NIP-44 or NIP-17 for new applications.
