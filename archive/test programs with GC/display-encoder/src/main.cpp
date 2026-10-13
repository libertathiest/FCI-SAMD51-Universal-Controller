// Grand Central M4 - ILI9341 display + rotary encoder test
//
// Same parts and same logic as the FCI board's bring-up program, so the display and
// knob code carries over.  Wiring is in the README.  Everything is also printed on the
// USB serial port (115200).

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>

// SPI (MOSI, MISO, SCK) is the Grand Central's 6-pin SPI header.
static const uint8_t PIN_TFT_CS  = 53;
static const uint8_t PIN_TFT_DC  = 10;
static const uint8_t PIN_TFT_RST = 9;
static const uint8_t PIN_TFT_LED = 2;     // backlight, driven high
static const uint8_t PIN_ENC_A   = 31;
static const uint8_t PIN_ENC_B   = 33;
static const uint8_t PIN_ENC_SW  = 35;    // active low

static Adafruit_ILI9341 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);

// Quadrature transitions per click: EC11 is usually 2 (some versions 4).
static const int8_t STEPS_PER_CLICK = 2;

static long count = 0;
static uint32_t edges = 0;                 // raw pin changes seen, for diagnosis
static bool lastSw = false;
static uint32_t pressCount = 0;

static void colourBars() {
  const uint16_t c[] = { ILI9341_RED, ILI9341_GREEN, ILI9341_BLUE, ILI9341_WHITE,
                         ILI9341_YELLOW, ILI9341_CYAN, ILI9341_MAGENTA, ILI9341_BLACK };
  tft.fillScreen(ILI9341_BLACK);
  for (int i = 0; i < 8; i++) tft.fillRect(i * 40, 0, 40, 100, c[i]);
  tft.drawRect(0, 0, 320, 240, ILI9341_WHITE);       // frame: all four edges visible?
  tft.setTextColor(ILI9341_WHITE); tft.setTextSize(2);
  tft.setCursor(10, 110); tft.print("Grand Central M4");
  // No tft.readcommand8() ID read-back: on the Grand Central it stopped all later drawing.
}

static void drawKnob() {
  tft.fillRect(10, 170, 300, 66, ILI9341_BLACK);
  tft.setTextSize(3); tft.setTextColor(ILI9341_YELLOW);
  tft.setCursor(10, 172); tft.print("Knob "); tft.print(count);
  tft.setTextSize(2);
  tft.setTextColor(lastSw ? ILI9341_GREEN : ILI9341_WHITE);
  tft.setCursor(10, 208); tft.print(lastSw ? "Button DOWN" : "Button up  ");
  tft.print("  presses "); tft.print(pressCount);
  tft.setTextColor(ILI9341_CYAN);
  tft.setTextSize(1); tft.setCursor(10, 228); tft.print("A"); tft.print(digitalRead(PIN_ENC_A));
  tft.print(" B"); tft.print(digitalRead(PIN_ENC_B));
  tft.print(" S"); tft.print(digitalRead(PIN_ENC_SW));
  tft.print(" edges "); tft.print(edges);
}

void setup() {
  pinMode(PIN_ENC_A, INPUT_PULLUP);                  // the FCI board has real pull-ups; here use the chip's
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  pinMode(PIN_TFT_LED, OUTPUT); digitalWrite(PIN_TFT_LED, HIGH);
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) {}
  Serial.println(F("\nGrand Central M4: ILI9341 + encoder test"));

  tft.begin();
  tft.setRotation(1);                                // landscape 320 x 240
  colourBars();
  drawKnob();
}

void loop() {
  // Quadrature decoder: 4 transitions per detent.
  static const int8_t step[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };
  static uint8_t ab = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  static int8_t acc = 0;
  static uint32_t swChange = 0;
  bool dirty = false;

  ab = ((ab << 2) | (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B)) & 0x0F;
  acc += step[ab];
  static uint8_t prevAb = ab & 3;
  if ((ab & 3) != prevAb) { prevAb = ab & 3; edges++; dirty = true; }
  if (acc >= STEPS_PER_CLICK || acc <= -STEPS_PER_CLICK) {
    count += acc / STEPS_PER_CLICK; acc = 0; dirty = true;
    Serial.print(F("knob ")); Serial.println(count);
  }

  bool sw = digitalRead(PIN_ENC_SW) == LOW;
  if (sw != lastSw && millis() - swChange > 20) {    // 20 ms debounce
    swChange = millis(); lastSw = sw; dirty = true;
    if (sw) pressCount++;
    Serial.println(sw ? F("button DOWN") : F("button up"));
  }

  if (dirty) drawKnob();
}
