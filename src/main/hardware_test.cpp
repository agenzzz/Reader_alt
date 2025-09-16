#include "hardware_test.h"
#include "led_control.h"
#include "button_handler.h"

void runStartupTest() {
  Serial.println("=== Hardware Test Started ===");
  Serial.println("UP Button: Cycle LED modes (Off -> Rainbow -> Solid)");
  Serial.println("DOWN Button: Reset counter and turn LEDs off");
  Serial.println("Buzzer: Feedback on button press");
  Serial.println("=====================================");

  // Test all components
  Serial.println("Testing LEDs...");
  initializeLeds();

  Serial.println("Testing Buttons and Buzzer...");
  initializeButtons();

  Serial.println("Hardware test complete. System ready.");
  Serial.println("Current LED Mode: 0 (Off)");
}

void printStatus() {
  static unsigned long lastStatusPrint = 0;
  if (millis() - lastStatusPrint >= 5000) {
    Serial.print("Status - LED Mode: ");
    Serial.print(ledMode);
    Serial.print(", Counter: ");
    Serial.print(counter);
    Serial.print(", Free Heap: ");
    Serial.print(ESP.getFreeHeap());
    Serial.println(" bytes");
    lastStatusPrint = millis();
  }
}