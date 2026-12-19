#include "Platform.h"
#include "MemoryProbe.h"
#include "secp/include/secp256k1_ecdh.h"
#include "secp/include/secp256k1_schnorrsig.h"
#include "secp/include/secp256k1_preallocated.h"
#include <stdlib.h>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/hmac.h>
#endif
namespace Nostr {
namespace detail {
#ifndef ARDUINO_ARCH_ESP32
MemoryProbe &memoryProbe() {
    static thread_local MemoryProbe p;
    return p;
}
#endif
void wipe(void *mem, size_t n) {
    volatile uint8_t *p = static_cast<volatile uint8_t *>(mem);
    while (n--)
        *p++ = 0;
}
bool randomBytes(void *buf, size_t n) {
#ifdef ARDUINO_ARCH_ESP32
    esp_fill_random(buf, n);
    return true;
#else
    return RAND_bytes(static_cast<unsigned char *>(buf), n) == 1;
#endif
}
bool digest(const void *data, size_t n, uint8_t *out, bool sha1) {
#ifdef ARDUINO_ARCH_ESP32
    return mbedtls_md(mbedtls_md_info_from_type(sha1 ? MBEDTLS_MD_SHA1 : MBEDTLS_MD_SHA256),
                      static_cast<const unsigned char *>(data), n, out) == 0;
#else
    return EVP_Digest(data, n, out, nullptr, sha1 ? EVP_sha1() : EVP_sha256(), nullptr) == 1;
#endif
}
bool mac(const uint8_t *key, size_t len, const uint8_t *data, size_t n, uint8_t *out) {
#ifdef ARDUINO_ARCH_ESP32
    return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, len, data, n, out) == 0;
#else
    return HMAC(EVP_sha256(), key, len, data, n, out, nullptr) != nullptr;
#endif
}
void hex(const uint8_t *in, size_t n, char *out) {
    const char *alphabet = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        *out++ = alphabet[in[i] >> 4];
        *out++ = alphabet[in[i] & 15];
    }
    *out = 0;
}
bool decodeHex(const char *p, uint8_t *out, size_t n) {
    if (!p)
        return false;
    for (size_t i = 0; i < 2 * n; ++i) {
        char c = *p++;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c -= 'a' - 10;
        else
            return false;
        if (i % 2)
            out[i / 2] |= c;
        else
            out[i / 2] = c << 4;
    }
    return !*p;
}
struct Context {
    alignas(16) uint8_t mem[512];
    secp256k1_context *ctx = nullptr;
    Context() {
        if (secp256k1_context_preallocated_size(SECP256K1_CONTEXT_NONE) > sizeof mem)
            return;
        ctx = secp256k1_context_preallocated_create(mem, SECP256K1_CONTEXT_NONE);
        uint8_t seed[32];
        if (!randomBytes(seed, 32) || !secp256k1_context_randomize(ctx, seed))
            ctx = nullptr;
        wipe(seed, 32);
    }
};
static secp256k1_context *context() {
    static Context c;
    return c.ctx;
}
bool schnorr(const char *pub, const uint8_t *id, const char *sig) {
    uint8_t p[32], s[64];
    secp256k1_xonly_pubkey key;
    return decodeHex(pub, p, 32) && decodeHex(sig, s, 64) &&
           secp256k1_xonly_pubkey_parse(secp256k1_context_static, &key, p) &&
           secp256k1_schnorrsig_verify(secp256k1_context_static, s, id, 32, &key);
}
static int copyX(unsigned char *out, const unsigned char *x, const unsigned char *, void *) {
    memcpy(out, x, 32);
    return 1;
}
} // namespace detail
using namespace detail;
Text &Text::operator=(Text &&rhs) noexcept {
    if (this != &rhs) {
        reset();
        ptr = rhs.ptr;
        length = rhs.length;
#ifndef ARDUINO_ARCH_ESP32
        externalStorage = rhs.externalStorage;
#endif
        rhs.ptr = nullptr;
        rhs.length = 0;
    }
    return *this;
}
void *detail::allocateBuffer(size_t bytes, Storage storage) {
#ifdef ARDUINO_ARCH_ESP32
    if (storage == Storage::Default)
        return malloc(bytes);
    const unsigned caps = storage == Storage::External ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL;
    return heap_caps_malloc(bytes, caps | MALLOC_CAP_8BIT);
#else
    MemoryProbe &probe = memoryProbe();
    auto &region = storage == Storage::External ? probe.external : probe.internal;
    if (++probe.attempts == probe.failAt || probe.live > probe.limit ||
        bytes > probe.limit - probe.live || region.live > region.limit ||
        bytes > region.limit - region.live) {
        ++probe.failed;
        return nullptr;
    }
    void *p = malloc(bytes);
    if (p) {
        probe.live += bytes;
        region.live += bytes;
        if (region.live > region.peak)
            region.peak = region.live;
        if (probe.live > probe.peak)
            probe.peak = probe.live;
    } else
        ++probe.failed;
    return p;
#endif
}
void detail::freeBuffer(void *ptr, size_t bytes, Storage storage) {
    if (!ptr)
        return;
#ifndef ARDUINO_ARCH_ESP32
    memoryProbe().live -= bytes;
    auto &region = storage == Storage::External ? memoryProbe().external : memoryProbe().internal;
    region.live -= bytes;
#else
    (void)storage;
#endif
    wipe(ptr, bytes);
    free(ptr);
}
void Text::reset() {
    Storage storage = Storage::Default;
#ifndef ARDUINO_ARCH_ESP32
    if (externalStorage)
        storage = Storage::External;
#endif
    freeBuffer(ptr, length + 1, storage);
    ptr = nullptr;
    length = 0;
}
bool Text::resize(size_t bytes, bool external) {
    reset();
    if (bytes > 1024 * 1024)
        return false;
#ifndef ARDUINO_ARCH_ESP32
    externalStorage = external;
#endif
    ptr = static_cast<char *>(allocateBuffer(bytes + 1, external ? Storage::External : Storage::Default));
    if (!ptr)
        return false;
    length = bytes;
    ptr[length] = 0;
    return true;
}
bool Text::assign(const char *s) {
    if (!s)
        return false;
    Text tmp;
    if (!tmp.resize(strlen(s)))
        return false;
    memcpy(tmp.data(), s, tmp.size());
    *this = static_cast<Text &&>(tmp);
    return true;
}
Key::~Key() {
    clearPeerCache();
    wipe(bytes, 32);
}
bool Key::init() {
    secp256k1_pubkey p;
    uint8_t compressed[33];
    size_t len = 33;
    auto c = context();
    if (c && secp256k1_ec_pubkey_create(c, &p, bytes) &&
        secp256k1_ec_pubkey_serialize(c, compressed, &len, &p, SECP256K1_EC_COMPRESSED)) {
        hex(compressed + 1, 32, pub);
        return true;
    }
    wipe(bytes, 32);
    pub[0] = 0;
    return false;
}
bool Key::load(const char *s) {
    clearPeerCache();
    if (!decodeHex(s, bytes, 32)) {
        pub[0] = 0;
        wipe(bytes, 32);
        return false;
    }
    return init();
}
bool Key::generate() {
    clearPeerCache();
    pub[0] = 0;
    if (randomBytes(bytes, 32))
        return init();
    wipe(bytes, 32);
    return false;
}
bool Key::sign(const uint8_t *id, uint8_t *sig) const {
    auto c = context();
    secp256k1_keypair pair;
    uint8_t aux[32];
    const bool ok = pub[0] && c && randomBytes(aux, 32) && secp256k1_keypair_create(c, &pair, bytes) &&
                    secp256k1_schnorrsig_sign32(c, sig, id, &pair, aux);
    wipe(&pair, sizeof pair);
    wipe(aux, 32);
    return ok;
}
bool Key::sharedSecret(const char *peer, uint8_t *out) const {
    if (!out)
        return false;
    wipe(out, 32);
#ifndef ARDUINO_ARCH_ESP32
    ++memoryProbe().ecdhCalls;
#endif
    uint8_t raw[33] = {2};
    secp256k1_pubkey p;
    auto c = context();
    return pub[0] && c && decodeHex(peer, raw + 1, 32) && secp256k1_ec_pubkey_parse(c, &p, raw, 33) &&
           secp256k1_ecdh(c, out, &p, bytes, copyX, nullptr);
}
} // namespace Nostr
