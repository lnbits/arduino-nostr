#pragma once
#include "Platform.h"
#include <utility>
namespace Nostr {
namespace detail {
// Pointers into the current mutable receive buffer. One workspace per client.
struct Fields {
    Tag tags[65];
    const char *items[256];
};
class Parser {
    char *p, *end;
    void ws();
    int code();
    bool tags(Fields &);

  public:
    Parser(char *buf, size_t n) : p(buf), end(buf + n) {}
    bool take(char);
    bool done();
    const char *string();
    bool number(uint64_t &);
    bool boolean(bool &);
    bool event(Event &, Fields &, bool unsignedRumor = false);
};
struct Hash;
class Writer {
    char *out;
    size_t limit;
    Hash *hash;

  public:
    size_t size = 0;
    bool ok = true;
    Writer(char *data, size_t max, Hash *h = nullptr) : out(data), limit(max), hash(h) {}
    void append(const char *, size_t);
    void raw(const char *s) {
        if (s)
            append(s, strlen(s));
        else
            ok = false;
    }
    void string(const char *);
    void number(uint64_t);
    void tags(Tags);
    void object(const Event &);
};
template <class F> bool write(Text &text, size_t limit, const F &emit) {
    Writer len(nullptr, limit);
    emit(len);
    Text tmp;
    if (!len.ok || !tmp.resize(len.size))
        return false;
    Writer w(tmp.data(), len.size);
    emit(w);
    if (!w.ok || w.size != len.size)
        return false;
    text = std::move(tmp);
    return true;
}
bool valid(const Event &, bool unsignedRumor = false);
bool build(const Key &, uint16_t, uint64_t, const char *, Tags, Text &, size_t, bool unsignedRumor);
} // namespace detail
} // namespace Nostr
