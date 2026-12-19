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
