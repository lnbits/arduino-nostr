#pragma once
#include <Arduino_GFX_Library.h>
#include <Wire.h>
// T-Display-S3 AMOLED Touch, 1.91 inch RM67162, landscape.
static Arduino_ESP32QSPI bus(6, 47, 18, 7, 48, 5);
static Arduino_RM67162 lcd(&bus, 17, 3);
static int readTouch(uint8_t reg) {
    Wire.beginTransmission(0x15);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(uint8_t(0x15), uint8_t(1)) != 1)
        return -1;
    return Wire.read();
}
static int chip = -1;
static bool startPanel() {
    pinMode(38, OUTPUT);
    digitalWrite(38, HIGH);
    delay(120);
    Wire.begin(3, 2, 400000);
    for (int i = 0; i < 5 && chip < 0; i++) {
        chip = readTouch(0xa7);
        delay(25);
    }
    if (chip >= 0xb4 && chip <= 0xb7) {
        Wire.beginTransmission(0x15);
        Wire.write(0xfe);
        Wire.write(1);
        Wire.endTransmission();
    }
    bool ok = lcd.begin(40000000);
    bus.beginWrite();
    bus.writeC8D8(RM67162_BRIGHTNESS, 170);
    bus.endWrite();
    lcd.fillScreen(BLACK);
    lcd.setTextWrap(false);
    lcd.setTextSize(3);
    return ok;
}
static bool tapped() {
    static bool held;
    static uint32_t last = 0, release = 0;
    if (millis() - last < 20)
        return false;
    last = millis();
    int count = readTouch(2);
    if (count == 1) {
        release = last;
        if (!held) {
            held = true;
            return true;
        }
    } else if (last - release > 80)
        held = false;
    return false;
}
