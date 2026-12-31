// SPDX-License-Identifier: MPL-2.0
// Written by Jesse Thomas (KO6ADN). Free to use, change and share under MPL-2.0.
// Serial LED test.  The same file is used for rev A (one WS2812B) and rev B (32 in a chain).
// The screen shows the colour the LED should have at that moment: compare the two.  The LED has no way to answer, so the
// eye is the test.  What each step proves:
//   Red, Green, Blue   the data line works and the colour order is right (a swap shows here)
//   White, Off         all three together (a weak supply turns white yellowish); a clean dark
//   Fade               every brightness step
//   Rainbow            mixed colours
//   Fast change        a new colour every 20 ms: a marginal data line shows as wrong flashes
//   One by one         rev B: a single light walks the chain.  The first LED that stays dark is the bad one (or its solder)
#include "led_test.h"
#include "ui.h"

namespace led_test {
namespace {

using board::Rgb;
enum Test : uint8_t { AUTO, RED, GREEN, BLUE, WHITE, OFF, FADE, RAINBOW, FAST, WALK, N_ALL };
constexpr uint8_t N_TESTS = board::LED_COUNT > 1 ? N_ALL : (uint8_t)WALK;
const char *const NAMES[] = { "Auto: all tests", "Red", "Green", "Blue", "White", "Off", "Fade", "Rainbow", "Fast change", "One by one" };
constexpr uint16_t AUTO_MS[] = { 0, 1500, 1500, 1500, 1500, 1000, 6000, 6000, 3000, 8000 };
constexpr uint8_t LEVEL = 40, FADE_TOP = 200;          // the working brightness; the top of the fade
constexpr uint16_t WALK_MS = 250;

uint8_t test, step;                                    // step: what is running (differs from test in Auto)
uint32_t startMs, frameMs, frames;
bool hold;
uint8_t walk;
uint32_t shown;

Rgb wheel(uint32_t h) {
  h %= 768;
  const uint8_t k = h & 255, seg = h >> 8;
  return seg == 0 ? Rgb{(uint8_t)(255 - k), k, 0} : seg == 1 ? Rgb{0, (uint8_t)(255 - k), k} : Rgb{k, 0, (uint8_t)(255 - k)};
}

void swatch(Rgb c) {                                   // the colour the LED should have now
  const uint32_t key = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
  if (key == shown) return;
  shown = key;
  ui::tft.fillRoundRect(62, 66, 196, 66, 8, ((c.r & 248) << 8) | ((c.g & 252) << 3) | (c.b >> 3));
}
void line(int16_t y, const char *s, uint16_t colour) { ui::put(ui::FNT_TEXTB, 10, y, 300, 22, s, colour, ui::AL_CENTER, ui::BG); }

void show(int8_t i, Rgb c, uint8_t level) { board::ledRaw(i, c, level); frames++; }

void begin(uint8_t s) {
  step = s; startMs = millis(); frameMs = startMs - 1000; walk = 0;
  line(36, NAMES[s], ui::OK);
  static const char *const SEE[] = { "", "LED should be red", "LED should be green", "LED should be blue", "LED should be white",
                                     "LED should be dark", "Smooth, no jumps", "Same colour as the box", "No wrong flashes", "" };
  line(140, SEE[s], ui::LIGHT_ORANGE);
}
void select(uint8_t t) {
  test = t; hold = false;
  begin(t == AUTO ? (uint8_t)RED : t);
  char b[32];
  if (t == AUTO) snprintf(b, sizeof b, "Auto, runs them all"); else snprintf(b, sizeof b, "Test %u of %u", t, N_TESTS - 1);
  line(172, b, ui::FG);
}

}  // namespace

void enter() {
  char b[12]; snprintf(b, sizeof b, board::LED_COUNT > 1 ? "%u LEDs" : "%u LED", board::LED_COUNT);
  ui::header("Serial LED", b, ui::OK);
  ui::tft.drawRoundRect(59, 63, 202, 72, 10, ui::FG);
  shown = 0xFFFFFFFF; frames = 0;
  select(AUTO);
#ifdef PIN_BUZZER
  ui::status("Turn: test  Push: buzzer  Panel: back");
#else
  ui::status("Turn: test  Push: hold  Panel: back");
#endif
}

void loop() {
  const uint32_t now = millis();
  if (hold) return;
  uint32_t t = now - startMs;
  if (test == AUTO && t >= AUTO_MS[step]) { begin(step + 1 < N_TESTS ? step + 1 : (uint8_t)RED); t = 0; }
  if (now - frameMs < 20) return;
  frameMs = now;
  static constexpr Rgb SOLID[] = { {0,0,0}, {255,0,0}, {0,255,0}, {0,0,255}, {255,255,255}, {0,0,0} };
  if (step <= OFF) { show(-1, SOLID[step], LEVEL); swatch(SOLID[step]); return; }
  if (step == FADE) {                                  // red, green, blue: up and down in 2 s each
    const Rgb c = SOLID[RED + t / 2000 % 3];
    const uint32_t p = t % 2000, up = p < 1000 ? p : 2000 - p;
    show(-1, c, up * FADE_TOP / 1000);
    swatch(Rgb{(uint8_t)(c.r * up / 1000), (uint8_t)(c.g * up / 1000), (uint8_t)(c.b * up / 1000)});
  } else if (step == RAINBOW) {
    const Rgb c = wheel(t * 768 / 6000); show(-1, c, LEVEL); swatch(c);
  } else if (step == FAST) {                           // small jumps along the wheel: anything else that flashes is an error
    const Rgb c = wheel(t / 20 * 24); show(-1, c, LEVEL); swatch(c);
  } else {
    const uint8_t w = t / WALK_MS % board::LED_COUNT;
    if (w == walk && t >= 20) return;
    if (walk != w) show(walk, SOLID[OFF], 0); else show(-1, SOLID[OFF], 0);
    walk = w; show(w, SOLID[WHITE], LEVEL); swatch(SOLID[WHITE]);
    char b[32]; snprintf(b, sizeof b, "LED %u of %u  (D%u)", w + 1, board::LED_COUNT, 12 + w); line(140, b, ui::LIGHT_ORANGE);
  }
}

void input(board::Event e) {
  if (e.type == board::EV_TURN) select((test + (e.clicks > 0 ? 1 : N_TESTS - 1)) % N_TESTS);
  if (e.type == board::EV_PRESS) {
#ifdef PIN_BUZZER                                      // rev A: the buzzer has no page of its own
    board::beep(1000, 120); delay(160); board::beep(2700, 120); delay(160); board::beep(4000, 120);
#else
    hold = !hold;
    if (!hold) startMs = millis() - (step == WALK ? walk * WALK_MS : 0);
#endif
  }
}

void leave() { board::ledRawEnd(); }

}  // namespace led_test
