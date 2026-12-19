#include <Arduino.h>
#include "panel.h"
static bool ok;
void setup() {
    Serial.begin(115200);
    ok = startPanel();
    for (auto color : {RED, GREEN, BLUE}) {
        lcd.fillScreen(color);
        delay(400);
    }
    lcd.fillScreen(BLACK);
    lcd.setTextColor(WHITE, BLACK);
    lcd.setTextSize(4);
    lcd.setCursor(18, 18);
    lcd.print("Nostr display test");
    lcd.setTextSize(3);
    lcd.setCursor(18, 80);
    lcd.printf("PSRAM %u MiB", ESP.getPsramSize() >> 20);
    lcd.setCursor(18, 122);
    lcd.print("Tap to change colour");
    lcd.fillRect(0, 218, 536, 22, CYAN);
}
void loop() {
    static unsigned taps = 0;
    static uint32_t last = 0;
    if (tapped()) {
        ++taps;
        lcd.fillRect(0, 218, 536, 22, taps % 2 ? YELLOW : CYAN);
        Serial.printf("TEST,tap,%u\n", taps);
    }
    if (millis() - last >= 500) {
        last = millis();
        lcd.setCursor(18, 172);
        lcd.setTextColor(YELLOW, BLACK);
        lcd.printf("%u s    Taps %u  ", last / 1000, taps);
        Serial.printf("TEST,panel,%d,%d,%d,chip=%d,taps=%u\n", ok, lcd.width(), lcd.height(), chip,
                      taps);
    }
    delay(2);
}
