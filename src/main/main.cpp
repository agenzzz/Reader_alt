#include <Arduino.h>
#include "led_control.h"
#include "button_handler.h"
#include "hardware_test.h"

// Hardware Test - LED Blink, Button Test, Buzzer Test
// Minimaler Code für Hardware-Überprüfung aufgeteilt in Module

void setup() {
  Serial.begin(115200);
  while (!Serial) { delay(10); }

  delay(1000);
  Serial.println();
  Serial.println("ESP32-C6 Hardware Test");
  Serial.println("======================");

  runStartupTest();
}

void loop() {
  checkButtons();
  updateLeds();
  printStatus();

  delay(10);  // Small delay to prevent overwhelming the system
}