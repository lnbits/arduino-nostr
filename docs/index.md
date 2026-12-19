# Arduino Nostr API

[Start with a sketch](../README.md) · [Public header](../src/Nostr.h) · [Migration](migration.md) · [Testing](testing.md)

## Client lifecycle

Declare a long-lived `Nostr::Client`. Connect to Wi-Fi, set the clock and call `begin` once. It returns false for a bad configuration, missing PSRAM or unavailable receive storage. Register callbacks after a successful start. Call `loop()` frequently from the same task. Keep delays, network calls and slow display updates out of event handlers.

`loop()` rotates through active connections. Each visit can read at most four 1,024-byte chunks and advance one partial write. DNS resolution, TLS computation and event verification can still take time. Avoid assuming a fixed loop deadline. `cancel()` settles outstanding publishes and restores an inbox slot. `end()` closes sockets and discards local state. Call both from outside callbacks.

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

`Config::maxMessage` counts UTF-8 bytes of the complete Nostr message, excluding WebSocket headers. Its configurable range is 512 to 262,144. Only the default sizes are targets for board qualification. `timeoutMs` defaults to 15,000 and accepts 1,000 through 120,000. Handshake, partial receive, write, history and confirmation deadlines are checked per connection. Time spent in blocked sketch code still counts.

Standard allocates two relay slots. PSRAM allocates two slots for a single primary or three slots for two or three primaries. A spare can handle a temporary inbox. The standard pool reserves one full buffer. PSRAM reserves three. Both have small per-slot storage so control traffic and short messages can proceed. The receiver checks the announced frame length and accumulated length before copying. It drains an oversized or unfunded message to the final frame, reports one drop and keeps processing other connections. Invalid WebSocket framing or a stalled partial message can reconnect the affected relay.

Reservations happen once at `begin()`. Each buffer needs the configured maximum plus one terminator. For example, choosing the PSRAM profile with `maxMessage = 16384` explicitly requests 49,155 bytes of external RAM, even with one primary. Default PSRAM requests 98,307 bytes. A failed reservation releases the partial pool and returns false. Standard uses the default heap and requests 8,193 bytes at its default size. Allocator overhead, the 512-byte short buffers, client state, temporary payloads and the TLS stack are additional. A board's total free PSRAM is also affected by the display and framework. Reserved buffers are reused and released at `end()`.

On ESP32, Mbed TLS allocates record buffers when a slot first connects. A monitoring slot keeps those buffers across disconnects, including backup and inbox switches. Each new connection starts a new TLS handshake with its own hostname. Set the clock before connecting. A temporary inbox in an otherwise unused slot releases its buffers after the send. `end()` releases all slots and the client's trust configuration. Expect some internal RAM to remain allocated while reconnecting. Check the largest free block as well as the total free heap.

## Subscriptions

Each `Filter` selects one numeric kind from 0 through 65535. Optional constraints include a full lowercase hexadecimal `author` or `id`, one letter `tag` with a `tagValue` up to 192 bytes, and inclusive `since` and `until` times in Unix seconds. The default tag is `p`. The client verifies the event ID, BIP-340 signature and local filter before delivery. A verified signature does not make untrusted text safe to interpret as a device command.

`subscribe` returns a nonzero handle or zero on failure. Six concurrent subscriptions are available, including one for `listenDirect` and two temporary inbox discovery requests. Call `unsubscribe(handle)` to stop a public subscription. Put unrelated filters in separate subscriptions.

* The initial `limit` is 10 per relay. Zero means live only.
* A subscription remembers its last 16 verified event IDs across the pool. Set `deduplicate = false` to receive every verified copy. Replays can reappear after eviction or restart.
* Recovery keeps a timestamp per subscription and relay slot, ignores future timestamps for cursor advancement and overlaps two seconds. A replacement inherits the failed slot's gap. A DM subscription overlaps two days because gift-wrap timestamps are randomized.
* `recoveryLimit` overrides the original history limit only on recovery. With `limit = 1` and `recoveryLimit = 3` a reconnect requests up to three events. Live-only stays live-only. The catch-up phase also caps local processing at 128 events or eight message budgets.
* Recovery is best effort. A relay can have missing history. A limit, a lost message or a timeout can leave a gap. A live-only feed can lose events during an inbox switch.

The decoder accepts the seven standard signed event fields, up to 64 nonempty tag arrays and 256 total tag fields plus terminators. It rejects duplicate or unknown event members, invalid UTF-8, embedded NUL, trailing data and out-of-range numbers. Tags are null-terminated arrays of null-terminated fields. See [EncryptedEvent](../examples/EncryptedEvent/EncryptedEvent.ino).

## Publishing

Use `publishNote` after attaching an identity, or `signEvent` and `publish` for an application-defined kind. Reserve ten bytes for the publish envelope. A non-null URL targets only that active relay. A false return means the job was not queued. Check for a valid identity and clock, an unoccupied job, an active target, a valid signature and enough space.

Validation uses the outgoing frame as temporary parsing space, then restores the original signed JSON. One immutable message is shared across destinations. The default is zero retries. An explicit budget of one to three retries applies to uncertain delivery only. All attempts use the same event ID. The application receives the final result for each destination. After the last write, only outstanding retry budgets retain the signed body. Check `pendingResults` for outstanding relay receipts even when `liveTx` has fallen to zero. A relay's optional [NIP-01](https://github.com/nostr-protocol/nips/blob/master/01.md) string parameter is accepted on OK and CLOSED. The result callback receives the reason string. A rejection never triggers an automatic resend.

| Result | Meaning |
| --- | --- |
| `Accepted` | The relay returned a positive OK, possibly for a duplicate. |
| `Rejected` | The relay returned a negative OK and a reason. |
| `NotSent` | No attempt started. |
| `DeliveryUnknown` | A write could have started and confirmation was lost. |

A relay's acceptance does not confirm that a recipient read a message. Control replies do not invoke event callbacks.

## Encryption and authentication

[RelayAuth](../examples/RelayAuth/RelayAuth.ino) authorizes one exact URL and public key. By default no authentication event is signed. Calling `allowAuth` reveals that public identity only when a challenge arrives from the approved URL. Permissions survive reconnects until `end` and cannot transfer between relay slots. Up to six pairs for the attached identity can be approved.

[NIP-44 v2](https://github.com/nostr-protocol/nips/blob/master/44.md) encrypts application payloads. Sign the containing event. Verify the signer and intended recipient before accepting plaintext. `Nip44::decrypt` is a low-level payload helper and cannot verify an event by itself.

[NIP-17](https://github.com/nostr-protocol/nips/blob/master/17.md) text messages use a kind 14 unsigned rumor, kind 13 signed seal and kind 1059 [gift wrap](https://github.com/nostr-protocol/nips/blob/master/59.md). `listenDirect` checks the outer signature and recipient, validates the seal, compares its signer to the rumor author and checks the rumor ID. Deduplication uses the inner ID. The callback gets the inner timestamp.

`sendDirectMessage` asks monitored relays for the recipient and sender's signed kind 10050 lists. This version chooses the first usable WSS URL in each selected list. It first reuses an active URL, then a free slot, then a temporary pause of a nonbusy relay. It restores monitoring after the attempt. Without a recipient inbox the send fails. Sender-copy failure is separate. A discovered address never authorizes authentication. The initial implementation handles one-to-one text. It does not publish inbox lists, transfer files or provide group chat.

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

| Error number | Name | Suggested check |
| ---: | --- | --- |
| 0–3 | Configuration, Allocation, Oversize, PoolFull | Check settings, free blocks and the encoded byte limit. |
| 4–7 | Timeout, Protocol, InvalidEvent, Disconnected | Check Wi-Fi, service frequency, relay behavior, time and trust roots. |
| 8 | Gap | Review history and the recovery limit. |
| 9–10 | AuthRequired, AuthDenied | Verify relay and identity before approving anything. |
| 11–14 | InboxUnavailable, Busy, Crypto, Closed | Check the inbox list, pending operations, key and relay policy. |
| 15 | Notice | The relay sent an informational response. |

`liveRx` and `peakRx` count payload bytes in assembly, `reservedRx` counts full receive buffers, and `liveTx` and `peakTx` track retained publish payloads. TLS records, parser state, sketch allocations and temporary crypto memory are separate. Check board heap and stack telemetry as well.
