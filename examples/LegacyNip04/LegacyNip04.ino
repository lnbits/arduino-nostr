// Deprecated. Enable NOSTR_ENABLE_NIP04 for every C++ compilation unit.
#ifdef NOSTR_ENABLE_NIP04
#include <WiFi.h>
#include <Nostr.h>
#include <time.h>
SET_LOOP_TASK_STACK_SIZE(16384);

// Use a local copy of this sketch for credentials. Keep it out of version control.
const char *ssid = "";
const char *password = "";
const char *relay = "wss://relay.damus.io";
Nostr::Client nostr;

// Use only a disposable test identity. Do not print the private key.
Nostr::Key key;
const char *testSecretHex = "";

void onResult(const char *url, const char *id, Nostr::Delivery status,
              const char *reason, Nostr::Copy copy) {
  Serial.printf("Relay %s event %.8s outcome %u copy %u\n",
                url, id, unsigned(status), unsigned(copy));
}

const char *recipient = "";
bool sendEncrypted() {
  Nostr::Text payload, event;
  const char *p[] = {"p", recipient, nullptr};
  Nostr::Tag tags[] = {p, nullptr};
  return Nostr::Nip04::encrypt(key, recipient, "sensor ready", payload) &&
         Nostr::signEvent(key, Nostr::Kinds::LegacyDM, time(nullptr), payload.c_str(), tags, event) &&
         nostr.publish(event.c_str());
}
void onEncrypted(const Nostr::Event &e, const char *) {
  Nostr::Text plain;
  if (e.hasTag("p", key.publicKey()) &&
      Nostr::Nip04::decrypt(key, e, plain)) Serial.println("Decrypted a verified event.");
}

void onError(Nostr::Error error, const char *url) {
  Serial.printf("Relay %s reported code %u\n", url, unsigned(error));
}

void setup() {
  Serial.begin(115200);
  Serial.println("NIP-04 is deprecated. Use a disposable key for this test.");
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
  if (!nostr.begin(relay)) {
    Serial.println("Check relay URL and memory.");
    return;
  }
  nostr.onError(onError);
  if (!key.load(testSecretHex) || !nostr.identity(key)) {
    Serial.println("Configure a disposable 64-character hex secret.");
    return;
  }
  nostr.onDelivery(onResult);
  Nostr::Filter f(Nostr::Kinds::LegacyDM);
  f.tagValue = key.publicKey();
  if (!nostr.subscribe(f, onEncrypted)) Serial.println("Subscription failed.");
  Serial.println("Type E to publish one deprecated kind 4 message.");
}

void loop() {
  nostr.loop();
  if (Serial.read() == 'E' && !sendEncrypted()) Serial.println("Send failed.");
  delay(1);
}
#else
void setup() {
  Serial.begin(115200);
  Serial.println("Legacy NIP-04 is disabled. See the migration guide.");
}
void loop() { delay(100); }
#endif
