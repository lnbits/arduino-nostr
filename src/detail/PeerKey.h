#pragma once
#include "Platform.h"
namespace Nostr {
namespace detail {
enum class Purpose : uint8_t { Empty, Conversation, LegacyAES };
struct PeerEntry {
    uint64_t used;
    uint8_t peer[32], value[32];
    Purpose purpose;
};

// One operation. A lookup alone must never insert, evict or extend a lifetime.
class PeerKey {
    const Key *owner = nullptr;
    uint8_t peer[32] = {};
    Purpose purpose = Purpose::Empty;

  public:
    uint8_t value[32] = {};
    PeerKey() = default;
    PeerKey(const PeerKey &) = delete;
    PeerKey &operator=(const PeerKey &) = delete;
    ~PeerKey() { wipe(value, sizeof value); }
    bool derive(const Key &, const char *peerHex, Purpose, bool reusable = true);
    void remember() const;
};
} // namespace detail
} // namespace Nostr
