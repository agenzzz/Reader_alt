#include "led_control.h"

// Global LED array
CRGB leds[NUM_LEDS];

// Timing variables
unsigned long lastLedUpdate = 0;
const unsigned long LED_UPDATE_INTERVAL = 100;

// LED mode (0=off, 1=rainbow, 2=solid colors)
int ledMode = 0;

void initializeLeds() {
  FastLED.addLeds<WS2812, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(50);

  // Initial LED test - flash both LEDs
  leds[0] = CRGB::Red;
  leds[1] = CRGB::Blue;
  FastLED.show();
  delay(500);

  leds[0] = CRGB::Green;
  leds[1] = CRGB::Yellow;
  FastLED.show();
  delay(500);

  leds[0] = CRGB::Black;
  leds[1] = CRGB::Black;
  FastLED.show();
}

void updateRainbowLeds() {
  static uint8_t hue = 0;
  leds[0] = CHSV(hue, 255, 255);
  leds[1] = CHSV(hue + 128, 255, 255);
  FastLED.show();
  hue += 2;
}

void updateSolidLeds() {
  static int colorIndex = 0;
  static unsigned long lastColorChange = 0;

  if (millis() - lastColorChange > 1000) {
    CRGB colors[] = {CRGB::Red, CRGB::Green, CRGB::Blue, CRGB::Yellow, CRGB::Magenta, CRGB::Cyan};
    int numColors = sizeof(colors) / sizeof(colors[0]);

    leds[0] = colors[colorIndex];
    leds[1] = colors[(colorIndex + 1) % numColors];
    FastLED.show();

    colorIndex = (colorIndex + 1) % numColors;
    lastColorChange = millis();
  }
}

void updateLeds() {
  if (millis() - lastLedUpdate >= LED_UPDATE_INTERVAL) {
    switch (ledMode) {
      case 0:
        leds[0] = CRGB::Black;
        leds[1] = CRGB::Black;
        FastLED.show();
        break;
      case 1:
        updateRainbowLeds();
        break;
      case 2:
        updateSolidLeds();
        break;
    }
    lastLedUpdate = millis();
  }
}