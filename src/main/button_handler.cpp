#include "button_handler.h"
#include "led_control.h"

// Button timing and state variables
unsigned long lastButtonCheck = 0;
const unsigned long BUTTON_CHECK_INTERVAL = 50;
int counter = 0;
bool buttonUpPressed = false;
bool buttonDownPressed = false;

void initializeButtons() {
  pinMode(BUTTON_UP_PIN, INPUT_PULLUP);
  pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
  // pinMode für BUZZER_PIN nicht nötig - tone() übernimmt das

  // Button test - beep once on startup
  tone(BUZZER_PIN, 1500, 200);  // 1500Hz startup beep, 200ms
  delay(250);  // Wait for beep to finish
}

void checkButtons() {
  if (millis() - lastButtonCheck >= BUTTON_CHECK_INTERVAL) {
    bool upPressed = !digitalRead(BUTTON_UP_PIN);
    bool downPressed = !digitalRead(BUTTON_DOWN_PIN);

    // UP Button - cycle LED modes
    if (upPressed && !buttonUpPressed) {
      ledMode = (ledMode + 1) % 3;
      counter++;

      // Simple buzzer beep (50ms)
      tone(BUZZER_PIN, 1000, 50);  // 1000Hz frequency, 50ms duration

      // Flash purple feedback
      leds[0] = CRGB::Purple;
      leds[1] = CRGB::Purple;
      FastLED.show();
      delay(100);

      Serial.print("UP pressed! LED Mode: ");
      Serial.print(ledMode);
      Serial.print(" Counter: ");
      Serial.println(counter);
    }

    // DOWN Button - reset counter and turn off LEDs
    if (downPressed && !buttonDownPressed) {
      ledMode = 0;
      counter = 0;

      // Triple beep pattern (non-blocking)
      tone(BUZZER_PIN, 800, 100);   // Lower tone, 100ms duration
      delay(120);                   // Short pause
      tone(BUZZER_PIN, 800, 100);
      delay(120);
      tone(BUZZER_PIN, 800, 100);

      Serial.println("DOWN pressed! Reset counter and LEDs off");
    }

    buttonUpPressed = upPressed;
    buttonDownPressed = downPressed;
    lastButtonCheck = millis();
  }
}