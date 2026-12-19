# Example sketches

Start with **ReadNote** to check Wi-Fi and relay access without a key. Each example includes an Arduino sketch and a PlatformIO project. Use Serial Monitor at **115200 baud**.

## Run a sketch

### Arduino IDE

Install the [Nostr ZIP](https://lnbits.github.io/arduino-nostr/downloads/Nostr-2.0.0.zip) using **Sketch → Include Library → Add .ZIP Library**. Open **File → Examples → Nostr**, choose a sketch and save a private copy. Set `ssid` and `password`, select your [board and port](https://lnbits.github.io/arduino-nostr/dependencies.md#esp32-setup) and upload.

### PlatformIO

Open the extracted project folder and set `ssid` and `password` in `src/main.cpp`. Each ZIP includes the matching library under `lib/Nostr`. Choose the environment for your board in `platformio.ini` or use the commands below.

```sh
pio run -e esp32dev
pio device list
pio run -e esp32dev -t upload --upload-port PORT
pio device monitor --port PORT --baud 115200
```

Replace `PORT` with your board’s port. For the LilyGo S3, replace `esp32dev` with `lilygo-t-display-s3` in both build commands. The display project supports only the LilyGo.

If you have the repository source, create an Arduino project for your board with `platform = platformio/espressif32@6.12.0`. Copy `library.json` and `src/` into `lib/Nostr/` and place the chosen sketch in the project’s `src/` as `main.ino`. The [display example](https://lnbits.github.io/arduino-nostr/dependencies.md#lilygo-display) needs one extra library.

### Keys and relay responses

Keep Wi-Fi settings and private keys out of shared sketches and firmware. For signing, use a disposable private key in `testSecretHex`. Fields such as `peerHex` and `recipient` take the other party’s **public** key. Use 64 lowercase hexadecimal characters for each key.

Some sketches print a numbered `outcome` after publishing. **0** means accepted by the relay, **1** rejected, **2** unsent and **3** delivery unknown. A missing acknowledgement can mean the relay received the message but its reply was lost. Check [delivery results](https://lnbits.github.io/arduino-nostr/api.md#publishing) before retrying. For messages such as `reported code 7`, use the separate [error codes](https://lnbits.github.io/arduino-nostr/api.md#diagnostics).

## ReadNote

**Read only.** [ReadNote.ino](https://lnbits.github.io/arduino-nostr/downloads/ReadNote.ino) requests one stored note and keeps listening. Look for a URL, an author prefix and a short preview at 115200 baud. Set `notes.limit = 0` for live traffic only. Check the clock if the TLS handshake fails.

## SubscribeRequest

**Read only.** [SubscribeRequest.ino](https://lnbits.github.io/arduino-nostr/downloads/SubscribeRequest.ino) monitors two primaries with one standby. Every ten seconds it reports connections, duplicates, drops and peak receive bytes. Start with the [relay monitor](https://lnbits.github.io/arduino-nostr/projects.md#monitor-two-relays) to try an author filter and failover.

## LilyGoTDisplay

**Read only.** [LilyGoTDisplay.ino](https://lnbits.github.io/arduino-nostr/downloads/LilyGoTDisplay.ino) targets the 536 × 240 AMOLED Touch. Install GFX Library for Arduino 1.4.7 in Arduino IDE. Enable OPI PSRAM. Tap to switch between the relay and device views. See the [display setup](https://lnbits.github.io/arduino-nostr/projects.md#build-a-desk-display) if the panel stays dark.

## Simple

**Optional public post.** [Simple.ino](https://lnbits.github.io/arduino-nostr/downloads/Simple.ino) reads without a key. To post a public test note, choose a suitable relay, set `testSecretHex` and press **P** once. Look for `outcome 0` alongside the event ID prefix.

## DeviceTelemetry

**Two devices.** [DeviceTelemetry.ino](https://lnbits.github.io/arduino-nostr/downloads/DeviceTelemetry.ino) sends signed, encrypted device readings. Use the [pairing steps](https://lnbits.github.io/arduino-nostr/projects.md#send-telemetry-between-esp32s) to set `relay`, `testSecretHex` and `peerHex`. Press **T** to send. Read the other board's serial monitor to confirm decryption.

## EncryptedEvent

**Application data.** [EncryptedEvent.ino](https://lnbits.github.io/arduino-nostr/downloads/EncryptedEvent.ino) uses NIP-44 to encrypt a kind 3000 event. Set `testSecretHex` and `recipient` on both boards. Press **E** to send. A matching receiver prints a confirmation without printing the plaintext. Restrict the filter's author before using received data.

## PrivateMessages

**Private text.** [PrivateMessages.ino](https://lnbits.github.io/arduino-nostr/downloads/PrivateMessages.ino) sends one-to-one NIP-17 messages. Set `testSecretHex` and the recipient's hex public key in `recipient`. Both parties need signed kind 10050 inbox lists visible to the discovery relay. Monitor your listed inbox to receive. See [inbox discovery](https://lnbits.github.io/arduino-nostr/api.md#encryption-and-authentication).

Press **D** once. Serial Monitor shows the result for the recipient's copy, then your sender copy. If the client cannot find a recipient inbox, neither copy is sent. Check the recipient's inbox list. If only the sender copy fails, the recipient's relay may already have accepted the message.

Wait for the next **Press D** prompt. The sketch ignores extra requests while busy. If you see `delivery unknown`, it leaves the decision to send another message to you.

## RelayAuth

**Relay identity.** [RelayAuth.ino](https://lnbits.github.io/arduino-nostr/downloads/RelayAuth.ino) demonstrates a NIP-42 challenge. Choose your test relay and `testSecretHex`. Leave `approve` false. A challenge should produce error 9 without signing. After deciding to disclose this identity to that URL, set `approve` true and upload again. Relays that do not challenge clients may simply deliver notes.

## LegacyNip04

**Legacy compatibility.** [LegacyNip04.ino](https://lnbits.github.io/arduino-nostr/downloads/LegacyNip04.ino) talks to older kind 4 peers. The PlatformIO download enables this module. Arduino users need the [library-wide compiler setting](https://lnbits.github.io/arduino-nostr/migration.md#private-messaging). The default build prints a disabled message. When enabled, set `testSecretHex` and `recipient` and press **E**. Prefer NIP-44 or NIP-17 for new applications.

## DeviceTelemetry.ino

```cpp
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
```

### DeviceTelemetry PlatformIO configuration

[Download DeviceTelemetry for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/DeviceTelemetry-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## EncryptedEvent.ino

```cpp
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
  return Nostr::Nip44::encrypt(key, recipient, "sensor ready", payload) &&
         Nostr::signEvent(key, 3000, time(nullptr), payload.c_str(), tags, event) &&
         nostr.publish(event.c_str());
}
void onEncrypted(const Nostr::Event &e, const char *) {
  Nostr::Text plain;
  if (e.hasTag("p", key.publicKey()) &&
      Nostr::Nip44::decrypt(key, e.pubkey, e.content, plain)) Serial.println("Decrypted a verified event.");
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
  Nostr::Filter f(3000);
  f.tagValue = key.publicKey();
  if (!nostr.subscribe(f, onEncrypted)) Serial.println("Subscription failed.");
  Serial.println("Type E to publish one encrypted application event.");
}

void loop() {
  nostr.loop();
  if (Serial.read() == 'E' && !sendEncrypted()) Serial.println("Send failed.");
  delay(1);
}
```

### EncryptedEvent PlatformIO configuration

[Download EncryptedEvent for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/EncryptedEvent-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## LegacyNip04.ino

```cpp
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
```

### LegacyNip04 PlatformIO configuration

[Download LegacyNip04 for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/LegacyNip04-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200
build_flags = -DNOSTR_ENABLE_NIP04

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
    -DNOSTR_ENABLE_NIP04
```

## LilyGoTDisplay.ino

```cpp
// LilyGo T-Display-S3 AMOLED Touch (1.91 inch). Install GFX Library for Arduino 1.4.7.
#include <Nostr.h>
#include <Arduino_GFX_Library.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>
SET_LOOP_TASK_STACK_SIZE(16384);

const char *ssid = "";
const char *password = "";
Nostr::Client nostr;
Arduino_ESP32QSPI bus(6, 47, 18, 7, 48, 5);
Arduino_RM67162 display(&bus, 17, 3);
bool devicePage;
char lastAuthor[13] = "Waiting";
bool active;

void onNote(const Nostr::Event &event, const char *) {
  // Event strings are borrowed only for this callback.
  memcpy(lastAuthor, event.pubkey, 12);
  lastAuthor[12] = 0;
}

void render() {
  display.fillScreen(BLACK);
  display.setCursor(14, 10);
  display.setTextSize(3);
  display.setTextColor(CYAN, BLACK);
  display.println(devicePage ? "Device" : "Nostr");
  display.setTextColor(WHITE, BLACK);
  if (devicePage) {
    display.printf("\n  Free heap   %u KiB\n  PSRAM free  %u KiB\n  Uptime      %u s\n",
                   ESP.getFreeHeap()/1024, ESP.getFreePsram()/1024, millis()/1000);
    if (WiFi.status() == WL_CONNECTED) display.printf("  Wi-Fi RSSI  %d dBm", int(WiFi.RSSI()));
    else display.print("  Wi-Fi       Offline");
  } else {
    const auto &stats = nostr.stats();
    display.printf("\n  Connected   %u\n  Verified    %u\n  Last author %s\n",
                   stats.connected, stats.delivered, lastAuthor);
    display.printf("  RX pool     %u KiB", unsigned(stats.reservedRx/1024));
  }
  display.setCursor(14, 194);
  display.setTextColor(CYAN, BLACK);
  display.print("Tap to change page");
}

void setup() {
  Serial.begin(115200);
  pinMode(38, OUTPUT);
  digitalWrite(38, HIGH);
  delay(120);
  display.begin(40000000);
  display.fillScreen(BLACK);
  display.setTextSize(2);
  Wire.begin(3, 2);
  Wire.beginTransmission(0x15);
  Wire.write(0xfe);  // Keep CST816 touch awake during the example.
  Wire.write(1);
  Wire.endTransmission();
  if (!*ssid) {
    display.print("Set Wi-Fi in your local sketch.");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  display.print("Waiting for Wi-Fi and clock");
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(50);
  configTime(0, 0, "pool.ntp.org");
  while (time(nullptr) < 1700000000 && millis() - start < 40000) delay(50);
  Nostr::Config config(Nostr::Profile::Psram);
  if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1700000000 ||
      !nostr.begin("wss://relay.damus.io", config) ||
      !nostr.subscribe(Nostr::Filter(Nostr::Kinds::TextNote), onNote)) {
    display.print("\nCheck Wi-Fi, time and PSRAM.");
    return;
  }
  active = true;
  render();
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
  if (!active) { delay(100); return; }
  maintainWifi();
  nostr.loop();
  static uint32_t lastTouch, lastDraw;
  static bool held;
  bool redraw = false;
  if (millis() - lastTouch >= 30) {
    lastTouch = millis();
    Wire.beginTransmission(0x15);
    Wire.write(2);
    if (Wire.endTransmission(false) == 0 && Wire.requestFrom(uint8_t(0x15), uint8_t(1)) == 1) {
      bool touched = Wire.read() == 1;
      if (touched && !held) { devicePage = !devicePage; redraw = true; }
      held = touched;
    }
  }
  if (redraw || millis() - lastDraw > 3000) {
    render();
    lastDraw = millis();
  }
  delay(1);
}
```

### LilyGoTDisplay PlatformIO configuration

[Download LilyGoTDisplay for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/LilyGoTDisplay-PlatformIO.zip)

```ini
[platformio]
default_envs = lilygo-t-display-s3

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
lib_deps = moononournation/GFX Library for Arduino@1.4.7
```

## PrivateMessages.ino

```cpp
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
```

### PrivateMessages PlatformIO configuration

[Download PrivateMessages for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/PrivateMessages-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## ReadNote.ino

```cpp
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
  if (!nostr.begin(relay)) {
    Serial.println("Check relay URL and memory.");
    return;
  }
  nostr.onError(onError);
  Nostr::Filter notes(Nostr::Kinds::TextNote);
  notes.limit = 1;
  if (!nostr.subscribe(notes, onNote)) Serial.println("Subscription failed.");
}

void loop() {
  nostr.loop();
  delay(1);
}
```

### ReadNote PlatformIO configuration

[Download ReadNote for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/ReadNote-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## RelayAuth.ino

```cpp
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
  if (!key.load(testSecretHex) || !nostr.identity(key)) {
    Serial.println("Configure a disposable 64-character hex secret.");
    return;
  }
  nostr.onDelivery(onResult);
  // Change this only after deciding to reveal this public identity to this URL.
  const bool approve = false;
  if (approve && !nostr.allowAuth(relay, key.publicKey())) Serial.println("Approval failed.");
  Nostr::Filter notes(Nostr::Kinds::TextNote);
  notes.limit = 1;
  if (!nostr.subscribe(notes, onNote)) Serial.println("Subscription failed.");
}

void loop() {
  nostr.loop();
  delay(1);
}
```

### RelayAuth PlatformIO configuration

[Download RelayAuth for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/RelayAuth-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## Simple.ino

```cpp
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
```

### Simple PlatformIO configuration

[Download Simple for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/Simple-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```

## SubscribeRequest.ino

```cpp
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
```

### SubscribeRequest PlatformIO configuration

[Download SubscribeRequest for PlatformIO](https://lnbits.github.io/arduino-nostr/downloads/SubscribeRequest-PlatformIO.zip)

```ini
[platformio]
default_envs = esp32dev

[env]
platform = platformio/espressif32@6.12.0
framework = arduino
monitor_speed = 115200

[env:esp32dev]
board = esp32dev

[env:lilygo-t-display-s3]
board = lilygo-t-display-s3
board_upload.after_reset = watchdog_reset
build_flags = -DBOARD_HAS_PSRAM
```
