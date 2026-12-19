# Arduino Nostr API

[Start with a sketch](https://lnbits.github.io/arduino-nostr/index.md) · [Public header](https://lnbits.github.io/arduino-nostr/api.md#public-header) · [Migration](https://lnbits.github.io/arduino-nostr/migration.md) · [Boards and libraries](https://lnbits.github.io/arduino-nostr/dependencies.md)

## Client lifecycle

Use one long-lived `Nostr::Client`. Your sketch manages Wi-Fi and sets the clock. The client manages relay connections, subscriptions and reconnects.

1. In `setup()`, call `nostr.begin(relay)` after the clock is set. A false result means the configuration or memory allocation failed. A true result means the client is ready to start connecting.
2. Register `onError` and any delivery callbacks. Subscribe to the events you want.
3. Call `nostr.loop()` frequently from the same task. Check `nostr.stats().connected` for the number of open relay connections. Keep callbacks short so network traffic can progress.

See [ReadNote](https://lnbits.github.io/arduino-nostr/examples.md#readnote) for a complete sketch. To stop sending, call `nostr.cancel()`. To close all connections and release the client, call `nostr.end()`. Use both outside callbacks.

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

To reduce PSRAM use, for example, set the limit to 16 KiB before calling `begin`. In [ReadNote](https://lnbits.github.io/arduino-nostr/examples.md#readnote) replace the existing `begin` check with this block.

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

The decoder accepts the seven standard signed event fields, up to 64 nonempty tag arrays and 256 total tag fields plus terminators. It rejects duplicate or unknown event members, invalid UTF-8, embedded NUL, trailing data and out-of-range numbers. Tags are null-terminated arrays of null-terminated fields. See [EncryptedEvent](https://lnbits.github.io/arduino-nostr/examples.md#encryptedevent).

## Publishing

Use `publishNote` after attaching an identity, or `signEvent` and `publish` for an application-defined kind. Reserve ten bytes for the publish envelope. A non-null URL targets only that active relay. A false return means the job was not queued. Check for a valid identity and clock, an unoccupied job, an active target, a valid signature and enough space.

Register `nostr.onDelivery(onResult)` to get the final result for each destination. A successful call to `publishNote` or `publish` queues the event. Wait for the relay response to learn whether it was accepted. The [Simple sketch](https://lnbits.github.io/arduino-nostr/examples.md#simple) prints the outcome number.

| Outcome | `Nostr::Delivery` | Meaning |
| ---: | --- | --- |
| 0 | `Accepted` | The relay accepted the event, possibly as a duplicate. |
| 1 | `Rejected` | The relay refused the event. Check the reason supplied to the callback. |
| 2 | `NotSent` | No write started. Check connectivity and the target relay. |
| 3 | `DeliveryUnknown` | The relay may have received the event. Its acknowledgement did not arrive. |

The default retry count is zero. For `publish` and `publishNote`, a budget of one to three retries applies only to uncertain deliveries. Each retry uses the same event ID. A rejection ends the attempt for that relay. Check `stats().pendingResults` for outstanding receipts. A relay’s acceptance does not confirm that a recipient read a message.

## Encryption and authentication

[RelayAuth](https://lnbits.github.io/arduino-nostr/examples.md#relayauth) authorizes one exact URL and public key. By default no authentication event is signed. Calling `allowAuth` reveals that public identity only when a challenge arrives from the approved URL. Permissions survive reconnects until `end` and cannot transfer between relay slots. Up to six pairs for the attached identity can be approved.

[NIP-44 v2](https://github.com/nostr-protocol/nips/blob/master/44.md) encrypts application payloads. Sign the containing event. Verify the signer and intended recipient before accepting plaintext. `Nip44::decrypt` is a low-level payload helper and cannot verify an event by itself.

[NIP-17](https://github.com/nostr-protocol/nips/blob/master/17.md) text messages use a kind 14 unsigned rumor, kind 13 signed seal and kind 1059 [gift wrap](https://github.com/nostr-protocol/nips/blob/master/59.md). `listenDirect` checks the outer signature and recipient, validates the seal, compares its signer to the rumor author and checks the rumor ID. Deduplication uses the inner ID. The callback gets the inner timestamp.

`sendDirectMessage` asks monitored relays for the recipient and sender's signed kind 10050 lists. This version chooses the first usable WSS URL in each selected list. It first reuses an active URL, then a free slot, then a temporary pause of a nonbusy relay. It restores monitoring after the attempt. Without a recipient inbox the send fails. Sender-copy failure is separate. A discovered address never authorizes authentication. This version supports one-to-one text. Publish the inbox lists in a compatible Nostr client first.

For a sequence of sends, follow [PrivateMessages](https://lnbits.github.io/arduino-nostr/examples.md#privatemessages). Mark the send active only when `sendDirectMessage` returns true. Keep calling `loop()` during discovery and between copies, when `pendingResults` can be zero. A `Copy::Recipient` result with an empty relay URL ends the attempt because the client found no recipient inbox. Otherwise wait for `Copy::Sender` even if the recipient's relay rejected its copy. Any sender result ends the attempt, including `DeliveryUnknown`. Track each copy's success separately. If your sketch calls `cancel()` or `end()`, clear its active flag too.

The deprecated NIP-04 module requires an explicit build flag. It never serves as a fallback. See [migration](https://lnbits.github.io/arduino-nostr/migration.md).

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

## Public header

```cpp
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** @file Nostr.h
 * Portable event, relay and messaging API. Call the client from one loop or task.
 * All network callbacks run inside Client::loop(). Copy borrowed text before returning.
 */
namespace Nostr {
namespace Kinds {
constexpr uint16_t Metadata = 0, TextNote = 1, Contacts = 3, LegacyDM = 4, Delete = 5, Repost = 6,
                   Reaction = 7, Seal = 13, ChatMessage = 14, GiftWrap = 1059, InboxRelays = 10050,
                   Authentication = 22242;
}
/// Choose the internal shared buffer or three external receive buffers.
enum class Profile { Standard, Psram };
/// Relay and local failures. A skipped message never reaches an event callback.
enum class Error {
    Configuration,
    Allocation,
    Oversize,
    PoolFull,
    Timeout,
    Protocol,
    InvalidEvent,
    Disconnected,
    Gap,
    AuthRequired,
    AuthDenied,
    InboxUnavailable,
    Busy,
    Crypto,
    Closed,
    Notice
};
/// DeliveryUnknown means a relay may have stored the event.
enum class Delivery { Accepted, Rejected, NotSent, DeliveryUnknown };
/// Identify results for a public event or one of two private copies.
enum class Copy { Public, Recipient, Sender };
/// Counters since begin(). Receive bytes count in-progress payloads, excluding TLS.
struct Stats {
    uint32_t messages = 0, delivered = 0, invalid = 0, duplicates = 0, oversize = 0, exhausted = 0,
             allocationsFailed = 0, timeouts = 0, reconnects = 0, gaps = 0;
    size_t liveRx = 0, peakRx = 0, reservedRx = 0, liveTx = 0, peakTx = 0;
    unsigned connected = 0, pendingResults = 0;
    uint32_t longestRecoveryMs = 0;
};
// Owned, move-only text. Valid until reset, move or destruction.
/// Move-only, NUL-terminated storage. An empty success is distinct from an unset value.
class Text {
    char *ptr = nullptr;
    size_t length = 0;
#ifndef ARDUINO_ARCH_ESP32
    bool externalStorage = false;
#endif

  public:
    Text() = default;
    ~Text() { reset(); }
    Text(const Text &) = delete;
    Text &operator=(const Text &) = delete;
    Text(Text &&rhs) noexcept { *this = static_cast<Text &&>(rhs); }
    Text &operator=(Text &&rhs) noexcept;
    void reset();
    bool resize(size_t bytes, bool external = false);
    bool assign(const char *str);
    const char *c_str() const { return ptr ? ptr : ""; }
    char *data() { return ptr; }
    size_t size() const { return length; }
    explicit operator bool() const { return ptr != nullptr; }
};

namespace detail {
struct PeerEntry;
class PeerKey;
}
/// Owns a secret scalar. Keep the key alive and unchanged while attached to a client.
class Key {
    uint8_t bytes[32] = {};
    char pub[65] = {};
    uint8_t capacity = 2;
    mutable detail::PeerEntry *entries = nullptr;
    friend class detail::PeerKey;

  public:
    Key() = default;
    Key(const Key &) = delete;
    Key &operator=(const Key &) = delete;
    ~Key();
    /// Import a 64-character lowercase hex secret. Invalid input clears the key.
    bool load(const char *secretHex);
    /// Create a disposable identity. On ESP32 initialize Wi-Fi before using randomness.
    bool generate();
    const char *publicKey() const { return pub; }
    bool sign(const uint8_t digest[32], uint8_t signature[64]) const;
    bool sharedSecret(const char *peer, uint8_t out[32]) const;
    /// Cache 0–8 peer/protocol entries. Defaults to two on first use. Zero disables caching.
    /// Holds NIP-44 conversation keys, or the AES key for legacy NIP-04 use.
    bool setPeerCacheSize(unsigned entries);
    /// Wipe and free all entries immediately. The configured capacity is unchanged.
    void clearPeerCache() const;
    /// Expire entries idle for five minutes. Client::loop() does this for an attached key.
    void prunePeerCache() const;

  private:
    bool init();
};

// Each tag is a null-terminated array of fields. End the tag list with nullptr.
using Tag = const char *const *;
using Tags = const Tag *;
/// Borrowed view over an event. Never retain its pointers beyond the callback.
struct Event {
    const char *id = nullptr, *pubkey = nullptr, *content = nullptr, *sig = nullptr;
    uint64_t createdAt = 0;
    uint16_t kind = 0;
    Tags tags = nullptr;
    bool hasTag(const char *name, const char *value) const;
};
/// Sign an event object. Reserve another ten bytes for the publish envelope.
bool signEvent(const Key &, uint16_t kind, uint64_t timestamp, const char *content, Tags tags,
               Text &json, size_t maxBytes = 8192);
/// Verify a single JSON event object with both its canonical ID and BIP-340 signature.
bool verifyEvent(const char *json, size_t length);
/// NIP-44 v2 payloads. Decrypt only after event signature and recipient verification.
namespace Nip44 {
bool encrypt(const Key &, const char *peer, const char *text, Text &result);
bool decrypt(const Key &, const char *peer, const char *payload, Text &result);
} // namespace Nip44
#ifdef NOSTR_ENABLE_NIP04
/// Deprecated opt-in compatibility. Decryption checks kind, recipient and signature.
namespace Nip04 {
bool encrypt(const Key &, const char *peer, const char *text, Text &result);
bool decrypt(const Key &, const Event &signedMessage, Text &result);
} // namespace Nip04
#endif
/// Low-level NIP-17 text gift wraps. Client handles inbox discovery and both copies.
namespace Nip17 {
bool wrap(const Key &sender, const char *recipient, const char *text, uint64_t now, Text &result,
          size_t maxBytes = 8192, bool senderCopy = false);
bool unwrap(const Key &, const char *json, size_t length, Text &text, char author[65], char id[65],
            uint64_t &createdAt);
} // namespace Nip17
/// One kind and optional exact constraints. All pointed-to strings are copied at subscribe().
struct Filter {
    explicit Filter(uint16_t k = Kinds::TextNote) : kind(k) {}
    uint16_t kind;
    const char *author = nullptr, *id = nullptr, *tagValue = nullptr;
    char tag = 'p';
    uint64_t since = 0, until = 0;
    uint16_t limit = 10, recoveryLimit = 0;
    bool deduplicate = true;
};

/// Checked wire limits and connection policy. Keep a custom PEM alive until end().
struct Config {
    explicit Config(Profile p = Profile::Standard)
        : profile(p), maxMessage(p == Profile::Psram ? 32768 : 8192) {}
    Profile profile;
    size_t maxMessage;
    const char *caCertificate =
        nullptr; // PEM borrowed for client's lifetime. Otherwise use platform roots.
    uint32_t timeoutMs = 15000;
};
/// Collect explicit primaries and unused backup URLs. The client copies the pool.
class RelayPool {
  public:
    bool primary(const char *url);
    bool backup(const char *url);
    unsigned count() const { return n; }
    unsigned backups() const { return b; }
    const char *url(unsigned i) const { return i < n ? active[i] : nullptr; }
    const char *standby(unsigned i) const { return i < b ? spare[i] : nullptr; }

  private:
    unsigned n = 0, b = 0;
    char active[3][193] = {}, spare[3][193] = {};
    bool add(const char *, bool);
};
using Subscription = uint32_t;
using OnEvent = void (*)(const Event &, const char *relay);
using OnError = void (*)(Error, const char *relay);
using OnDelivery = void (*)(const char *relay, const char *eventId, Delivery, const char *reason, Copy);
using OnMessage = void (*)(const char *author, const char *text, uint64_t createdAt);

namespace detail {
struct State;
class Transport;
} // namespace detail
/// A single-owner, cooperative client. Declare at global scope in Arduino sketches.
class Client {
    detail::State *state = nullptr;
    detail::Transport *driver = nullptr;

  public:
    Client() = default;
    explicit Client(detail::Transport &transport) : driver(&transport) {}
    ~Client();
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;
    /// Reserve memory before opening sockets. False means configuration or allocation failure.
    bool begin(const RelayPool &, const Config & = Config());
    bool begin(const char *url, const Config & = Config());
    /// Close connections, wipe the attached peer cache and discard state outside callbacks.
    /// Call cancel() first for results. The identity itself remains owned by the sketch.
    void end();
    /// Service each relay once, with a bounded number of reads and writes.
    void loop();
    /// Attach a borrowed signing key. A public subscription does not need one.
    bool identity(const Key &key);
    /// Allow automatic NIP-42 challenge signing only for this exact relay URL and public key.
    bool allowAuth(const char *relay, const char *publicKey);
    void onError(OnError);
    void onDelivery(OnDelivery);
    /// Return a nonzero handle or zero on capacity or filter failure.
    Subscription subscribe(const Filter &, OnEvent);
    /// Stop delivery immediately and schedule CLOSE for the active requests.
    bool unsubscribe(Subscription);
    /// Verify and queue one signed event. A true return is not a relay acknowledgement.
    bool publish(const char *signedJson, const char *relay = nullptr, uint8_t retries = 0);
    /// Sign one public note with the attached identity. Retries reuse the signed payload.
    bool publishNote(const char *content, const char *relay = nullptr, uint8_t retries = 0);
    /// Listen for verified private messages on the configured monitoring relays.
    bool listenDirect(OnMessage);
    /// Look up kind 10050, send each gift wrap only to an advertised inbox and restore monitoring.
    bool sendDirectMessage(const char *recipient, const char *text);
    /// Cancel pending sends and restore any borrowed slot. Call outside callbacks.
    void cancel();
    /// Borrow counters until end(). Copy the value to take a snapshot.
    const Stats &stats() const;
};
} // namespace Nostr
```
