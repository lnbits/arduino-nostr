#pragma once
#include "../Nostr.h"
namespace Nostr {
namespace detail {
enum class Storage { Default, External, Internal };
void *allocateBuffer(size_t bytes, Storage storage);
void freeBuffer(void *p, size_t bytes, Storage storage);
void wipe(void *, size_t);
bool randomBytes(void *, size_t);
bool digest(const void *, size_t, uint8_t *, bool sha1 = false);
bool mac(const uint8_t *, size_t, const uint8_t *, size_t, uint8_t *);
bool decodeHex(const char *, uint8_t *, size_t);
void hex(const uint8_t *, size_t, char *);
bool schnorr(const char *, const uint8_t *, const char *);
bool encode64(const uint8_t *, size_t, Text &);
bool encode64InPlace(Text &packet, size_t binarySize);
bool decode64(const char *, size_t, Text &);
bool utf8(const char *, size_t);
struct Endpoint {
    char host[129] = {}, path[194] = {};
    uint16_t port = 443;
    bool parse(const char *);
};
class Transport {
  public:
    virtual ~Transport() = default;
    virtual uint32_t millis() = 0;
    virtual uint64_t unixTime() = 0;
    // 0 = would block, -1 = failed or closed, positive = progress.
    virtual int connect(unsigned, const Endpoint &, const char *ca) = 0;
    virtual int read(unsigned, uint8_t *, size_t) = 0;
    virtual int write(unsigned, const uint8_t *, size_t) = 0;
    virtual void close(unsigned) = 0;
    // An inbox-only spare has no monitoring connection to restore.
    virtual void release(unsigned) {}
};
Transport *platform();
} // namespace detail
} // namespace Nostr
