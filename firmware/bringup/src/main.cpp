// FCI SAMD51 Universal Controller, rev A - bring-up test program
//
// Open the serial monitor (USB, any baud) and press a key from the menu.
// On power-up it runs the quick checks once: LED colours, beep, supply
// readings, I2C scan, RTC, crystal start-up, display test screen.
//
// Pin names come from the board definition (firmware/common/variants/fci_uc).

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

static Adafruit_ILI9341 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

static const uint8_t I2C_RTC = 0x68;      // DS3231MZ
static const uint8_t I2C_POT = 0x2E;      // TPL0401A-10 (audio level)

// ---------------------------------------------------------------- helpers
static void led(bool r, bool g, bool b) {          // RGB LED is active low
  digitalWrite(PIN_LED_RED,  r ? LED_ON : LED_OFF);
  digitalWrite(PIN_LED_GRN,  g ? LED_ON : LED_OFF);
  digitalWrite(PIN_LED_BLUE, b ? LED_ON : LED_OFF);
}

static void beep(uint16_t hz = 2700, uint16_t ms = 120) {
  tone(PIN_BUZZER, hz, ms);
  delay(ms + 20);
}

static float adcVolts(uint8_t pin) {               // 12-bit, 3.3 V reference (VDDANA)
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(pin);
  return (sum / 16.0f) * 3.3f / 4095.0f;
}

static uint8_t bcd2bin(uint8_t v) { return (v & 0x0F) + 10 * (v >> 4); }

static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

// ---------------------------------------------------------------- tests
static void testLeds() {
  Serial.println(F("LED: red, green, blue, white, off"));
  led(1, 0, 0); delay(300);
  led(0, 1, 0); delay(300);
  led(0, 0, 1); delay(300);
  led(1, 1, 1); delay(300);
  led(0, 0, 0);
}

static void testBuzzer() {
  Serial.println(F("Buzzer: 2.7 kHz, 1 kHz, 4 kHz"));
  beep(2700); beep(1000); beep(4000);
}

static void testSupplies() {
  float vin  = adcVolts(PIN_VIN_SENSE) * 11.0f;               // 200k / 20k divider
  float vusb = adcVolts(PIN_USB_PRESENT) * (300.0f / 180.0f);  // 120k / 180k divider
  float loop = adcVolts(PIN_LOOP_SENSE) / 150.0f * 1000.0f;    // mA through R1 150 R
  Serial.print(F("VIN (24 V input): ")); Serial.print(vin, 2);  Serial.println(F(" V"));
  Serial.print(F("VUSB (RJ12 J5):   ")); Serial.print(vusb, 2); Serial.println(F(" V"));
  Serial.print(F("4-20 mA loop:     ")); Serial.print(loop, 2); Serial.println(F(" mA"));
}

static void testI2C() {
  Serial.print(F("I2C scan:"));
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    if (i2cPresent(a)) { Serial.print(F(" 0x")); Serial.print(a, HEX); found++; }
  }
  Serial.println(found ? "" : " none");
  Serial.print(F("  DS3231 RTC (0x68):     ")); Serial.println(i2cPresent(I2C_RTC) ? F("OK") : F("MISSING"));
  Serial.print(F("  TPL0401A pot (0x2E):   ")); Serial.println(i2cPresent(I2C_POT) ? F("OK") : F("MISSING"));
}

static void testRtc() {
  Wire.beginTransmission(I2C_RTC);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) { Serial.println(F("RTC: no answer")); return; }
  Wire.requestFrom(I2C_RTC, (uint8_t)7);
  uint8_t s = bcd2bin(Wire.read() & 0x7F), m = bcd2bin(Wire.read()), h = bcd2bin(Wire.read() & 0x3F);
  Wire.read();
  uint8_t d = bcd2bin(Wire.read()), mo = bcd2bin(Wire.read() & 0x1F), y = bcd2bin(Wire.read());
  Wire.beginTransmission(I2C_RTC); Wire.write(0x11); Wire.endTransmission();
  Wire.requestFrom(I2C_RTC, (uint8_t)2);
  int8_t tMsb = Wire.read(); uint8_t tLsb = Wire.read();
  Wire.beginTransmission(I2C_RTC); Wire.write(0x0F); Wire.endTransmission();
  Wire.requestFrom(I2C_RTC, (uint8_t)1);
  bool osf = Wire.read() & 0x80;                    // oscillator-stopped flag
  char buf[96];
  snprintf(buf, sizeof buf, "RTC: 20%02u-%02u-%02u %02u:%02u:%02u  %.2f C%s",
           y, mo, d, h, m, s, tMsb + (tLsb >> 6) * 0.25f, osf ? "  (clock was stopped: set it)" : "");
  Serial.println(buf);
}

static void testCrystal() {
  // Start the board's 16 MHz crystal (XOSC0, PA14/PA15) and wait for it to be ready.
  OSCCTRL->XOSCCTRL[0].reg = OSCCTRL_XOSCCTRL_ENABLE | OSCCTRL_XOSCCTRL_XTALEN |
                             OSCCTRL_XOSCCTRL_IPTAT(3) | OSCCTRL_XOSCCTRL_IMULT(4) |
                             OSCCTRL_XOSCCTRL_STARTUP(6);
  uint32_t t0 = micros();
  bool ok = false;
  while (micros() - t0 < 100000) {
    if (OSCCTRL->STATUS.bit.XOSCRDY0) { ok = true; break; }
  }
  Serial.print(F("16 MHz crystal (XOSC0): "));
  if (ok) { Serial.print(F("running after ")); Serial.print(micros() - t0); Serial.println(F(" us")); }
  else      Serial.println(F("NOT STARTING - check X1, C16, C17"));
  OSCCTRL->XOSCCTRL[0].reg = 0;                     // off again: the core runs from the DFLL
}

static void testDisplay() {
  Serial.println(F("Display: colour bars and text"));
  tft.begin(24000000);
  tft.setRotation(1);                               // landscape, 320 x 240
  const uint16_t c[] = { ILI9341_RED, ILI9341_GREEN, ILI9341_BLUE, ILI9341_WHITE,
                         ILI9341_YELLOW, ILI9341_CYAN, ILI9341_MAGENTA, ILI9341_BLACK };
  for (int i = 0; i < 8; i++) tft.fillRect(i * 40, 0, 40, 120, c[i]);
  tft.fillRect(0, 120, 320, 120, ILI9341_BLACK);
  tft.drawRect(0, 0, 320, 240, ILI9341_WHITE);      // 1-pixel frame: all edges visible?
  tft.setTextColor(ILI9341_WHITE); tft.setTextSize(2);
  tft.setCursor(10, 135); tft.print(F("FCI Universal Controller"));
  tft.setCursor(10, 160); tft.print(F("bring-up  rev A"));
  tft.setTextSize(1);
  tft.setCursor(10, 190); tft.print(F("Turn the knob, press buttons; see serial monitor"));
  uint8_t id = tft.readcommand8(ILI9341_RDDID, 1);  // reads back over MISO
  Serial.print(F("  ILI9341 ID byte: 0x")); Serial.println(id, HEX);
}

static void testAudio() {
  Serial.println(F("Audio: 1 kHz tone from the DAC for 2 s, level steps up (TPL0401A)"));
  for (uint8_t lvl = 32; lvl <= 127; lvl += 31) {
    Wire.beginTransmission(I2C_POT); Wire.write(0x00); Wire.write(lvl);
    bool ack = Wire.endTransmission() == 0;
    Serial.print(F("  level ")); Serial.print(lvl); Serial.println(ack ? F("") : F("  (pot not answering)"));
    uint32_t t0 = millis();
    while (millis() - t0 < 500) {                   // crude 1 kHz square wave, 0.5-2.5 V
      analogWrite(PIN_AUDIO_DAC, 3100); delayMicroseconds(500);
      analogWrite(PIN_AUDIO_DAC, 620);  delayMicroseconds(500);
    }
  }
  analogWrite(PIN_AUDIO_DAC, 0);
}

static void testRs485() {
  // Half-duplex transceiver: with the driver AND receiver on, we hear our own bytes.
  Serial.print(F("RS-485 self-echo (no wiring needed): "));
  Serial2.begin(115200);
  digitalWrite(PIN_RS485_RE_N, LOW);
  digitalWrite(PIN_RS485_DE, HIGH);
  delay(2);
  while (Serial2.available()) Serial2.read();
  const char msg[] = "FCI485";
  Serial2.write(msg); Serial2.flush();
  delay(5);
  digitalWrite(PIN_RS485_DE, LOW);
  char got[8] = {0}; int n = 0;
  while (Serial2.available() && n < 7) got[n++] = Serial2.read();
  Serial.println(strcmp(got, msg) == 0 ? F("OK") : F("FAIL"));
  if (strcmp(got, msg) != 0) { Serial.print(F("  received: \"")); Serial.print(got); Serial.println('"'); }
}

static void testRs232() {
  Serial.println(F("RS-232: jumper RJ12 J5 pins 3-4 (or J9 7-8), then press a key"));
  while (!Serial.available()) {}
  Serial.read();
  Serial1.begin(9600);
  while (Serial1.available()) Serial1.read();
  const char msg[] = "FCI232";
  Serial1.write(msg); Serial1.flush();
  delay(20);
  char got[8] = {0}; int n = 0;
  while (Serial1.available() && n < 7) got[n++] = Serial1.read();
  Serial.print(F("  loopback: ")); Serial.println(strcmp(got, msg) == 0 ? F("OK") : F("FAIL"));
}

static void testInputs() {
  Serial.println(F("Inputs: turn the knob and press buttons for 15 s (any key stops)"));
  int8_t enc = 0; long count = 0;
  static const int8_t step[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };
  uint8_t ab = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  int lastSw = -1, lastPanel = -1, lastNo = -1, lastNc = -1;
  uint32_t t0 = millis();
  while (millis() - t0 < 15000 && !Serial.available()) {
    ab = ((ab << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
    enc += step[ab];
    if (enc >= 4 || enc <= -4) { count += enc / 4; enc = 0; Serial.print(F("  knob ")); Serial.println(count); }
    int sw = digitalRead(PIN_ENC_SW), pn = digitalRead(PIN_PANEL_SW);
    int no = digitalRead(PIN_RELAY_NO), nc = digitalRead(PIN_RELAY_NC);
    if (sw != lastSw)   { Serial.print(F("  knob button ")); Serial.println(sw ? F("up") : F("DOWN")); lastSw = sw; }
    if (pn != lastPanel){ Serial.print(F("  panel button ")); Serial.println(pn ? F("up") : F("DOWN")); lastPanel = pn; }
    if (no != lastNo)   { Serial.print(F("  relay NO (J9.6) ")); Serial.println(no ? F("open") : F("closed")); lastNo = no; }
    if (nc != lastNc)   { Serial.print(F("  relay NC (J10.4) ")); Serial.println(nc ? F("open") : F("closed")); lastNc = nc; }
  }
  while (Serial.available()) Serial.read();
}

static void menu() {
  Serial.println();
  Serial.println(F("FCI Universal Controller bring-up - press a key:"));
  Serial.println(F("  a  all quick tests      l  LEDs          b  buzzer"));
  Serial.println(F("  v  supplies + 4-20 mA   i  I2C scan      r  RTC"));
  Serial.println(F("  x  16 MHz crystal       d  display       o  audio out"));
  Serial.println(F("  5  RS-485 self-echo     2  RS-232 loop   k  knob/buttons/relays"));
}

static void quickTests() {
  testLeds(); testBuzzer(); testSupplies(); testI2C(); testRtc(); testCrystal(); testDisplay();
  testRs485();
}

// ---------------------------------------------------------------- Arduino
void setup() {
  pinMode(PIN_LED_RED, OUTPUT); pinMode(PIN_LED_GRN, OUTPUT); pinMode(PIN_LED_BLUE, OUTPUT);
  led(0, 0, 0);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_RS485_DE, OUTPUT); digitalWrite(PIN_RS485_DE, LOW);      // driver off
  pinMode(PIN_RS485_RE_N, OUTPUT); digitalWrite(PIN_RS485_RE_N, LOW);  // receiver on
  pinMode(PIN_ENC_A, INPUT); pinMode(PIN_ENC_B, INPUT);                // board pull-ups
  pinMode(PIN_ENC_SW, INPUT); pinMode(PIN_PANEL_SW, INPUT);
  pinMode(PIN_RELAY_NO, INPUT_PULLUP); pinMode(PIN_RELAY_NC, INPUT_PULLUP);
  analogReadResolution(12);
  analogWriteResolution(12);
  Wire.begin();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}        // wait briefly for the monitor
  Serial.println(F("\nFCI SAMD51 Universal Controller rev A - bring-up"));
  Serial.print(F("CPU ")); Serial.print(F_CPU / 1000000); Serial.println(F(" MHz"));
  quickTests();
  menu();
}

void loop() {
  if (!Serial.available()) return;
  switch (Serial.read()) {
    case 'a': quickTests(); break;
    case 'l': testLeds(); break;
    case 'b': testBuzzer(); break;
    case 'v': testSupplies(); break;
    case 'i': testI2C(); break;
    case 'r': testRtc(); break;
    case 'x': testCrystal(); break;
    case 'd': testDisplay(); break;
    case 'o': testAudio(); break;
    case '5': testRs485(); break;
    case '2': testRs232(); break;
    case 'k': testInputs(); break;
    case '\r': case '\n': return;
    default: break;
  }
  menu();
}
