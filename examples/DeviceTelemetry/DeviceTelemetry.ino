// Use two ESP32s with different disposable keys and the same trusted WSS relay.
// Open the receiver first. Press T on either device to send one reading.
#include <WiFi.h>
#include <Nostr.h>
#include <time.h>
SET_LOOP_TASK_STACK_SIZE(16384);

const char *ssid = "";
const char *password = "";
const char *relay = "";          // wss://... with a trusted certificate
const char *testSecretHex = "";  // This board's disposable 64-digit hex secret
const char *peerHex = "";        // The OTHER board's 64-digit hex public key
const uint32_t reportIntervalMs = 0;  // Set to 60000 on the sensor for one report per minute.
const uint16_t telemetryKind = 24981; // Ephemeral kind agreed by this pair.
Nostr::Key device;
Nostr::Client nostr;
bool configured, ready;

void onReading(const Nostr::Event &event, const char *) {
  // The subscription restricts verified events to the configured peer and recipient.
  Nostr::Text text;
  if (!Nostr::Nip44::decrypt(device, event.pubkey, event.content, text)) {
    Serial.println("Could not authenticate this reading.");
    return;
  }
  Serial.printf("Peer %.8s  %.96s\n", event.pubkey, text.c_str());
}

void onResult(const char *, const char *id, Nostr::Delivery result, const char *, Nostr::Copy) {
  switch (result) {
    case Nostr::Delivery::Accepted: Serial.printf("Relay accepted %.8s\n", id); break;
    case Nostr::Delivery::Rejected: Serial.println("Relay rejected the reading."); break;
    case Nostr::Delivery::NotSent: Serial.println("Reading was not sent."); break;
    case Nostr::Delivery::DeliveryUnknown: Serial.println("Delivery is unknown."); break;
  }
}

void onError(Nostr::Error error, const char *) {
  Serial.printf("Nostr error %u\n", unsigned(error));
}

bool sendReading() {
  char reading[96];
  snprintf(reading, sizeof reading, "uptime=%lus rssi=%ddBm heap=%uB",
           millis() / 1000UL, int(WiFi.RSSI()), unsigned(ESP.getFreeHeap()));
  Nostr::Text payload, signedEvent;
  const char *recipient[] = {"p", peerHex, nullptr};
  Nostr::Tag tags[] = {recipient, nullptr};
  return Nostr::Nip44::encrypt(device, peerHex, reading, payload) &&
         Nostr::signEvent(device, telemetryKind, time(nullptr), payload.c_str(), tags, signedEvent) &&
         nostr.publish(signedEvent.c_str());
}

void setup() {
  Serial.begin(115200);
  if (!*ssid || !*relay || !*testSecretHex) {
    Serial.println("Set Wi-Fi, relay and a disposable secret in your local sketch.");
    return;
  }
  if (!device.load(testSecretHex)) {
    Serial.println("Check the disposable secret.");
    return;
  }
  Serial.printf("This board's public key: %s\n", device.publicKey());
  if (strlen(peerHex) != 64 || !strcmp(peerHex, device.publicKey())) {
    Serial.println("Set peerHex to the other board's public key and upload again.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.println("Waiting for Wi-Fi.");
  configured = true;
}

// A sensor can boot before its access point. Check again on each loop pass.
void startClient() {
  static bool clockStarted;
  if (!clockStarted) {
    configTime(0, 0, "pool.ntp.org");
    clockStarted = true;
    Serial.println("Waiting for network time.");
  }
  if (time(nullptr) < 1700000000) return;
  if (!nostr.begin(relay) || !nostr.identity(device)) {
    Serial.println("Check the WSS URL and available memory.");
    configured = false;
    return;
  }
  nostr.onError(onError);
  nostr.onDelivery(onResult);
  Nostr::Filter readings(telemetryKind);
  readings.author = peerHex;
  readings.tagValue = device.publicKey();
  readings.limit = 0;  // Live reports only. The next sample replaces a missed one.
  ready = nostr.subscribe(readings, onReading) != 0;
  if (!ready) {
    Serial.println("Check peerHex and the subscription.");
    configured = false;
  }
}

// The sketch owns Wi-Fi. Give the ESP32 time to reconnect on its own first.
bool maintainWifi() {
  static uint32_t last;
  const uint32_t now = millis();
  const bool joined = WiFi.status() == WL_CONNECTED;
  if (joined) last = now;
  else if (now - last >= 30000) {
    last = now;
    Serial.println("Retrying Wi-Fi.");
    WiFi.reconnect();
  }
  return joined;
}

void loop() {
  if (!configured) { delay(100); return; }
  const bool wifi = maintainWifi();
  if (!ready) {
    if (wifi) startClient();
    delay(10);
    return;
  }
  nostr.loop();
  static uint32_t last;
  static bool online;
  const bool connected = wifi && nostr.stats().connected > 0;
  if (connected != online) {
    online = connected;
    last = millis();
    Serial.println(online ? "Connected. Press T to send a reading." : "Waiting for relay.");
  }
  const bool manual = Serial.read() == 'T';
  if (manual || (online && reportIntervalMs && millis() - last >= reportIntervalMs)) {
    last = millis();
    if (!online || nostr.stats().pendingResults || !sendReading())
      Serial.println("Relay unavailable or busy. Reading skipped.");
  }
  delay(1);
}
