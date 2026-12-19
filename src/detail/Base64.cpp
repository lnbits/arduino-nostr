#include "Platform.h"
namespace Nostr {
namespace detail {
static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
// Encode backwards. Each group is loaded before writing, so p and s may alias.
static void expand(const uint8_t *s, size_t n, char *dest) {
    for (size_t group = (n + 2) / 3; group;) {
        size_t j = 3 * --group;
        char *p = dest + 4 * group;
        unsigned v = unsigned(s[j]) << 16;
        if (j + 1 < n)
            v |= s[j + 1] << 8;
        if (j + 2 < n)
            v |= s[j + 2];
        *p++ = alphabet[v >> 18];
        *p++ = alphabet[(v >> 12) & 63];
        *p++ = j + 1 < n ? alphabet[(v >> 6) & 63] : '=';
        *p++ = j + 2 < n ? alphabet[v & 63] : '=';
    }
}
bool encode64(const uint8_t *s, size_t n, Text &out) {
    if (n > 786432 || !out.resize((n + 2) / 3 * 4))
        return false;
    expand(s, n, out.data());
    return true;
}
bool encode64InPlace(Text &buf, size_t n) {
    if (!buf || n > 786432 || buf.size() != (n + 2) / 3 * 4)
        return false;
    expand(reinterpret_cast<const uint8_t *>(buf.data()), n, buf.data());
    return true;
}
bool decode64(const char *s, size_t n, Text &out) {
    out.reset();
    if (!n || n % 4 || n > 1048576)
        return false;
    size_t pad = (s[n - 1] == '=') + (s[n - 2] == '=');
    Text tmp;
    if (!tmp.resize(n / 4 * 3 - pad))
        return false;
    unsigned acc = 0, bits = 0;
    size_t j = 0;
    for (size_t i = 0; i < n - pad; i++) {
        const char *c = strchr(alphabet, s[i]);
        if (!c || !*c)
            return false;
        acc = acc * 64 + unsigned(c - alphabet);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            tmp.data()[j++] = char(acc >> bits);
        }
    }
    if ((acc & ((1u << bits) - 1)) || j != tmp.size())
        return false;
    out = static_cast<Text &&>(tmp);
    return true;
}
} // namespace detail
} // namespace Nostr
