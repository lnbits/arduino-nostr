#include <WiFi.h>
#include <Nostr.h>
#include <time.h>
SET_LOOP_TASK_STACK_SIZE(16384);

// Use a local copy of this sketch for credentials. Keep it out of version control.
const char *ssid = "";
const char *password = "";
const char *relay = "wss://relay.damus.io";
Nostr::Client nostr;

void onNote(const Nostr::Event &event, const char *url) {
  Serial.printf("%s  %.8s  %.100s\n", url, event.pubkey, event.content);
}

void onError(Nostr::Error error, const char *url) {
  Serial.printf("Relay %s reported code %u\n", url, unsigned(error));
}

void setup() {
  Serial.begin(115200);
  if (!*ssid) {
    Serial.println("Set the Wi-Fi network in your local sketch.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(50);
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi failed. Check the network and reset.");
    return;
  }
  configTime(0, 0, "pool.ntp.org");
  while (time(nullptr) < 1700000000 && millis() - start < 40000) delay(50);
  if (time(nullptr) < 1700000000) {
    Serial.println("Clock sync failed. TLS needs the correct date.");
    return;
  }
  Nostr::RelayPool pool;
  if (!pool.primary(relay) || !pool.primary("wss://nos.lol") ||
      !pool.backup("wss://relay.primal.net") || !nostr.begin(pool)) {
    Serial.println("Check the relay list and available memory.");
    return;
  }
  nostr.onError(onError);
  Nostr::Filter notes(Nostr::Kinds::TextNote);
  notes.limit = 2;
  notes.recoveryLimit = 8;
  // Set notes.author to a 64-character hex public key to limit the feed.
  if (!nostr.subscribe(notes, onNote)) Serial.println("Subscription failed.");
}

void loop() {
  nostr.loop();
  static uint32_t last;
  if (millis() - last >= 10000) {
    last = millis();
    const auto &s = nostr.stats();
    Serial.printf("%u connected, %u duplicates, %u drops, %u B peak RX\n",
                  s.connected, s.duplicates, s.exhausted + s.oversize, unsigned(s.peakRx));
  }
  delay(1);
}
