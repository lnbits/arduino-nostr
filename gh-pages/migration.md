# Moving from 0.2.x to v2

Use a copy of the old sketch while migrating. V2 removes the 0.2.x classes. Start from a working v2 example and bring over your application logic.

| Old code | V2 change |
| --- | --- |
| `NostrRelayManager.h`, `NostrRequestOptions.h`, `NostrEvent.h` | Include `Nostr.h`. Use `Nostr::Client nostr;` at file scope. Qualify the name because Arduino also defines `Client`. |
| `setRelays`, `connect`, bare hostname or host/path | Give `begin` one complete `wss://` URL or a `Nostr::RelayPool`. Paths, queries and explicit ports are retained. Set the clock before connecting. |
| Three simultaneous relays and a minimum connection count | Choose two `primary` entries and a `backup` on standard boards. For three simultaneous primaries use `Nostr::Config(Nostr::Profile::Psram)`. Check each add and `begin`. |
| `NostrRequestOptions` and pointer/count fields | Use `kind`, `author`, `id`, `tag`, `tagValue`, `since`, `until` and `limit`. Subscription copies the constraints. Each filter supports one exact value per field. Split lists into subscriptions, accounting for independent duplicate histories. |
| `setEventCallback` and `requestEvents` | `subscribe(filter, callback)` returns a handle. A callback receives a verified `const Nostr::Event &` and relay URL. Use `unsubscribe` to stop it. Kind numbers and protocol commands are separate. |
| Raw callbacks and `performEventAction` | Use `event.content`, `event.pubkey`, `event.createdAt`, `event.kind` and `event.hasTag`. Copy anything you keep. The old unrestricted raw command dispatcher is removed. |
| `loop`, `broadcastEvents` and the extra queue | Call `nostr.loop()` frequently. Remove user queues, blocking delays and manual reconnect calls. Keep callbacks short. |
| `getNote`, `enqueueMessage` and `broadcastEvent` | Attach a `Nostr::Key` with `identity` then use `publishNote`. For custom events call `signEvent` and `publish`. One in-flight job shares a signed payload. Check the immediate boolean and handle each `onDelivery` result. |
| `broadcastEventToRelay` | Pass the exact active URL to `publish` or `publishNote`. A backup cannot inherit another relay’s publish. |
| `setMinRelaysAndTimeout` | Decide when to submit using `stats().connected`. Decide success from each relay receipt. Timeouts after a write can mean unknown delivery. |
| `getEncryptedDm`, `decryptDm` | Prefer `sendDirectMessage` and `listenDirect`. For an old peer opt in to `Nip04` explicitly. |
| `setLogging` and raw serial payloads | Use `onError`, `onDelivery` and `stats`. Avoid logging credentials, private messages or raw signed requests. |

## Migrate the original sketches

* [Simple](https://lnbits.github.io/arduino-nostr/examples.md#simple) starts as a public reader. Give it a disposable key to enable deliberate publishing. Watch for an accepted result for each intended relay. Move previous kind 4 handling into the legacy example if needed.
* [SubscribeRequest](https://lnbits.github.io/arduino-nostr/examples.md#subscriberequest) copies filters and restores them automatically. Choose a backup explicitly. Set `deduplicate = false` only if every relay copy matters. A zero `limit` means disconnection can lose messages. The old example contained apparent Wi-Fi credentials. Rotate any still-active password from that version.
* [LilyGoTDisplay](https://lnbits.github.io/arduino-nostr/examples.md#lilygotdisplay) uses the 1.91 inch T-Display-S3 AMOLED Touch. Select **LilyGo T-Display-S3**, enable OPI PSRAM and USB CDC, and install GFX Library for Arduino 1.4.7. Tap to change pages. Copy the `onNote` logic into your original display driver for an LCD or a different panel.

## Private messaging

For NIP-17, publish a kind 10050 inbox list from a compatible Nostr client for each test identity. Configure receiving relays as monitored primaries and use a discovery relay that can return the signed lists. Sender and recipient copies have separate results. Acceptance of the sender copy cannot establish recipient delivery. Discovery grants no permission to reveal your identity with NIP-42.

For an older device set `build_flags = -DNOSTR_ENABLE_NIP04` in PlatformIO. With Arduino CLI use `--build-property compiler.cpp.extra_flags=-DNOSTR_ENABLE_NIP04` when compiling the sketch and library. A `#define` in the sketch alone does not change the library build. Run [LegacyNip04](https://lnbits.github.io/arduino-nostr/examples.md#legacynip04). The boolean decrypt result distinguishes invalid input from valid empty plaintext.

## Before replacing a deployed build

1. Run `tools/check.sh` and, for legacy use, `LEGACY=ON BUILD_DIR=build-legacy tools/check.sh`.
2. Test the first public note, reconnect, targeted publish and cancellation with disposable accounts on controlled relays. Simulate loss of the acknowledgement after a write.
3. Compare minimum internal RAM, largest block, stack margin and maximum message size under the real workload. Confirm that a skipped message never reaches a callback.
4. Compare the board and dependencies against the [recorded measurements](https://lnbits.github.io/arduino-nostr/results.md). Keep the previous application and configuration available until the new build is qualified.
