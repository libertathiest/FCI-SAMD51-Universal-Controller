// Pin finder: every free digital pin gets a pull-up; any pin that changes is printed on USB serial.
// Wire the knob/switch's common to GND, then turn and press it; the pins that move are its A, B, switch.
// Skipped: D2, D9, D10, D53 (display), D50-52 (SPI).

#include <Arduino.h>

static bool skip(uint8_t p) {
  return p == 2 || p == 9 || p == 10 || p == 50 || p == 51 || p == 52 || p == 53;
}
static uint8_t last[54];
static uint16_t changes[54];

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}
  for (uint8_t p = 0; p < 54; p++) if (!skip(p)) { pinMode(p, INPUT_PULLUP); last[p] = digitalRead(p); }
  Serial.println(F("Pin finder ready: turn/press the knob"));
}

void loop() {
  for (uint8_t p = 0; p < 54; p++) {
    if (skip(p)) continue;
    uint8_t v = digitalRead(p);
    if (v != last[p]) {
      last[p] = v; changes[p]++;
      Serial.print(F("D")); Serial.print(p); Serial.print(v ? F(" high  (changes ") : F(" LOW   (changes "));
      Serial.print(changes[p]); Serial.println(F(")"));
    }
  }
}
