#pragma once
#ifndef ARDUINO_ARCH_ESP32
#include <stddef.h>
#include <stdint.h>
namespace Nostr {
namespace detail {
// Native-only instrumentation for owned text, wire and crypto buffers.
struct MemoryProbe {
    size_t live = 0, peak = 0, attempts = 0, failed = 0, limit = ~size_t(0);
    struct Region {
        size_t live = 0, peak = 0, limit = ~size_t(0);
    } internal, external;
    size_t failAt = 0;
    size_t ecdhCalls = 0;
    uint64_t cacheNowMs = 0; // Zero selects the native monotonic clock.
};
MemoryProbe &memoryProbe();
} // namespace detail
} // namespace Nostr
#endif
