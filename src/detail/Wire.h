#pragma once
#include "Platform.h"

namespace Nostr {
namespace detail {
struct Sink {
    virtual void message(unsigned, char *, size_t) = 0;
    virtual void error(unsigned, Error) = 0;
};
struct Pool {
    Text buffers[3];
    bool taken[3] = {};
    unsigned count = 0;
    size_t cap = 0;
    Stats stats;
    bool init(const Config &);
    int acquire();
};
struct Reader {
    uint8_t header[10] = {}, control[125] = {};
    size_t have = 0, need = 2, used = 0, controlLen = 0;
    uint64_t left = 0;
    int loan = -1;
    bool fragment = false, drop = false;
    uint32_t start = 0;
    char small[513];
    void clear(Pool &);
    void skip(Pool &, Sink &, unsigned, Error);
    bool feed(Pool &, Sink &, unsigned, uint32_t, const uint8_t *, size_t);
    bool pong = false;
};
enum class Link { Idle, Connecting, Upgrade, Ready };
struct Socket {
    Endpoint endpoint;
    Reader rx;
    Link link = Link::Idle;
    uint32_t started = 0, wrote = 0, lastRead = 0, readyAt = 0;
    Text request, response;
    char accept[29] = {};
    size_t offset = 0;
    Text owned;
    const char *payload = nullptr;
    size_t length = 0, sent = 0, pending = 0, pos = 0;
    uint8_t mask[4], wire[526];
    bool busy() const { return payload != nullptr; }
    bool send(const char *, size_t, uint32_t, uint8_t op = 1);
    bool sendOwned(Text &, uint32_t);
    bool flush(Transport &, unsigned);
    bool pump(Transport &, Pool &, Sink &, unsigned, const Config &);
    void close(Transport &, Pool &, unsigned);
};
} // namespace detail
} // namespace Nostr
