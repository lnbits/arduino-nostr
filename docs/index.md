# Arduino Nostr API

[Start with a sketch](../README.md) · [Public header](../src/Nostr.h) · [Migration](migration.md) · [Boards and libraries](dependencies.md)

## Client lifecycle

Use one long-lived `Nostr::Client`. Your sketch manages Wi-Fi and sets the clock. The client manages relay connections, subscriptions and reconnects.

1. In `setup()`, call `nostr.begin(relay)` after the clock is set. A false result means the configuration or memory allocation failed. A true result means the client is ready to start connecting.
2. Register `onError` and any delivery callbacks. Subscribe to the events you want.
3. Call `nostr.loop()` frequently from the same task. Check `nostr.stats().connected` for the number of open relay connections. Keep callbacks short so network traffic can progress.

See [ReadNote](../examples/ReadNote/ReadNote.ino) for a complete sketch. To stop sending, call `nostr.cancel()`. To close all connections and release the client, call `nostr.end()`. Use both outside callbacks.

### Lifetimes

| Data | Owner and lifetime |
| --- | --- |
| Relay URLs and filters | Copied by `begin` and `subscribe`. Safe to create in `setup`. |
| Callback arguments, tags and relay reasons | Borrowed until the callback returns. Copy only the data the application needs. |
| Identity | `identity(key)` borrows one `Nostr::Key`. Keep it alive and unchanged through `end`. Generate keys only after Wi-Fi has initialized the ESP32 random source. |
| Custom certificate | `Config::caCertificate` borrows a NUL-terminated root PEM for the client lifetime. The default uses platform trust roots. |
| `Nostr::Text` | Move-only buffer. Check operation results before reading `c_str()`. Use separate input and output objects. `reset()` and destruction wipe the owned buffer. |
| Stats | `stats()` returns a reference. Copy it before `end` to preserve readings. |

## Relay pool and wire limits

Use a `RelayPool` when monitoring several relays. Check the boolean from every `primary` and `backup` call. URLs are exact, case-sensitive strings up to 192 bytes. Use `wss://` with a DNS name or IPv4 address, optional port and optional path and query. Userinfo, fragments, IPv6 literals, plaintext connections and compression are unsupported. The TLS adapter verifies the peer. A failed handshake never triggers a plaintext fallback.

The pool accepts up to three distinct primaries and three distinct backups. The client checks the selected profile before opening any sockets. Standbys are inactive until failure. A replacement restores that slot's subscriptions and starts with fresh framing and authentication state. Other relays keep their subscriptions. An active backup stays until failure or a new configuration.

### Message size and memory

`Config::maxMessage` limits the entire Nostr message in UTF-8 bytes, including the envelope, tags and signature. WebSocket headers are excluded. The default is 8 KiB on Standard and 32 KiB on PSRAM. The allowed range is 512 to 262,144 bytes, subject to available memory.

To reduce PSRAM use, for example, set the limit to 16 KiB before calling `begin`. In [ReadNote](../examples/ReadNote/ReadNote.ino) replace the existing `begin` check with this block.

```cpp
Nostr::Config config(Nostr::Profile::Psram);
config.maxMessage = 16384;
if (!nostr.begin(relay, config)) {
  Serial.println("Check the relay URL, PSRAM setting and free memory.");
  return;
}
```

* **Standard** shares one full-size buffer across up to two active relays. At the default size it reserves 8,193 bytes on the heap.
* **PSRAM** reserves three full-size buffers in external RAM even when you connect to only one relay. They use 98,307 bytes at the default size, or 49,155 bytes with the setting above. Each buffer includes a one-byte terminator. Enable PSRAM in the board settings first.
* **Both profiles** can receive short messages up to 512 bytes per connection while the large buffers are busy. The client assembles fragmented messages automatically. If a message exceeds the limit or no suitable buffer is available, it skips that message and calls `onError` with `Oversize` or `PoolFull`.

The pool stays reserved until `end()`. Allow additional internal RAM for Wi-Fi, TLS, the Arduino loop stack and your own sketch. TLS buffers for monitoring connections remain allocated across reconnects. Check the largest free block as well as total free memory if a connection fails under load.

`config.timeoutMs` defaults to 15,000 and accepts 1,000 through 120,000 milliseconds. Time spent in a blocking call in your sketch counts toward connection, read, write and relay response deadlines.

## Subscriptions

Each `Filter` selects one numeric kind from 0 through 65535. Optional constraints include a full lowercase hexadecimal `author` or `id`, one letter `tag` with a `tagValue` up to 192 bytes, and inclusive `since` and `until` times in Unix seconds. The default tag is `p`. The client verifies the event ID, BIP-340 signature and local filter before delivery. A verified signature does not make untrusted text safe to interpret as a device command.

`subscribe` returns a nonzero handle or zero on failure. Six concurrent subscriptions are available, including one for `listenDirect` and two temporary inbox discovery requests. Call `unsubscribe(handle)` to stop a public subscription. Put unrelated filters in separate subscriptions.

* The initial `limit` is 10 per relay. Zero means live only.
* A subscription remembers its last 16 verified event IDs across the pool. Set `deduplicate = false` to receive every verified copy. Replays can reappear after eviction or restart.
* On reconnect, the client requests recent history from the last known event time, including a two-second overlap. It ignores future timestamps when choosing the starting point. A backup relay receives the same catch-up request. Private messages use a two-day overlap because their outer timestamps are randomized.
* Set `recoveryLimit` to request more or fewer events after a disconnect. With `limit = 1` and `recoveryLimit = 3` the first connection requests one event and a reconnect requests up to three. A subscription with `limit = 0` stays live-only. Catch-up stops after at most 128 events or eight times `maxMessage` bytes.
* Recovery is best effort. A relay can have missing history. A limit, a lost message or a timeout can leave a gap. A live-only feed can lose events during an inbox switch.

The decoder accepts the seven standard signed event fields, up to 64 nonempty tag arrays and 256 total tag fields plus terminators. It rejects duplicate or unknown event members, invalid UTF-8, embedded NUL, trailing data and out-of-range numbers. Tags are null-terminated arrays of null-terminated fields. See [EncryptedEvent](../examples/EncryptedEvent/EncryptedEvent.ino).

## Publishing

Use `publishNote` after attaching an identity, or `signEvent` and `publish` for an application-defined kind. Reserve ten bytes for the publish envelope. A non-null URL targets only that active relay. A false return means the job was not queued. Check for a valid identity and clock, an unoccupied job, an active target, a valid signature and enough space.

Register `nostr.onDelivery(onResult)` to get the final result for each destination. A successful call to `publishNote` or `publish` queues the event. Wait for the relay response to learn whether it was accepted. The [Simple sketch](../examples/Simple/Simple.ino) prints the outcome number.

| Outcome | `Nostr::Delivery` | Meaning |
| ---: | --- | --- |
| 0 | `Accepted` | The relay accepted the event, possibly as a duplicate. |
| 1 | `Rejected` | The relay refused the event. Check the reason supplied to the callback. |
| 2 | `NotSent` | No write started. Check connectivity and the target relay. |
| 3 | `DeliveryUnknown` | The relay may have received the event. Its acknowledgement did not arrive. |

The default retry count is zero. For `publish` and `publishNote`, a budget of one to three retries applies only to uncertain deliveries. Each retry uses the same event ID. A rejection ends the attempt for that relay. Check `stats().pendingResults` for outstanding receipts. A relay’s acceptance does not confirm that a recipient read a message.

## Encryption and authentication

[RelayAuth](../examples/RelayAuth/RelayAuth.ino) authorizes one exact URL and public key. By default no authentication event is signed. Calling `allowAuth` reveals that public identity only when a challenge arrives from the approved URL. Permissions survive reconnects until `end` and cannot transfer between relay slots. Up to six pairs for the attached identity can be approved.

[NIP-44 v2](https://github.com/nostr-protocol/nips/blob/master/44.md) encrypts application payloads. Sign the containing event. Verify the signer and intended recipient before accepting plaintext. `Nip44::decrypt` is a low-level payload helper and cannot verify an event by itself.

[NIP-17](https://github.com/nostr-protocol/nips/blob/master/17.md) text messages use a kind 14 unsigned rumor, kind 13 signed seal and kind 1059 [gift wrap](https://github.com/nostr-protocol/nips/blob/master/59.md). `listenDirect` checks the outer signature and recipient, validates the seal, compares its signer to the rumor author and checks the rumor ID. Deduplication uses the inner ID. The callback gets the inner timestamp.

`sendDirectMessage` asks monitored relays for the recipient and sender's signed kind 10050 lists. This version chooses the first usable WSS URL in each selected list. It first reuses an active URL, then a free slot, then a temporary pause of a nonbusy relay. It restores monitoring after the attempt. Without a recipient inbox the send fails. Sender-copy failure is separate. A discovered address never authorizes authentication. This version supports one-to-one text. Publish the inbox lists in a compatible Nostr client first.

For a sequence of sends, follow [PrivateMessages](../examples/PrivateMessages/PrivateMessages.ino). Mark the send active only when `sendDirectMessage` returns true. Keep calling `loop()` during discovery and between copies, when `pendingResults` can be zero. A `Copy::Recipient` result with an empty relay URL ends the attempt because the client found no recipient inbox. Otherwise wait for `Copy::Sender` even if the recipient's relay rejected its copy. Any sender result ends the attempt, including `DeliveryUnknown`. Track each copy's success separately. If your sketch calls `cancel()` or `end()`, clear its active flag too.

The deprecated NIP-04 module requires an explicit build flag. It never serves as a fallback. See [migration](migration.md).

### Repeated exchanges with a peer

Reuse the same `Nostr::Key` object across sensor reports. Its default two slots can hold the recipient and your own sender copy for NIP-17. A successful NIP-44 exchange saves the derived conversation key. Each new encryption still generates a random nonce and derives new message keys. NIP-17 skips the cache for one-time outer gift wraps. If you explicitly build and use NIP-04, it stores the AES shared key in a separate slot. Direct calls to `sharedSecret()` always compute the result.

| Operation | Effect |
| --- | --- |
| `key.setPeerCacheSize(1)` | Keep one entry for a single NIP-44 peer. The accepted range is 0–8. A change wipes existing entries. An invalid size returns false and leaves the setting unchanged. |
| `key.setPeerCacheSize(0)` | Wipe the cache, release its memory and disable caching for this key. |
| `key.clearPeerCache()` | Wipe and release all entries immediately. The next successful operation can populate the cache again. |
| `key.prunePeerCache()` | Remove entries idle for at least five minutes. Call this in the sketch loop when using the payload helpers on their own. |

The first successful exchange allocates the configured capacity in internal RAM. Each entry took 80 bytes on the tested ESP32 builds. If allocation fails, the operation still succeeds and the next use can derive the key again. Entries are local to one identity object and distinguish both the peer and protocol. A new entry replaces the least recently used one. Failed NIP-44 authentication cannot refresh or replace an entry.

An attached client checks expiry in `loop()`. Standalone crypto also checks before lookup. With no polling or eligible operations, idle keys remain in RAM until the next check. Explicit `client.end()`, reloading or generating a key, and key destruction clear the cache. Use `clearPeerCache()` when revoking access or putting a device to sleep. Use the key from one task at a time. Never log cached keys.

## Diagnostics

When Serial Monitor prints `reported code` or `Nostr error`, look up the number below. The [publishing outcomes](#publishing) use a separate set of numbers.

| Code | `Nostr::Error` | What to check |
| ---: | --- | --- |
| 0 | `Configuration` | Check the address, profile and settings passed to `begin`. |
| 1 | `Allocation` | Check available memory and the largest free block. Reduce buffer sizes or the number of active relays. |
| 2 | `Oversize` | The client skipped a message larger than `maxMessage`. Increase the limit if memory allows. |
| 3 | `PoolFull` | All suitable buffers were busy. Narrow the subscriptions or use the PSRAM profile. |
| 4 | `Timeout` | Check Wi-Fi, relay responsiveness and how often the sketch calls `loop()`. |
| 5 | `Protocol` | Check that the URL points to a Nostr WebSocket relay. |
| 6 | `InvalidEvent` | The client discarded an event that failed validation. Check the sender and relay if it persists. |
| 7 | `Disconnected` | Check Wi-Fi and relay availability. Keep calling `loop()` to reconnect. |
| 8 | `Gap` | Some events may be missing. Check the history and recovery limits. |
| 9 | `AuthRequired` | The relay requested authentication. Review the URL and identity before opting in. |
| 10 | `AuthDenied` | The relay refused authentication. Check its access policy and the board clock. |
| 11 | `InboxUnavailable` | Check the signed kind 10050 inbox lists and the discovery relay. |
| 12 | `Busy` | Wait for the current operation to finish. |
| 13 | `Crypto` | Check key format, message size and available memory. |
| 14 | `Closed` | The relay closed a subscription. Check the filter and access policy. |
| 15 | `Notice` | The relay sent an informational message. |

### Memory counters

`liveRx` and `peakRx` count payload bytes in assembly, `reservedRx` counts full receive buffers, and `liveTx` and `peakTx` track retained publish payloads. TLS records, parser state, sketch allocations and temporary crypto memory are separate. Check board heap and stack telemetry as well.
