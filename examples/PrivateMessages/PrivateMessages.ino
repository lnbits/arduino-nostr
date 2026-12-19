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

const char *recipient = ""; // A hex public key with a signed kind 10050 inbox list.
void onMessage(const char *author, const char *text, uint64_t timestamp) {
  // Do not log the private contents.
  Serial.printf("Received a verified message from %.8s\n", author);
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
  if (!key.load(testSecretHex) || !nostr.identity(key)) {
    Serial.println("Configure a disposable 64-character hex secret.");
    return;
  }
  nostr.onDelivery(onResult);
  // Configure this relay as your own inbox in a Nostr client first.
  if (!nostr.listenDirect(onMessage)) Serial.println("Inbox subscription failed.");
  Serial.println("Type D to send a private test message.");
}

void loop() {
  nostr.loop();
  if (Serial.read() == 'D' && !nostr.sendDirectMessage(recipient, "Test message")) {
    Serial.println("Check recipient, size and memory.");
  }
  delay(1);
}
