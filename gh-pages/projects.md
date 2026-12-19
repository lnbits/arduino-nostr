# Project ideas

Choose a project by what you want to observe. All three use the same client loop. Start with a read-only project to check Wi-Fi and relay access before adding a key.

## Monitor two relays

Use [SubscribeRequest](https://lnbits.github.io/arduino-nostr/examples.md#subscriberequest) on a standard ESP32 to watch a feed from two places. The sketch configures two active relays and an explicit backup.

1. Set Wi-Fi credentials in a private copy. Choose three distinct WSS URLs. No private key is needed.
2. Set `notes.author` to a test publisher’s 64-character hex public key. Open Serial Monitor at 115200 baud.
3. Send one note from that publisher to both active relays. The callback should print one preview. The duplicate count should rise when the second copy arrives.
4. If you control a test relay, stop one primary. Watch for a disconnect, a backup connection and live updates. A catch-up request cannot recover events the replacement relay never received.

For a notification light, set a flag inside `onNote` and update the LED from `loop()`. Choose a GPIO appropriate for your board. Avoid delays in the callback.

## Build a desk display

[LilyGoTDisplay](https://lnbits.github.io/arduino-nostr/examples.md#lilygotdisplay) shows activity without needing a computer. Use the 1.91 inch T-Display-S3 AMOLED Touch with OPI PSRAM enabled.

1. Install GFX Library for Arduino 1.4.7. Select LilyGo T-Display-S3 and enable USB CDC on boot. The PlatformIO display project supplies the display dependency and board settings.
2. Add Wi-Fi credentials and upload. The Nostr page shows connected relays, verified events, the latest author prefix and the reserved pool.
3. Tap for free heap, PSRAM, uptime and Wi-Fi strength. A reading of −50 dBm indicates a stronger signal than −80 dBm. An offline label means the station has no connection.
4. To show one person's activity, set an author filter before subscribing. Copy short fields into your own buffer during the callback and draw from the main loop.

The display and telemetry sketches retry Wi-Fi every 30 seconds if the board loses its network after setup. The Nostr client independently reconnects relay sockets as the network returns.

The public sketch needs no key. The separate [hardware lab](https://lnbits.github.io/arduino-nostr/testing.md#controlled-board-lab) uses a private relay and shows additional counters.

## Send telemetry between ESP32s

[DeviceTelemetry](https://lnbits.github.io/arduino-nostr/examples.md#devicetelemetry) works with two standard boards, two S3s or one of each. It reports uptime, Wi-Fi strength and free heap without an external sensor. The same sketch runs at both ends.

If you have no boards connected, [run both ends on a computer](https://lnbits.github.io/arduino-nostr/testing.md#try-telemetry-without-boards) using the local test relay.

| Setting | Board A | Board B |
| --- | --- | --- |
| `testSecretHex` | A's disposable private key | B's different disposable private key |
| `peerHex` | B's public key | A's public key |
| `relay` | Same trusted WSS relay | Same trusted WSS relay |
| `reportIntervalMs` | 0 for manual, 60000 for every minute | 0 to receive and send manually |

1. Use a test relay that accepts the pair's application-defined kind 24981. Set the Wi-Fi credentials, relay and local secret in each copy. Leave `peerHex` empty for the first upload. Each board prints its public key.
2. Exchange only the public keys. Set `peerHex`, upload again and wait for both serial monitors to show a connection.
3. Press **T** on A. A should log the relay response. B should print a line similar to `Peer ab12cd34  uptime=48s rssi=-54dBm heap=82144B`. Check B to confirm delivery.
4. Set A's interval to `60000` to send one reading per minute. Replace the text assembled in `sendReading()` with your sensor value. Keep the peer key object alive between sends to reuse the conversation key.

The sender encrypts a reading with NIP-44, includes the recipient's public key in a `p` tag and signs the event. The receiver selects the expected author and recipient, verifies the event and authenticates the payload. Keys, tags and timestamps are visible to the relay. The sketch intentionally displays data only. Do not execute received text as commands.

This is a live stream. [NIP-01](https://github.com/nostr-protocol/nips/blob/master/01.md) puts kind 24981 in the ephemeral range. Relay policies vary and the receiver must be online. If A reports acceptance but B stays quiet, check the public keys, the relay policy and both clocks. Try **T** again after B connects.

### Leave the sensor running

* Call `nostr.loop()` on every pass. Schedule sampling with `millis()` so a sensor read does not block relay traffic.
* Keep the next sample independent of the previous result. `DeliveryUnknown` means the previous reading may have arrived. The example waits for the next sample and skips a send if one is still pending.
* Track the time of the last verified reading on the receiver. Mark an old value as stale, even if a relay is connected. After an outage the next periodic reading can take a full sample interval.
* Test a restart of the access point with both devices running. Check that both resume sending and receiving. Also boot with Wi-Fi unavailable. This sketch retries Wi-Fi every 30 seconds and waits for network time before starting the relay client.

Wi-Fi signal strength describes the link to the access point. Even a strong signal can coincide with an unreachable relay. Use the [internet interruption tests](https://lnbits.github.io/arduino-nostr/testing.md#simulate-a-short-internet-outage) to compare a refused connection with a connected relay that stops replying.

The [desktop recovery test](https://lnbits.github.io/arduino-nostr/testing.md#try-telemetry-without-boards) shows what the sender and receiver print when the relay delivers an event and disconnects before acknowledging it.
