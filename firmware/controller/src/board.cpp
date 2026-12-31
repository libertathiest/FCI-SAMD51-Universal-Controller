// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
#include "gen_volume.h"
#include "board.h"
#include <Wire.h>
#include "settings_store.h"
#include "robust.h"

// Board-specific settings (a build flag may override them).
#ifndef ENC_PIN_MODE
#define ENC_PIN_MODE INPUT                 // FCI board has external pull-ups
#endif
#ifndef ENC_QUARTERS_PER_DETENT
#define ENC_QUARTERS_PER_DETENT 4          // quadrature steps per click
#endif

#ifndef ENC_DEBOUNCE_US
#define ENC_DEBOUNCE_US 0                  // 0 = decode in the interrupt (the FCI board's RC filters do the debounce)
#endif

extern "C" char *sbrk(int incr);

namespace board {

uint32_t freeRam() { char here; return (uint32_t)(&here - sbrk(0)); }

// ---------------------------------------------------------------- settings (last 16 KB of flash, see settings_store.h)
// To add a setting: append a field to board::Settings (board.h) and give it a safe default below.  A record saved by an
// older firmware has no such field: it keeps this default.  Never reorder or resize existing fields.
constexpr uint32_t SETTINGS_MAGIC = 0xFC1C0001;
static Settings cfg;

Settings &settings() { return cfg; }

void saveSettings() { settings_store::save(&cfg, sizeof cfg); }

void unitSerialText(char *b, unsigned n) {
  if (cfg.unitSerial) snprintf(b, n, "%s%04u", UNIT_SERIAL_PREFIX, cfg.unitSerial);
  else snprintf(b, n, "not set");
}

static void loadSettings() {
  cfg = {};                                    // defaults for every field, including ones an older record lacks
  cfg.magic = SETTINGS_MAGIC;
  cfg.product = 0xFF;
  cfg.calValid = false;
  cfg.genWave = 0; cfg.genTitle = 0; cfg.genLevel = 16; cfg.genFreq = 128.0f;     // generator defaults (quiet start)
  Settings stored = cfg;
  if (settings_store::load(&stored, sizeof stored) && stored.magic == SETTINGS_MAGIC) cfg = stored;
}

// ---------------------------------------------------------------- LED
static Rgb baseCol = col::OFF, flashCol = col::OFF;
static uint32_t flashUntil = 0, pulseAt = 0, lastLedMs = 0;
static bool pulsing = false, rawOn = false;

// The status LED is one WS2812B on the red LED pad (PB10, data through the 1 k series resistor), powered from 3.3 V.
// One pixel, GRB order, bit-banged against the DWT cycle counter (cycle counts follow F_CPU: 1.25 us per bit, 0.4 / 0.8 us high for 0 / 1; 150 / 48 / 96 cycles at 120 MHz).
// Interrupts are off for the 30 us it takes, so send only when the colour changes (it is cached below).
static const uint8_t LED_LEVEL = 40;                        // out of 255: resting brightness, bright enough to see, easy on the eyes
static const uint8_t LED_PEAK = 200;                        // brightness at the top of a knob pulse
static const uint16_t PULSE_MS = 320;                       // a knob pulse decays over this time
static uint32_t lastSendUs = 0, lastColour = 0xFFFFFFFF;

static void ws2812(uint8_t r, uint8_t g, uint8_t b) {
  // Re-enable the cycle counter on every send: a J-Link session switches it off on disconnect, and the loop below would then spin forever with interrupts off.
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  while (micros() - lastSendUs < 80) {}                     // the last colour must have latched (50 us low)
  const uint32_t pin = 1UL << 10;                           // PB10
  const uint32_t PERIOD = F_CPU / 800000, T0H = F_CPU / 2500000, T1H = F_CPU / 1250000;
  const uint32_t v = ((uint32_t)g << 16) | ((uint32_t)r << 8) | b;
  noInterrupts();
  uint32_t t = DWT->CYCCNT;
  for (int i = 23; i >= 0; i--) {
    const uint32_t high = (v >> i) & 1 ? T1H : T0H;
    PORT->Group[1].OUTSET.reg = pin;
    while (DWT->CYCCNT - t < high) {}
    PORT->Group[1].OUTCLR.reg = pin;
    t += PERIOD;
    while ((int32_t)(DWT->CYCCNT - t) < 0) {}               // wait for the bit period to end
  }
  interrupts();
  lastSendUs = micros();
}


static void ledSend(Rgb c, uint8_t level) {
  const uint8_t r = (uint16_t)c.r * level / 255, g = (uint16_t)c.g * level / 255, b = (uint16_t)c.b * level / 255;
  const uint32_t key = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  if (key == lastColour) return;
  lastColour = key;
  ws2812(r, g, b);
}

// Pick what the LED shows right now: a flash wins, then a knob pulse, then the base colour.
static void ledUpdate(uint32_t t) {
  if (rawOn) return;                                      // the LED test has it
  if (flashUntil && (int32_t)(t - flashUntil) >= 0) flashUntil = 0;
  if (flashUntil) { ledSend(flashCol, LED_LEVEL); return; }
  uint32_t age = t - pulseAt;
  if (pulsing && age < PULSE_MS) {
    const Rgb c = (baseCol.r | baseCol.g | baseCol.b) ? baseCol : col::WHITE;   // an unlit LED pulses white
    ledSend(c, LED_LEVEL + (uint32_t)(LED_PEAK - LED_LEVEL) * (PULSE_MS - age) / PULSE_MS);
    return;
  }
  pulsing = false;
  ledSend(baseCol, LED_LEVEL);
}

void led(Rgb c) { baseCol = c; ledUpdate(millis()); }
void led(bool r, bool g, bool b) { led(Rgb{(uint8_t)(r ? 255 : 0), (uint8_t)(g ? 255 : 0), (uint8_t)(b ? 255 : 0)}); }

void flash(Rgb c, uint16_t ms) {
  flashCol = c;
  flashUntil = millis() + ms;
  if (!flashUntil) flashUntil = 1;
  ledUpdate(millis());
}
void flash(bool r, bool g, bool b, uint16_t ms) { flash(Rgb{(uint8_t)(r ? 255 : 0), (uint8_t)(g ? 255 : 0), (uint8_t)(b ? 255 : 0)}, ms); }

void rainbow(uint32_t ms) {                           // one slow trip round the colour wheel every 6 s, dim: no quick colour changes
  const uint32_t h = ms * 768 / 6000 % 768;           // position on a 768-step wheel
  const uint8_t k = h & 255, seg = h >> 8;
  Rgb c = seg == 0 ? Rgb{(uint8_t)(255 - k), k, 0} : seg == 1 ? Rgb{0, (uint8_t)(255 - k), k} : Rgb{k, 0, (uint8_t)(255 - k)};
  baseCol = c;                                        // the base colour, so service() re-sends the same colour (not off) between frames
  ledUpdate(ms);
}

void ledRaw(int8_t, Rgb c, uint8_t level) { rawOn = true; ledSend(c, level); }
void ledRawEnd() { rawOn = false; led(col::OFF); }

static void ledKnobPulse() { pulsing = true; pulseAt = millis(); }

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

float vinRaw()     { return vinF; }
float vin()        { return vinCalValid() ? vinF * cfg.vinScale + cfg.vinOffset : vinF * VIN_DEFAULT_SCALE; }
bool  supply24()   { return vin() > 18.0f; }
bool  usbPresent() {                               // VUSB x 0.6 = 3.0 V (about 3700 counts) when present
  static bool present = false;                     // hysteresis: a noisy reading cannot flicker the screen
  int v = analogRead(PIN_USB_PRESENT);
  if (!present && v > 1800) present = true;
  else if (present && v < 1200) present = false;
  return present;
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
  if (knobAccel.update(raw, now, t)) { push(EV_TURN, t.clicks * t.accel, t.clicks, t.rate); ledKnobPulse(); }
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
  Wire.beginTransmission(0x68); Wire.write(0x00);
  if (Wire.endTransmission() != 0 || Wire.requestFrom((uint8_t)0x68, (uint8_t)7) != 7) {
    rtc.valid = false; return;
  }
  rtc.s = bcd(Wire.read() & 0x7F); rtc.m = bcd(Wire.read()); rtc.h = bcd(Wire.read() & 0x3F);
  Wire.read();
  rtc.day = bcd(Wire.read()); rtc.mon = bcd(Wire.read() & 0x1F); rtc.year = 2000 + bcd(Wire.read());
  rtc.valid = rtc.mon >= 1 && rtc.mon <= 12;
  // OSF (status 0x0F bit 7): the oscillator stopped at some point, so the count is stale.
  // Cleared only by setTime(); until then the clock reads "clock not set" instead of a wrong time.
  Wire.beginTransmission(0x68); Wire.write(0x0F);
  if (Wire.endTransmission() == 0 && Wire.requestFrom((uint8_t)0x68, (uint8_t)1) == 1 && (Wire.read() & 0x80))
    rtc.valid = false;
  Wire.beginTransmission(0x68); Wire.write(0x11);
  if (Wire.endTransmission() == 0 && Wire.requestFrom((uint8_t)0x68, (uint8_t)2) == 2) {
    int8_t msb = Wire.read(); uint8_t lsb = Wire.read();
    rtcTemp = msb + (lsb >> 6) * 0.25f;
  }
}
// EOSC (control 0x0E bit 7) set means the oscillator STOPS on the backup cell: the clock then only
// counts while the board is powered and falls behind by every hour it was off. Clear it at start-up.
static void rtcRunOnBattery() {
  Wire.beginTransmission(0x68); Wire.write(0x0E);
  if (Wire.endTransmission() != 0 || Wire.requestFrom((uint8_t)0x68, (uint8_t)1) != 1) return;
  uint8_t c = Wire.read();
  if (!(c & 0x80)) return;
  Wire.beginTransmission(0x68); Wire.write(0x0E); Wire.write(c & 0x7F); Wire.endTransmission();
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
  // The Arduino core selects the DAC reference "external, VREFA = PA03", right for Adafruit's boards (AREF is tied to 3.3 V there)
  // but PA03 is our 24 V sense divider (about 2.2 V, and close to 0 V on USB power alone): no or a supply-dependent audio signal.
  // Use the 3.3 V analog supply.  CTRLB may only be written while the DAC is disabled, and the core enables it on the first analogWrite().
  DAC->CTRLB.reg = DAC_CTRLB_REFSEL_VDDANA;
  loadSettings();
  pinMode(PIN_LED_RED, OUTPUT); digitalWrite(PIN_LED_RED, LOW);   // WS2812B data line idles low
  pinMode(PIN_LED_GRN, INPUT); pinMode(PIN_LED_BLUE, INPUT);      // the old RGB LED pads are not driven any more
  led(col::OFF);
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
  // J2 quiet from here on: DAC at 0 V, and the volume chip (it powers up at half) at the generator's starting level.
  analogWrite(PIN_AUDIO_DAC, 0);
  Wire.beginTransmission(0x2E); Wire.write(0x00); Wire.write(genvolume::START_LEVEL); Wire.endTransmission();
  for (int i = 0; i < 8; i++) senseUpdate();
  rtcRunOnBattery();
  rtcRead();
  robust::begin();                     // watchdog from here on (off while a J-Link is attached)
}

void service() {
  robust::kick();
  uint32_t t = millis();
  if (t - lastLedMs >= 10) { lastLedMs = t; ledUpdate(t); }   // flash timeout and knob pulse decay (a send only happens when the colour changes)
  if (secondHz && (int32_t)(t - secondAt) >= 0) { tone(PIN_BUZZER, secondHz, secondMs); secondHz = 0; }
  serviceEncoder();
  serviceButtons();
  if (t - lastSense >= 50) { lastSense = t; senseUpdate(); }
  if (t - lastRtc >= 1000) { lastRtc = t; rtcRead(); }
}

}  // namespace board
