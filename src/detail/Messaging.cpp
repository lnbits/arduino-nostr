#include "Json.h"
#include "PeerKey.h"
#include "chacha/chacha20.h"
#include <memory>
#include <new>
namespace Nostr {
using namespace detail;
namespace Nip44 {
namespace {
size_t padded(size_t n) {
    size_t power = 32;
    while (power < n)
        power *= 2;
    const size_t unit = power <= 256 ? 32 : power / 8;
    return ((n + unit - 1) / unit) * unit;
}
size_t packetSize(size_t n) { return 65 + (n < 65536 ? 2 : 6) + padded(n); }
size_t encodedSize(size_t n) { return (packetSize(n) + 2) / 3 * 4; }
// NIP-44 v2 uses the raw ECDH x coordinate, then HKDF extract and expand.
struct Keys {
    PeerKey conversation;
    uint8_t blocks[96], input[65];
    ~Keys() {
        wipe(blocks, sizeof blocks);
        wipe(input, sizeof input);
    }
    bool derive(const Key &key, const char *peer, const uint8_t *nonce, bool reusable) {
        if (!conversation.derive(key, peer, Purpose::Conversation, reusable))
            return false;
        for (size_t i = 0; i < 3; ++i) {
            size_t prior = i ? 32 : 0;
            if (i)
                memcpy(input, blocks + (i - 1) * 32, 32);
            memcpy(input + prior, nonce, 32);
            input[prior + 32] = i + 1;
            if (!mac(conversation.value, 32, input, prior + 33, blocks + 32 * i))
                return false;
        }
        return true;
    }
    void crypt(uint8_t *body, size_t n) {
        chacha20_ctx ctx;
        chacha20_init_ctx(&ctx, blocks, blocks + 32);
        chacha20_encrypt(&ctx, body, body, n);
        wipe(&ctx, sizeof ctx);
    }
    bool tag(uint8_t *packet, size_t len, uint8_t *out) {
        return mac(blocks + 44, 32, packet + 1, len - 33, out);
    }
};
} // namespace
static bool encode(const Key &key, const char *peer, const char *plain, Text &out, bool reusable,
                   size_t limit) {
    out.reset();
    if (!plain)
        return false;
    size_t n = strlen(plain);
    if (!n || n > 262144 || !utf8(plain, n))
        return false;
    size_t prefix = n < 65536 ? 2 : 6;
    const size_t bytes = packetSize(n);
    const size_t encoded = encodedSize(n);
    // Even the payload alone must fit the enclosing Nostr event. Expand into
    // the same buffer after authentication instead of retaining a second copy.
    Text buf;
    if (encoded > limit || !buf.resize(encoded))
        return false;
    uint8_t *p = reinterpret_cast<uint8_t *>(buf.data());
    p[0] = 2;
    Keys keys;
    if (!randomBytes(p + 1, 32) || !keys.derive(key, peer, p + 1, reusable))
        return false;
    uint8_t *body = p + 33;
    memset(body, 0, bytes - 65);
    for (size_t i = 0; i < (prefix == 2 ? 2u : 4u); i++)
        body[prefix - 1 - i] = n >> (8 * i);
    memcpy(body + prefix, plain, n);
    keys.crypt(body, bytes - 65);
    if (!keys.tag(p, bytes, p + bytes - 32) || !encode64InPlace(buf, bytes))
        return false;
    out = std::move(buf);
    keys.conversation.remember();
    return true;
}
static bool decode(const Key &key, const char *peer, const char *payload, Text &out, bool reusable) {
    out.reset();
    Text buf;
    if (!payload || strlen(payload) > 349620 || !decode64(payload, strlen(payload), buf) ||
        buf.size() < 99)
        return false;
    uint8_t *p = reinterpret_cast<uint8_t *>(buf.data());
    Keys keys;
    uint8_t tag[32];
    if (*p != 2 || !keys.derive(key, peer, p + 1, reusable) || !keys.tag(p, buf.size(), tag))
        return false;
    volatile uint8_t diff = 0;
    for (size_t i = 0; i < 32; i++)
        diff |= tag[i] ^ p[buf.size() - 32 + i];
    if (diff)
        return false;
    uint8_t *body = p + 33;
    keys.crypt(body, buf.size() - 65);
    size_t n = body[0] * 256 + body[1], prefix = 2;
    if (!n) {
        prefix = 6;
        for (size_t i = 2; i < 6; i++)
            n = n * 256 + body[i];
        if (n < 65536)
            return false;
    }
    if (n > 262144 || buf.size() != 65 + prefix + padded(n))
        return false;
    for (size_t i = prefix + n; i < buf.size() - 65; ++i)
        if (body[i])
            return false;
    if (!utf8(reinterpret_cast<char *>(body + prefix), n) || !out.resize(n))
        return false;
    memcpy(out.data(), body + prefix, n);
    keys.conversation.remember();
    return true;
}
bool encrypt(const Key &key, const char *peer, const char *plain, Text &out) {
    return encode(key, peer, plain, out, true, 349620);
}
bool decrypt(const Key &key, const char *peer, const char *payload, Text &out) {
    return decode(key, peer, payload, out, true);
}
} // namespace Nip44
namespace Nip17 {
static bool timestamp(uint64_t now, uint64_t &t) {
    uint32_t v;
    if (now < 172800 || !randomBytes(&v, sizeof v))
        return false;
    t = now - v % 172800;
    return true;
}
bool wrap(const Key &key, const char *recipient, const char *text, uint64_t now, Text &result,
          size_t limit, bool own) {
    result.reset();
    uint8_t check[32];
    uint64_t date;
    if (!text || !decodeHex(recipient, check, 32) || limit < 512 || limit > 262144)
        return false;
    const char *peer = own ? key.publicKey() : recipient;
    const char *who[] = {"p", recipient, nullptr};
    Tag tags[] = {who, nullptr};
    Text json, cipher;
    // Reject impossible wraps before building the seal. Even ignoring both
    // event headers, the rumor must survive two padding and encoding steps.
    if (!build(key, Kinds::ChatMessage, now, text, tags, json, limit, true) ||
        Nip44::encodedSize(Nip44::encodedSize(json.size())) > limit ||
        !Nip44::encode(key, peer, json.c_str(), cipher, true, limit) || !timestamp(now, date))
        return false;
    json.reset();
    if (!signEvent(key, Kinds::Seal, date, cipher.c_str(), nullptr, json, limit))
        return false;
    cipher.reset();
    Key ephemeral;
    // An outer gift wrap always has a fresh identity. Keep these one-time keys out of the cache.
    if (!ephemeral.generate() || !Nip44::encode(ephemeral, peer, json.c_str(), cipher, false, limit) ||
        !timestamp(now, date))
        return false;
    json.reset();
    who[1] = peer;
    return signEvent(ephemeral, Kinds::GiftWrap, date, cipher.c_str(), tags, result, limit);
}
bool open(const Key &key, const Event &outer, Text &text, char *author, char *id, uint64_t &ts) {
    text.reset();
    author[0] = id[0] = 0;
    ts = 0;
    if (outer.kind != Kinds::GiftWrap || !outer.hasTag("p", key.publicKey()))
        return false;
    std::unique_ptr<Fields> f(new (std::nothrow) Fields);
    Text seal, rumor;
    if (!f || !Nip44::decode(key, outer.pubkey, outer.content, seal, false))
        return false;
    Parser a(seal.data(), seal.size());
    Event inner;
    if (!a.event(inner, *f) || !a.done() || inner.kind != Kinds::Seal || inner.tags[0] ||
        !valid(inner) || !Nip44::decrypt(key, inner.pubkey, inner.content, rumor))
        return false;
    Parser b(rumor.data(), rumor.size());
    Event message;
    if (!b.event(message, *f, true) || !b.done() || message.kind != Kinds::ChatMessage ||
        strcmp(inner.pubkey, message.pubkey) || !valid(message, true) ||
        (strcmp(message.pubkey, key.publicKey()) && !message.hasTag("p", key.publicKey())) ||
        !text.assign(message.content))
        return false;
    strcpy(author, message.pubkey);
    strcpy(id, message.id);
    ts = message.createdAt;
    return true;
}
bool unwrap(const Key &key, const char *json, size_t n, Text &text, char *author, char *id,
            uint64_t &ts) {
    text.reset();
    author[0] = id[0] = 0;
    ts = 0;
    std::unique_ptr<Fields> f(new (std::nothrow) Fields);
    Text buf;
    if (!json || n > 262144 || !f || !buf.resize(n))
        return false;
    memcpy(buf.data(), json, n);
    Parser p(buf.data(), n);
    Event e;
    return p.event(e, *f) && p.done() && valid(e) && open(key, e, text, author, id, ts);
}
} // namespace Nip17
} // namespace Nostr
