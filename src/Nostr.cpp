#include "detail/State.h"
#include <new>
namespace Nostr {
using namespace detail;
Client::~Client() { delete state; }
void Client::end() {
    if (state && !state->polling && !state->cancelling) {
        if (state->key)
            state->key->clearPeerCache();
        delete state;
        state = nullptr;
    }
}
bool Client::begin(const RelayPool &p, const Config &c) {
    if (state)
        return false;
    Transport *io = driver ? driver : platform();
    if (!io)
        return false;
    State *s = new (std::nothrow) State(*io, c, p);
    if (!s) {
        if (!driver)
            delete io;
        return false;
    }
    s->owns = !driver;
    if (!s->init()) {
        delete s;
        return false;
    }
    state = s;
    return true;
}
bool Client::begin(const char *url, const Config &c) {
    RelayPool p;
    return p.primary(url) && begin(p, c);
}
void Client::loop() {
    if (state)
        state->tick();
}
bool Client::identity(const Key &k) {
    if (!state || !*k.publicKey() || state->key)
        return false;
    state->key = &k;
    strcpy(state->identity, k.publicKey());
    return true;
}
bool Client::allowAuth(const char *url, const char *pub) {
    Endpoint ep;
    if (!state || !state->key || !pub || strcmp(state->identity, pub) || !ep.parse(url))
        return false;
    for (unsigned i = 0; i < state->permissionCount; i++)
        if (!strcmp(state->permissions[i].c_str(), url))
            return true;
    if (state->permissionCount >= 6 || !state->permissions[state->permissionCount].assign(url))
        return false;
    ++state->permissionCount;
    for (unsigned i = 0; i < state->links(); ++i) {
        auto &s = state->slots[i];
        if (!strcmp(s.url, url) && *s.challenge)
            s.approved = true;
    }
    return true;
}
void Client::onError(OnError cb) {
    if (state)
        state->report = cb;
}
void Client::onDelivery(OnDelivery cb) {
    if (state)
        state->receipt = cb;
}
Subscription Client::subscribe(const Filter &f, OnEvent cb) { return state ? state->add(f, cb) : 0; }
bool Client::unsubscribe(Subscription h) { return state && state->remove(h); }
bool Client::publish(const char *json, const char *url, uint8_t retries) {
    return state && state->dm.stage == DM::None &&
           state->startPublish(json, url, retries, Copy::Public);
}
bool Client::publishNote(const char *content, const char *url, uint8_t retries) {
    if (!state || !state->key || state->t.unixTime() < 1000000000)
        return false;
    Text json;
    return signEvent(*state->key, Kinds::TextNote, state->t.unixTime(), content, nullptr, json,
                     state->cfg.maxMessage - 10) &&
           publish(json.c_str(), url, retries);
}
bool Client::listenDirect(OnMessage cb) {
    if (!state || !state->key || state->onDirect || !cb)
        return false;
    Filter f(Kinds::GiftWrap);
    f.tagValue = state->identity;
    if (!state->add(f, nullptr, true))
        return false;
    state->onDirect = cb;
    return true;
}
bool Client::sendDirectMessage(const char *who, const char *text) {
    return state && state->beginDM(who, text);
}
void Client::cancel() {
    if (state && !state->polling)
        state->cancel();
}
const Stats &Client::stats() const {
    static const Stats empty;
    return state ? state->memory.stats : empty;
}
} // namespace Nostr
