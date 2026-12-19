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
  if (!nostr.begin(relay)) {
    Serial.println("Check relay URL and memory.");
    return;
  }
  nostr.onError(onError);
  Nostr::Filter notes(Nostr::Kinds::TextNote);
  notes.limit = 1;
  if (!nostr.subscribe(notes, onNote)) Serial.println("Subscription failed.");
  // Reading works without a key. Publishing requires both a key and a command.
  if (*testSecretHex && key.load(testSecretHex) && nostr.identity(key)) {
    nostr.onDelivery(onResult);
    Serial.println("Type P to publish one public test note.");
  }
}

void loop() {
  nostr.loop();
  if (Serial.read() == 'P' && !nostr.publishNote("Hello from Arduino")) {
    Serial.println("Check key, clock and pending publish.");
  }
  delay(1);
}
