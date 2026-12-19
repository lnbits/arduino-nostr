#pragma once
#include <Nostr.h>

namespace lab {
// A terminal outcome releases the scheduler, even when the relay never
// acknowledged the copy. Keep successes separate for the strict final check.
struct DirectProgress {
    uint32_t started = 0, recipient = 0, sender = 0;
    bool waiting = false;

    void begin() {
        ++started;
        waiting = true;
    }
    void record(const char *url, Nostr::Delivery status, Nostr::Copy copy) {
        if (copy == Nostr::Copy::Recipient) {
            if (status == Nostr::Delivery::Accepted)
                ++recipient;
            else if (!url || !*url)
                waiting = false; // No recipient inbox found. No sender copy follows.
        } else if (copy == Nostr::Copy::Sender) {
            if (status == Nostr::Delivery::Accepted)
                ++sender;
            waiting = false;
        }
    }
    bool passed() const { return started && started == recipient && started == sender && !waiting; }
};
} // namespace lab
