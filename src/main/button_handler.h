#ifndef BUTTON_HANDLER_H
#define BUTTON_HANDLER_H

#include <Arduino.h>

// Button Configuration
#define BUTTON_UP_PIN    18
#define BUTTON_DOWN_PIN  23
#define BUZZER_PIN       8

// Function declarations
void initializeButtons();
void checkButtons();

// Button timing and state
extern unsigned long lastButtonCheck;
extern const unsigned long BUTTON_CHECK_INTERVAL;
extern int counter;
extern bool buttonUpPressed;
extern bool buttonDownPressed;

#endif