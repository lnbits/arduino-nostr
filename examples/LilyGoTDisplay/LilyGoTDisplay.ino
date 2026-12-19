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
