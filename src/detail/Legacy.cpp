#include "Json.h"
#ifdef NOSTR_ENABLE_NIP04
#include "PeerKey.h"
#ifdef ARDUINO_ARCH_ESP32
#include <mbedtls/aes.h>
#else
#include <openssl/evp.h>
#endif
namespace Nostr {
namespace Nip04 {
using namespace detail;
static bool aes(const uint8_t *secret, const uint8_t *input, size_t n, uint8_t *output,
                const uint8_t *iv, bool encrypt) {
#ifdef ARDUINO_ARCH_ESP32
    uint8_t tmp[16];
    memcpy(tmp, iv, 16);
    mbedtls_aes_context ctx;
    mbedtls_aes_init(&ctx);
    bool ok = !(encrypt ? mbedtls_aes_setkey_enc(&ctx, secret, 256)
                        : mbedtls_aes_setkey_dec(&ctx, secret, 256)) &&
              !mbedtls_aes_crypt_cbc(&ctx, encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT, n, tmp,
                                     input, output);
    mbedtls_aes_free(&ctx);
#else
    auto ctx = EVP_CIPHER_CTX_new();
    int used = 0, last = 0;
    bool ok = ctx && EVP_CipherInit_ex(ctx, EVP_aes_256_cbc(), nullptr, secret, iv, encrypt) &&
              EVP_CIPHER_CTX_set_padding(ctx, 0) && EVP_CipherUpdate(ctx, output, &used, input, n) &&
              EVP_CipherFinal_ex(ctx, output + used, &last) && size_t(used + last) == n;
    EVP_CIPHER_CTX_free(ctx);
#endif
    return ok;
}
bool encrypt(const Key &key, const char *peer, const char *text, Text &out) {
    out.reset();
    if (!text || strlen(text) > 65535 || !utf8(text, strlen(text)))
        return false;
    size_t n = strlen(text), pad = 16 - n % 16;
    uint8_t iv[16];
    Text buf, a, b;
    if (!randomBytes(iv, 16) || !buf.resize(n + pad))
        return false;
    memcpy(buf.data(), text, n);
    memset(buf.data() + n, pad, pad);
    auto p = reinterpret_cast<uint8_t *>(buf.data());
    PeerKey aesKey;
    if (!aesKey.derive(key, peer, Purpose::LegacyAES) ||
        !aes(aesKey.value, p, buf.size(), p, iv, true) || !encode64(p, buf.size(), a) ||
        !encode64(iv, 16, b))
        return false;
    bool ok = write(out, 90000, [&](Writer &w) {
        w.raw(a.c_str());
        w.raw("?iv=");
        w.raw(b.c_str());
    });
    if (ok)
        aesKey.remember();
    return ok;
}
bool decrypt(const Key &key, const Event &e, Text &out) {
    out.reset();
    if (e.kind != Kinds::LegacyDM || !e.hasTag("p", key.publicKey()) || !valid(e))
        return false;
    const char *sep = strstr(e.content, "?iv=");
    Text buf, iv;
    if (!sep || sep - e.content > 87384 || !decode64(e.content, sep - e.content, buf) || !buf.size() ||
        buf.size() % 16 || !decode64(sep + 4, strlen(sep + 4), iv) || iv.size() != 16)
        return false;
    auto p = reinterpret_cast<uint8_t *>(buf.data());
    PeerKey aesKey;
    if (!aesKey.derive(key, e.pubkey, Purpose::LegacyAES) ||
        !aes(aesKey.value, p, buf.size(), p, reinterpret_cast<const uint8_t *>(iv.data()), false))
        return false;
    unsigned pad = p[buf.size() - 1], diff = 0;
    for (unsigned j = 0; j < 16; j++)
        diff |= j < pad ? (p[buf.size() - 1 - j] ^ pad) : 0;
    if (!pad || pad > 16 || diff)
        return false;
    size_t n = buf.size() - pad;
    if (!utf8(buf.c_str(), n) || !out.resize(n))
        return false;
    memcpy(out.data(), p, n);
    aesKey.remember();
    return true;
}
} // namespace Nip04
} // namespace Nostr
#endif
