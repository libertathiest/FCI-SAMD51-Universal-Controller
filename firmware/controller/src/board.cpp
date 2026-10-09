#include "board.h"
#include <Wire.h>
#include <FlashStorage_SAMD.h>

namespace board {

// ---------------------------------------------------------------- settings (flash)
constexpr uint32_t SETTINGS_MAGIC = 0xFC1C0001;
FlashStorage(settingsStore, Settings);
static Settings cfg;

Settings &settings() { return cfg; }

void saveSettings() { settingsStore.write(cfg); }

static void loadSettings() {
  settingsStore.read(cfg);
  if (cfg.magic != SETTINGS_MAGIC) {
    cfg = {};
    cfg.magic = SETTINGS_MAGIC;
    cfg.product = 0xFF;
    cfg.calValid = false;
  }
}

// ---------------------------------------------------------------- LED
static uint32_t flashUntil = 0;
static bool baseR, baseG, baseB;

static void ledRaw(bool r, bool g, bool b) {      // common anode: LOW = on
  digitalWrite(PIN_LED_RED,  r ? LOW : HIGH);
  digitalWrite(PIN_LED_GRN,  g ? LOW : HIGH);
  digitalWrite(PIN_LED_BLUE, b ? LOW : HIGH);
}

void led(bool r, bool g, bool b) {
  baseR = r; baseG = g; baseB = b;
  if (!flashUntil) ledRaw(r, g, b);
}

void flash(bool r, bool g, bool b, uint16_t ms) {
  ledRaw(r, g, b);
  flashUntil = millis() + ms;
  if (!flashUntil) flashUntil = 1;
}

// ---------------------------------------------------------------- buzzer
static uint16_t secondHz = 0, secondMs = 0;
static uint32_t secondAt = 0;

void beep(uint16_t hz, uint16_t ms) { tone(PIN_BUZZER, hz, ms); }

void beep2(uint16_t hz1, uint16_t hz2, uint16_t ms, uint16_t gapMs) {
  tone(PIN_BUZZER, hz1, ms);
  secondHz = hz2; secondMs = ms; secondAt = millis() + ms + gapMs;
}

void bootChirp() {                                 // same two chirps as the FS10 unit
  tone(PIN_BUZZER, 480, 160); delay(240);
  tone(PIN_BUZZER, 480, 160); delay(160);
  noTone(PIN_BUZZER);
}

// ---------------------------------------------------------------- sensing
static float vinF = 0, loopV = 0;
static uint32_t lastSense = 0;

static float volts(uint8_t pin) {
  uint32_t s = 0;
  for (int i = 0; i < 4; i++) s += analogRead(pin);
  return s * (3.3f / 4095.0f / 4.0f);
}

static void senseUpdate() {
  float v = volts(PIN_VIN_SENSE) * 11.0f;          // 200k : 20k divider
  float lv = volts(PIN_LOOP_SENSE);
  vinF  = vinF  ? vinF  + 0.3f * (v  - vinF)  : v;
  loopV = loopV ? loopV + 0.3f * (lv - loopV) : lv;
}

float vin()        { return vinF; }
bool  supply24()   { return vinF > 18.0f; }
bool  usbPresent() { return analogRead(PIN_USB_PRESENT) > 1500; }  // VUSB x 0.6 = 3.0 V when present
float loopVolts()  { return loopV; }

// 3-point calibration: piecewise linear through (V4, 4 mA), (V12, 12 mA), (V20, 20 mA).
// Without a calibration: the nominal 150 ohm sense resistor.
float loopmA() {
  if (!cfg.calValid) return loopV / 150.0f * 1000.0f;
  const float *c = cfg.calVolts;
  const float ma[3] = { 4.0f, 12.0f, 20.0f };
  int seg = loopV < c[1] ? 0 : 1;                  // extrapolate outside 4-20 on the end segments
  float dv = c[seg + 1] - c[seg];
  if (fabsf(dv) < 1e-4f) return loopV / 150.0f * 1000.0f;
  return ma[seg] + (loopV - c[seg]) * (ma[seg + 1] - ma[seg]) / dv;
}

// ---------------------------------------------------------------- encoder + buttons
// Quadrature decoded in the pin-change interrupt with a Gray-code transition
// table: contact bounce on one channel steps forward and back and cancels out,
// so no time-based debounce is needed on A/B (the board's RC filters are 0.1 ms).
static volatile int32_t encQuarter = 0;
static volatile uint8_t encState = 0;
static const int8_t QUAD[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };

static void encIsr() {
  encState = ((encState << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
  encQuarter += QUAD[encState];
}
int32_t encoderRaw() { noInterrupts(); int32_t v = encQuarter; interrupts(); return v; }

static Event queue[16];
static uint8_t qHead = 0, qTail = 0;
static void push(EventType t, int16_t d = 0) {
  // merge consecutive turns so a fast spin never overflows the queue
  if (t == EV_TURN && qHead != qTail) {
    Event &last = queue[(qHead + 15) & 15];
    if (last.type == EV_TURN && (last.delta > 0) == (d > 0)) { last.delta += d; return; }
  }
  uint8_t n = (qHead + 1) & 15;
  if (n != qTail) { queue[qHead] = { t, d }; qHead = n; }
}
Event nextEvent() {
  if (qHead == qTail) return { EV_NONE, 0 };
  Event e = queue[qTail]; qTail = (qTail + 1) & 15; return e;
}

// Detents: 4 quarter-steps each. Acceleration from the time between detents.
static int32_t encUsed = 0;
static uint32_t lastDetentMs = 0;

static void serviceEncoder() {
  int32_t raw = encoderRaw();
  while (raw - encUsed >= 4 || encUsed - raw >= 4) {
    int8_t dir = raw > encUsed ? 1 : -1;
    encUsed += 4 * dir;
    uint32_t t = millis(), dt = t - lastDetentMs;
    lastDetentMs = t;
    int16_t step = dt < 25 ? 8 : dt < 50 ? 4 : dt < 90 ? 2 : 1;
    push(EV_TURN, dir * step);
  }
}

struct Button { uint8_t pin; bool down; uint32_t since; bool consumed; };
static Button knob = { PIN_ENC_SW, false, 0, false };
static Button panel = { PIN_PANEL_SW, false, 0, false };
bool knobDown()  { return knob.down; }
bool panelDown() { return panel.down; }

static void debounce(Button &b) {
  bool pressed = digitalRead(b.pin) == LOW;
  if (pressed == b.down) return;
  uint32_t t = millis();
  if (t - b.since < 15) return;                 // 15 ms debounce (board RC does the edges)
  b.down = pressed; b.since = t;
  if (pressed) b.consumed = false;
  else if (!b.consumed) push(&b == &knob ? EV_PRESS : EV_PANEL);   // short press on release
}

static void serviceButtons() {
  debounce(knob);
  debounce(panel);
  uint32_t t = millis();
  if (knob.down && panel.down) {                // both held: product select
    uint32_t held = t - max(knob.since, panel.since);
    if (held > 1000 && !(knob.consumed && panel.consumed)) {
      knob.consumed = panel.consumed = true;
      push(EV_SELECT);
    }
    return;
  }
  if (knob.down && !knob.consumed && t - knob.since > 700) { knob.consumed = true; push(EV_LONG); }
}

// ---------------------------------------------------------------- RTC
static Time rtc = {};
static float rtcTemp = NAN;
static uint32_t lastRtc = 0;
static uint8_t bcd(uint8_t v) { return (v & 0x0F) + 10 * (v >> 4); }
static uint8_t tobcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

static void rtcRead() {
  Wire.beginTransmission(0x68); Wire.write(0x00);
  if (Wire.endTransmission() != 0 || Wire.requestFrom((uint8_t)0x68, (uint8_t)7) != 7) {
    rtc.valid = false; return;
  }
  rtc.s = bcd(Wire.read() & 0x7F); rtc.m = bcd(Wire.read()); rtc.h = bcd(Wire.read() & 0x3F);
  Wire.read();
  rtc.day = bcd(Wire.read()); rtc.mon = bcd(Wire.read() & 0x1F); rtc.year = 2000 + bcd(Wire.read());
  rtc.valid = rtc.mon >= 1 && rtc.mon <= 12;
  Wire.beginTransmission(0x68); Wire.write(0x11);
  if (Wire.endTransmission() == 0 && Wire.requestFrom((uint8_t)0x68, (uint8_t)2) == 2) {
    int8_t msb = Wire.read(); uint8_t lsb = Wire.read();
    rtcTemp = msb + (lsb >> 6) * 0.25f;
  }
}
Time now() { return rtc; }
float rtcTempC() { return rtcTemp; }

bool setTime(const Time &t) {
  Wire.beginTransmission(0x68);
  Wire.write(0x00);
  Wire.write(tobcd(t.s)); Wire.write(tobcd(t.m)); Wire.write(tobcd(t.h));   // 24-hour
  Wire.write(1);
  Wire.write(tobcd(t.day)); Wire.write(tobcd(t.mon)); Wire.write(tobcd(t.year % 100));
  if (Wire.endTransmission() != 0) return false;
  Wire.beginTransmission(0x68); Wire.write(0x0F); Wire.write(0x00);          // clear "oscillator stopped"
  Wire.endTransmission();
  rtcRead();
  return true;
}

// ---------------------------------------------------------------- begin / service
void begin() {
  loadSettings();
  pinMode(PIN_LED_RED, OUTPUT); pinMode(PIN_LED_GRN, OUTPUT); pinMode(PIN_LED_BLUE, OUTPUT);
  ledRaw(false, false, false);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_ENC_A, INPUT); pinMode(PIN_ENC_B, INPUT);          // board pull-ups R21/R19
  pinMode(PIN_ENC_SW, INPUT); pinMode(PIN_PANEL_SW, INPUT);      // board pull-ups R18/R2
  pinMode(PIN_RELAY_NO, INPUT_PULLUP); pinMode(PIN_RELAY_NC, INPUT_PULLUP);
  pinMode(PIN_RS485_DE, OUTPUT); digitalWrite(PIN_RS485_DE, LOW);        // RS-485 driver off
  pinMode(PIN_RS485_RE_N, OUTPUT); digitalWrite(PIN_RS485_RE_N, LOW);
  analogReadResolution(12);
  analogWriteResolution(12);
  encState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encIsr, CHANGE);
  Wire.begin();
  Wire.setClock(400000);
  for (int i = 0; i < 8; i++) senseUpdate();
  rtcRead();
}

void service() {
  uint32_t t = millis();
  if (flashUntil && (int32_t)(t - flashUntil) >= 0) { flashUntil = 0; ledRaw(baseR, baseG, baseB); }
  if (secondHz && (int32_t)(t - secondAt) >= 0) { tone(PIN_BUZZER, secondHz, secondMs); secondHz = 0; }
  serviceEncoder();
  serviceButtons();
  if (t - lastSense >= 50) { lastSense = t; senseUpdate(); }
  if (t - lastRtc >= 1000) { lastRtc = t; rtcRead(); }
}

}  // namespace board
