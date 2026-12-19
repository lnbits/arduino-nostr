#include "State.h"
#include <memory>
#include <new>
namespace Nostr {
namespace detail {
bool State::permitted(unsigned i) const {
    if (!key || !*identity || strcmp(identity, key->publicKey()))
        return false;
    for (unsigned k = 0; k < permissionCount; k++)
        if (!strcmp(permissions[k].c_str(), slots[i].url))
            return true;
    return false;
}
void State::authenticate(unsigned i) {
    Slot &slot = slots[i];
    slot.approved = false;
    if (!permitted(i) || t.unixTime() < 1000000000) {
        error(i, Error::AuthRequired);
        return;
    }
    const char *url[] = {"relay", slot.url, nullptr};
    const char *challenge[] = {"challenge", slot.challenge, nullptr};
    Tag tags[] = {url, challenge, nullptr};
    Text event, frame;
    if (!signEvent(*key, Kinds::Authentication, t.unixTime(), "", tags, event, cfg.maxMessage) ||
        !write(frame, cfg.maxMessage,
               [&](Writer &w) {
                   w.raw("[\"AUTH\",");
                   w.raw(event.c_str());
                   w.raw("]");
               }) ||
        !slot.sock.sendOwned(frame, t.millis())) {
        error(i, Error::Crypto);
        return;
    }
    // The ID is taken from the event we just serialized locally.
    Parser p(event.data(), event.size());
    Event e;
    if (p.event(e, fields)) {
        strcpy(slot.authId, e.id);
        slot.authAt = t.millis();
    }
}
bool State::startPublish(const char *json, const char *url, uint8_t retries, Copy copy) {
    if (!json || job.active() || retries > 3)
        return false;
    const size_t n = strlen(json);
    constexpr char prefix[] = "[\"EVENT\",";
    if (n > cfg.maxMessage - sizeof prefix)
        return false;
    // Validate in the outgoing allocation. The parser unescapes in place, so
    // restore the caller's exact signed JSON once the ID has been copied.
    Text frame;
    if (!frame.resize(n + sizeof prefix))
        return false;
    memcpy(frame.data(), json, n + 1);
    // Publishing inside onEvent must preserve the callback's borrowed tags.
    std::unique_ptr<Fields> scratch(new (std::nothrow) Fields);
    if (!scratch)
        return false;
    Parser p(frame.data(), n);
    Event event;
    if (!p.event(event, *scratch) || !p.done() || !valid(event) || event.kind == Kinds::Authentication)
        return false;
    unsigned count = 0;
    for (unsigned i = 0; i < links(); ++i) {
        if (url && strcmp(url, slots[i].url))
            continue;
        Target &d = job.dest[i];
        d.pending = true;
        d.started = false;
        d.everSent = false;
        d.retries = retries;
        strcpy(d.url, slots[i].url);
        count++;
    }
    if (!count)
        return false;
    strcpy(job.id, event.id);
    memcpy(frame.data(), prefix, sizeof prefix - 1);
    memcpy(frame.data() + sizeof prefix - 1, json, n);
    frame.data()[frame.size() - 1] = ']';
    job.created = t.millis();
    job.copy = copy;
    job.frame = std::move(frame);
    memory.stats.pendingResults = count;
    memory.stats.liveTx = job.frame.size();
    if (memory.stats.peakTx < memory.stats.liveTx)
        memory.stats.peakTx = memory.stats.liveTx;
    return true;
}
void State::outcome(unsigned i, Delivery result, const char *reason) {
    Target &d = job.dest[i];
    if (!d.pending)
        return;
    if (result == Delivery::NotSent && d.everSent)
        result = Delivery::DeliveryUnknown;
    if (result == Delivery::DeliveryUnknown && d.retries && !cancelling &&
        t.millis() - job.created < 4 * cfg.timeoutMs) {
        d.everSent = true;
        --d.retries;
        d.started = false;
        return;
    }
    d.pending = false;
    --memory.stats.pendingResults;
    if (receipt)
        receipt(d.url, job.id, result, reason, job.copy);
}
void State::checkPublish() {
    if (!job.active())
        return;
    bool done = true, retain = false;
    for (unsigned i = 0; i < links(); ++i) {
        Target &d = job.dest[i];
        Slot &slot = slots[i];
        uint32_t now = t.millis();
        if (d.pending) {
            if (strcmp(d.url, slot.url))
                outcome(i, d.started ? Delivery::DeliveryUnknown : Delivery::NotSent, "relay changed");
            else if (d.started && now - d.since >= cfg.timeoutMs) {
                if (slot.sock.payload == job.frame.c_str())
                    lose(i);
                else
                    outcome(i, Delivery::DeliveryUnknown, "timeout");
            } else if (!d.started &&
                       now - job.created >= (job.copy == Copy::Public ? 4u : 1u) * cfg.timeoutMs)
                outcome(i, Delivery::NotSent, "not connected");
        }
        const bool writing = job.frame && slot.sock.payload == job.frame.c_str();
        if (writing || (d.pending && (!d.started || d.retries)))
            retain = true;
        if (d.pending || writing)
            done = false;
    }
    // Keep IDs and per-relay deadlines while waiting for ACKs. Only outstanding
    // writes or an explicit retry budget need the potentially large signed body.
    if (!retain) {
        job.frame.reset();
        memory.stats.liveTx = 0;
    }
    if (done) {
        job.id[0] = 0;
        if (dm.stage == DM::Await)
            dm.stage = DM::Finish;
    }
}
void Inbox::consider(const Event &e) {
    if (*id && (e.createdAt < date || (e.createdAt == date && strcmp(e.id, id) >= 0)))
        return;
    date = e.createdAt;
    strcpy(id, e.id);
    url[0] = 0;
    for (auto p = e.tags; *p; p++) {
        Endpoint endpoint;
        if (!strcmp((*p)[0], "relay") && (*p)[1] && endpoint.parse((*p)[1])) {
            strcpy(url, (*p)[1]);
            return;
        }
    }
}
bool State::beginDM(const char *peer, const char *plain) {
    uint8_t pub[32];
    if (!key || strcmp(identity, key->publicKey()) || dm.stage != DM::None || job.active() ||
        !decodeHex(peer, pub, 32) || !plain || strlen(plain) > cfg.maxMessage ||
        t.unixTime() < 1000000000)
        return false;
    dm = DM();
    dm.time = t.unixTime();
    // Preflight both encoded envelopes before interrupting monitoring or transmitting.
    Text trial;
    if (!Nip17::wrap(*key, peer, plain, dm.time, trial, cfg.maxMessage - 10) ||
        !Nip17::wrap(*key, peer, plain, dm.time, trial, cfg.maxMessage - 10, true) ||
        !dm.text.assign(plain))
        return false;
    strcpy(dm.peer, peer);
    Filter f(Kinds::InboxRelays);
    f.limit = 1;
    f.author = peer;
    dm.query[0] = add(f, nullptr, false, true);
    f.author = identity;
    dm.query[1] = add(f, nullptr, false, true);
    if (!dm.query[0] || !dm.query[1]) {
        remove(dm.query[0]);
        remove(dm.query[1]);
        dm.text.reset();
        return false;
    }
    dm.start = t.millis();
    dm.stage = DM::Lookup;
    return true;
}
void State::restore() {
    if (!dm.switched)
        return;
    Slot &s = slots[dm.slot];
    lose(dm.slot, true);
    if (dm.slot >= pool.count())
        t.release(dm.slot);
    strcpy(s.url, s.restore);
    s.restore[0] = 0;
    s.temporary = false;
    dm.switched = false;
}
void State::failDM(Error e) {
    if (report)
        report(e, dm.inbox[dm.copy].url);
    if (receipt)
        receipt(dm.inbox[dm.copy].url, "", Delivery::NotSent, "inbox unavailable",
                dm.copy ? Copy::Sender : Copy::Recipient);
    dm.stage = DM::Finish;
}
void State::driveDM() {
    if (dm.stage == DM::None || dm.stage == DM::Await)
        return;
    if (dm.stage == DM::Finish) {
        restore();
        if (dm.copy++ || !dm.inbox[0].url[0]) {
            dm.text.reset();
            dm.stage = DM::None;
            return;
        }
        dm.stage = DM::Connect;
        dm.start = t.millis();
        return;
    }
    if (dm.stage == DM::Lookup) {
        bool ready = true;
        for (auto h : dm.query) {
            Sub *s = find(h);
            if (!s) {
                cancel();
                return;
            }
            for (unsigned i = 0; i < pool.count(); i++)
                if (!s->cursor[i].sent || s->cursor[i].history)
                    ready = false;
        }
        if (!ready && t.millis() - dm.start < cfg.timeoutMs)
            return;
        dm.lookupTimeout = !ready || t.millis() - dm.start >= cfg.timeoutMs;
        for (auto &h : dm.query) {
            remove(h);
            h = 0;
        }
        dm.stage = DM::Connect;
        dm.start = t.millis();
    }
    const char *url = dm.inbox[dm.copy].url;
    if (!*url) {
        failDM(dm.lookupTimeout ? Error::Timeout : Error::InboxUnavailable);
        return;
    }
    if (t.millis() - dm.start >= cfg.timeoutMs) {
        failDM(Error::Timeout);
        return;
    }
    unsigned i = 0;
    for (; i < links(); i++)
        if (!strcmp(url, slots[i].url))
            break;
    if (i == links()) {
        if (dm.switched) {
            failDM(Error::Disconnected);
            return;
        }
        const unsigned maximum = capacity();
        unsigned index = pool.count();
        if (index == maximum)
            for (unsigned j = 0; j < pool.count(); j++) {
                Socket &sock = slots[j].sock;
                if (sock.link == Link::Idle) {
                    index = j;
                    break;
                }
                if (!sock.busy() && !sock.rx.fragment && !sock.rx.have && !*slots[j].authId)
                    index = j;
            }
        if (index == maximum)
            return;
        dm.slot = index;
        dm.switched = true;
        Slot &s = slots[index];
        strcpy(s.restore, s.url);
        s.temporary = true;
        lose(index, true);
        strcpy(s.url, url);
        return;
    }
    Slot &slot = slots[i];
    if (slot.sock.link == Link::Ready && t.millis() - slot.sock.readyAt < 150)
        return;
    if (*slot.challenge && !slot.authenticated && !slot.approved && !*slot.authId) {
        failDM(Error::AuthRequired);
        return;
    }
    if (slot.sock.link != Link::Ready || slot.sock.busy() || *slot.authId)
        return;
    Text event;
    if (!Nip17::wrap(*key, dm.peer, dm.text.c_str(), dm.time, event, cfg.maxMessage - 10,
                     dm.copy != 0) ||
        !startPublish(event.c_str(), url, 0, dm.copy ? Copy::Sender : Copy::Recipient)) {
        failDM(Error::Crypto);
        return;
    }
    dm.stage = DM::Await;
}
void State::cancel() {
    if (cancelling)
        return;
    cancelling = true;
    if (job.active()) {
        for (unsigned i = 0; i < links(); ++i) {
            Delivery status = job.dest[i].started ? job.interrupted(slots[i].sock) : Delivery::NotSent;
            if (job.frame && slots[i].sock.payload == job.frame.c_str())
                lose(i, true);
            outcome(i, status, "cancelled");
        }
        job.frame.reset();
        job.id[0] = 0;
        memory.stats.liveTx = 0;
    }
    if (dm.stage != DM::None) {
        for (auto h : dm.query)
            remove(h);
        restore();
        dm.text.reset();
        dm.stage = DM::None;
    }
    cancelling = false;
}
} // namespace detail
} // namespace Nostr
