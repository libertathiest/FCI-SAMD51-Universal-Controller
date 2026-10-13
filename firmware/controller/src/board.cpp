#include "board.h"
#include <Wire.h>
#include <FlashStorage_SAMD.h>

// Board-specific settings; the Grand Central dev map (common/gc_pins.h) overrides them.
#ifndef ENC_PIN_MODE
#define ENC_PIN_MODE INPUT                 // FCI board has external pull-ups
#endif
#ifndef ENC_QUARTERS_PER_DETENT
#define ENC_QUARTERS_PER_DETENT 4          // quadrature steps per click
#endif

#ifndef ENC_DEBOUNCE_US
#define ENC_DEBOUNCE_US 0                  // 0 = decode in the interrupt (the FCI board's RC filters do the debounce)
#endif

#ifdef FCI_GC_DEV
volatile uint32_t dbgIsr = 0, dbgLoops = 0, dbgSteps = 0;   // bench diagnostics, read over SWD
#define DBG(x) (x)++
#else
#define DBG(x)
#endif

extern "C" char *sbrk(int incr);

namespace board {

uint32_t freeRam() { char here; return (uint32_t)(&here - sbrk(0)); }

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

bool vinCalValid() { return cfg.vinCalMagic == VIN_CAL_MAGIC; }

#ifdef FCI_FAKE_SUPPLY_V
float vin()        { return FCI_FAKE_SUPPLY_V; }          // bench: no 24 V divider connected
float vinRaw()     { return FCI_FAKE_SUPPLY_V; }
bool  supply24()   { return true; }
#else
float vinRaw()     { return vinF; }
float vin()        { return vinCalValid() ? vinF * cfg.vinScale + cfg.vinOffset : vinF * VIN_DEFAULT_SCALE; }
bool  supply24()   { return vin() > 18.0f; }
#endif
bool  usbPresent() {                               // VUSB x 0.6 = 3.0 V (about 3700 counts) when present
#ifdef FCI_USB_PRESENT_FIXED
  return FCI_USB_PRESENT_FIXED;                    // bench: the pin is not wired
#else
  static bool present = false;                     // hysteresis: a noisy reading cannot flicker the screen
  int v = analogRead(PIN_USB_PRESENT);
  if (!present && v > 1800) present = true;
  else if (present && v < 1200) present = false;
  return present;
#endif
}
float loopVolts()  { return loopV; }
float loopVoltsNow() { return volts(PIN_LOOP_SENSE); }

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

#if ENC_DEBOUNCE_US
static volatile uint32_t encEdgeUs = 0;    // time of the last edge (bare-module bench: contact bounce)
static uint8_t encAccepted = 0;
static int8_t encLastDir = 1;
static volatile uint8_t encFirst = 0;       // A/B right after the first edge of a movement:
static volatile bool encFirstValid = false; //   which channel moved first gives the direction
#endif

static void encIsr() {
  DBG(dbgIsr);
#if ENC_DEBOUNCE_US
  encEdgeUs = micros();                    // only note the edge; serviceEncoder() decodes once it is quiet
  if (!encFirstValid) { encFirst = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B); encFirstValid = true; }
#else
  encState = ((encState << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
  encQuarter += QUAD[encState];
#endif
}

#if ENC_DEBOUNCE_US
// Take a new A/B state only after it has been stable for ENC_DEBOUNCE_US; step the Gray-code table.
static void encDebounce() {
  noInterrupts(); uint32_t t = encEdgeUs; interrupts();
  if (micros() - t < ENC_DEBOUNCE_US) return;          // still bouncing
  uint8_t raw = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  if (raw != encAccepted) {
    int8_t d = QUAD[((encAccepted << 2) | raw) & 0x0F];
    if (d) {
      encLastDir = d > 0 ? 1 : -1;
    } else {                                           // both channels changed within the bounce window
      int8_t d1 = encFirstValid ? QUAD[((encAccepted << 2) | encFirst) & 0x0F] : 0;
      encLastDir = d1 > 0 ? 1 : d1 < 0 ? -1 : encLastDir;   // first mover tells the direction
      d = 2 * encLastDir;
    }
    noInterrupts(); encQuarter += d; interrupts();
    DBG(dbgSteps);
    encAccepted = raw;
  }
  encFirstValid = false;                               // quiet again: next movement starts fresh
}
#endif

int32_t encoderRaw() { noInterrupts(); int32_t v = encQuarter; interrupts(); return v; }

static Event queue[16];
static uint8_t qHead = 0, qTail = 0;
static void push(EventType t, int16_t d = 0, int16_t clicks = 0, int16_t rate = 0) {
  // merge consecutive turns so a fast spin never overflows the queue
  if ((t == EV_TURN || t == EV_FINE) && qHead != qTail) {
    Event &last = queue[(qHead + 15) & 15];
    if (last.type == t && (last.delta > 0) == (d > 0)) { last.delta += d; last.clicks += clicks; last.rate = rate; return; }
  }
  uint8_t n = (qHead + 1) & 15;
  if (n != qTail) { queue[qHead] = { t, d, clicks, rate }; qHead = n; }
}
#ifdef FCI_GC_DEV
void inject(EventType t, int16_t d) {                  // test key: a turn of 1 / 2 / 4 / 8 stands for slow / medium / fast / very fast
  if (t != EV_TURN) { push(t, d); return; }
  int16_t ad = d < 0 ? -d : d, c = d < 0 ? -1 : 1, rate = ad >= 8 ? 45 : ad >= 4 ? 25 : ad >= 2 ? 12 : 3;
  push(t, d, c, rate);
}
#endif
Event nextEvent() {
  if (qHead == qTail) return { EV_NONE, 0, 0, 0 };
  Event e = queue[qTail]; qTail = (qTail + 1) & 15; return e;
}

// Detents: 4 quarter-steps each. Acceleration from the time between detents.
#include "knob_accel.h"
static KnobAccel knobAccel(ENC_QUARTERS_PER_DETENT);      // detents and a smoothed turning speed (tested on a PC)
#ifndef ENC_QUARTERS_PER_CLICK
#define ENC_QUARTERS_PER_CLICK 2                           // EC11: 2 quadrature steps per physical click
#endif
static KnobAccel fineAccel(ENC_QUARTERS_PER_CLICK);        // one count per physical click, for number editors

static void serviceEncoder() {
#if ENC_DEBOUNCE_US
  encDebounce();
#endif
  KnobTurn t;
  int32_t raw = encoderRaw();
  uint32_t now = millis();
  if (knobAccel.update(raw, now, t)) push(EV_TURN, t.clicks * t.accel, t.clicks, t.rate);
  KnobTurn f;
  if (fineAccel.update(raw, now, f)) push(EV_FINE, f.clicks * f.accel, f.clicks, f.rate);   // numbers: every click counts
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
#ifdef FCI_NO_RTC
  rtc.valid = false; return;               // bench: no DS3231; the I2C driver hangs on the empty bus
#endif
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
#ifdef FCI_NO_RTC
  (void)t; return false;
#endif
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
  pinMode(PIN_ENC_A, ENC_PIN_MODE); pinMode(PIN_ENC_B, ENC_PIN_MODE);   // FCI: board pull-ups R21/R19
  pinMode(PIN_ENC_SW, ENC_PIN_MODE); pinMode(PIN_PANEL_SW, ENC_PIN_MODE);  // FCI: board pull-ups R18/R2
  pinMode(PIN_RELAY_NO, INPUT_PULLUP); pinMode(PIN_RELAY_NC, INPUT_PULLUP);
  pinMode(PIN_RS485_DE, OUTPUT); digitalWrite(PIN_RS485_DE, LOW);        // RS-485 driver off
  pinMode(PIN_RS485_RE_N, OUTPUT); digitalWrite(PIN_RS485_RE_N, LOW);
#ifdef PIN_TFT_BL
  pinMode(PIN_TFT_BL, OUTPUT); digitalWrite(PIN_TFT_BL, HIGH);   // bench display backlight
#endif
  analogReadResolution(12);
  analogWriteResolution(12);
  encState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
#if ENC_DEBOUNCE_US
  encAccepted = encState & 3;
#endif
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), encIsr, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), encIsr, CHANGE);
  knobAccel.reset(encoderRaw(), millis());
  Wire.begin();
  Wire.setClock(400000);
  for (int i = 0; i < 8; i++) senseUpdate();
  rtcRead();
}

void service() {
  DBG(dbgLoops);
  uint32_t t = millis();
  if (flashUntil && (int32_t)(t - flashUntil) >= 0) { flashUntil = 0; ledRaw(baseR, baseG, baseB); }
  if (secondHz && (int32_t)(t - secondAt) >= 0) { tone(PIN_BUZZER, secondHz, secondMs); secondHz = 0; }
  serviceEncoder();
  serviceButtons();
  if (t - lastSense >= 50) { lastSense = t; senseUpdate(); }
  if (t - lastRtc >= 1000) { lastRtc = t; rtcRead(); }
}

}  // namespace board
