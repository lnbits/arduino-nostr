#pragma once
#include "Wire.h"
#include "Json.h"
#include <memory>
namespace Nostr {
namespace Nip17 {
bool open(const Key &, const Event &, Text &, char *, char *, uint64_t &);
}
namespace detail {
constexpr unsigned MaxSubs = 6;
struct History {
    uint8_t ids[16][32] = {};
    unsigned next = 0, count = 0;
    bool seen(const char *id);
};
struct Cursor {
    uint64_t last = 0;
    uint32_t started = 0;
    unsigned received = 0;
    size_t bytes = 0;
    bool sent = false, history = false, recover = false, ever = false, gap = false;
    bool closed = false, waitAuth = false;
};
struct Sub {
    Subscription handle = 0;
    Filter filter;
    char author[65] = {}, id[65] = {}, value[193] = {};
    OnEvent callback = nullptr;
    Cursor cursor[3];
    History recent;
    bool direct = false, lookup = false;
    bool matches(const Event &) const;
    bool request(unsigned, Text &);
};
struct Slot {
    Socket sock;
    char url[193] = {}, restore[193] = {};
    uint32_t retryAt = 0;
    uint8_t failures = 0;
    bool dialed = false;
    char challenge[257] = {}, authId[65] = {};
    uint32_t authAt = 0;
    bool approved = false, authenticated = false, paused = false, temporary = false;
    Subscription closing[MaxSubs] = {};
};
struct Target {
    char url[193] = {};
    bool pending = false, started = false, everSent = false;
    uint8_t retries = 0;
    uint32_t since = 0;
};
struct Publish {
    Target dest[3];
    Text frame;
    char id[65] = {};
    uint32_t created = 0;
    Copy copy = Copy::Public;
    bool active() const { return id[0] != 0; }
    Delivery interrupted(const Socket &s) const {
        // send() only queues a frame. Distinguish a stalled socket before the first write.
        return frame && s.payload == frame.c_str() && !s.pos && !s.sent ? Delivery::NotSent
                                                                        : Delivery::DeliveryUnknown;
    }
};
struct Inbox {
    char url[193] = {}, id[65] = {};
    uint64_t date = 0;
    void consider(const Event &);
};
struct DM {
    enum Stage { None, Lookup, Connect, Await, Finish } stage = None;
    Text text;
    char peer[65] = {};
    Inbox inbox[2];
    Subscription query[2] = {};
    unsigned copy = 0, slot = 0;
    uint32_t start = 0;
    uint64_t time = 0;
    bool switched = false, lookupTimeout = false;
};
struct State final : Sink {
    Transport &t;
    Config cfg;
    RelayPool pool;
    Pool memory;
    Fields fields;
    std::unique_ptr<Slot[]> slots;
    Sub subs[MaxSubs];
    Publish job;
    DM dm;
    const Key *key = nullptr;
    Text permissions[6];
    char identity[65] = {};
    unsigned permissionCount = 0, nextBackup = 0, turn = 0;
    Subscription generation = 0;
    OnError report = nullptr;
    OnDelivery receipt = nullptr;
    OnMessage onDirect = nullptr;
    bool owns = false, polling = false, cancelling = false;
    State(Transport &io, const Config &c, const RelayPool &p) : t(io), cfg(c), pool(p) {}
    unsigned capacity() const {
        // At most one unused slot can be needed for a temporary inbox.
        return cfg.profile == Profile::Psram && pool.count() > 1 ? 3u : 2u;
    }
    // Inbox work can borrow one unused physical slot without interrupting a primary.
    unsigned links() const { return pool.count() + (dm.switched && dm.slot == pool.count() ? 1u : 0u); }
    ~State();
    bool init();
    void tick();
    void service(unsigned);
    void lose(unsigned, bool planned = false);
    void message(unsigned, char *, size_t) override;
    void error(unsigned, Error) override;
    void deliver(unsigned, Sub &, const Event &, size_t);
    void gap(unsigned, Cursor &);
    void resetSubs(unsigned);
    Sub *find(Subscription);
    Subscription add(const Filter &, OnEvent, bool direct = false, bool lookup = false);
    bool remove(Subscription);
    bool startPublish(const char *, const char *, uint8_t, Copy);
    void outcome(unsigned, Delivery, const char *);
    void checkPublish();
    void authenticate(unsigned);
    bool permitted(unsigned) const;
    bool beginDM(const char *, const char *);
    void driveDM();
    void restore();
    void cancel();
    void failDM(Error);
};
} // namespace detail
} // namespace Nostr
