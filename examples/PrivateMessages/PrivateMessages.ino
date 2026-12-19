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
const char *recipient = ""; // A hex public key with a signed kind 10050 inbox list.
bool sending = false;

void onResult(const char *url, const char *, Nostr::Delivery status,
              const char *, Nostr::Copy copy) {
  if (copy == Nostr::Copy::Public) return;

  const bool sender = copy == Nostr::Copy::Sender;
  const bool hasInbox = url && *url;
  Serial.printf("%s copy ", sender ? "Sender" : "Recipient");
  switch (status) {
    case Nostr::Delivery::Accepted: Serial.println("accepted by relay."); break;
    case Nostr::Delivery::Rejected: Serial.println("rejected by relay."); break;
    case Nostr::Delivery::NotSent:
      Serial.println(hasInbox ? "not sent." : "not sent. No inbox found.");
      break;
    case Nostr::Delivery::DeliveryUnknown:
      Serial.println("delivery unknown. No automatic retry.");
      break;
  }

  // A sender result ends the attempt, even if its acknowledgement was lost.
  // Without a recipient inbox there will be no sender copy.
  if (sender || !hasInbox) sending = false;
}

void onMessage(const char *author, const char *text, uint64_t timestamp) {
  // Do not log the private contents.
  Serial.printf("Received a verified message from %.8s\n", author);
}

void onError(Nostr::Error error, const char *url) {
  Serial.printf("%s reported code %u\n", url && *url ? url : "Inbox lookup", unsigned(error));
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
  const bool wasSending = sending;
  nostr.loop();
  const int command = Serial.read();
  if (wasSending) {
    if (!sending) Serial.println("Press D to send a new message.");
    else if (command == 'D') Serial.println("Still sending. Wait for the final result.");
  } else if (command == 'D') {
    sending = nostr.sendDirectMessage(recipient, "Test message");
    if (!sending) Serial.println("Check recipient, size and memory.");
  }
  delay(1);
}
