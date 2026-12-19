#include "PeerKey.h"
#include <new>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_timer.h>
#else
#include "MemoryProbe.h"
#include <chrono>
#endif

namespace Nostr {
using namespace detail;
static uint64_t cacheTime() {
#ifdef ARDUINO_ARCH_ESP32
    return uint64_t(esp_timer_get_time()) / 1000;
#else
    if (memoryProbe().cacheNowMs)
        return memoryProbe().cacheNowMs;
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
#endif
}
bool Key::setPeerCacheSize(unsigned n) {
    if (n > 8)
        return false;
    if (n != capacity) {
        clearPeerCache();
        capacity = uint8_t(n);
    }
    return true;
}
void Key::clearPeerCache() const {
    freeBuffer(entries, capacity * sizeof(PeerEntry), Storage::Internal);
    entries = nullptr;
}
void Key::prunePeerCache() const {
    if (!entries)
        return;
    const uint64_t now = cacheTime();
    // Entries are ordered by successful use, newest first.
    for (unsigned i = 0; i < capacity && entries[i].purpose != Purpose::Empty; ++i) {
        if (now - entries[i].used >= 300000) {
            if (!i)
                clearPeerCache();
            else
                wipe(entries + i, (capacity - i) * sizeof(PeerEntry));
            break;
        }
    }
}
namespace detail {
bool PeerKey::derive(const Key &key, const char *peerHex, Purpose type, bool reusable) {
    if (reusable && key.capacity) {
        key.prunePeerCache();
        if (!decodeHex(peerHex, peer, 32) || !*key.publicKey())
            return false;
        owner = &key;
        purpose = type;
        for (unsigned i = 0; key.entries && i < key.capacity; ++i) {
            const auto &entry = key.entries[i];
            if (entry.purpose == type && !memcmp(peer, entry.peer, 32)) {
                memcpy(value, entry.value, 32);
                return true;
            }
        }
    }
    if (type == Purpose::LegacyAES)
        return key.sharedSecret(peerHex, value);
    uint8_t secret[32];
    const bool ok = key.sharedSecret(peerHex, secret) &&
                    mac(reinterpret_cast<const uint8_t *>("nip44-v2"), 8, secret, 32, value);
    wipe(secret, sizeof secret);
    return ok;
}
void PeerKey::remember() const {
    if (!owner)
        return;
    const unsigned n = owner->capacity;
    if (!owner->entries) {
        void *mem = allocateBuffer(n * sizeof(PeerEntry), Storage::Internal);
        if (!mem)
            return; // Crypto succeeded. A later operation can try caching again.
        owner->entries = new (mem) PeerEntry[n]();
    }
    auto *table = owner->entries;
    unsigned i = 0;
    while (i + 1 < n && table[i].purpose != Purpose::Empty &&
           (table[i].purpose != purpose || memcmp(peer, table[i].peer, 32)))
        ++i;
    wipe(table + i, sizeof(PeerEntry));
    if (i)
        memmove(table + 1, table, i * sizeof(PeerEntry));
    memcpy(table->peer, peer, 32);
    memcpy(table->value, value, 32);
    table->purpose = purpose;
    table->used = cacheTime();
}
} // namespace detail
} // namespace Nostr
