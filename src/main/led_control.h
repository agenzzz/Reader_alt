#ifndef LED_CONTROL_H
#define LED_CONTROL_H

#include <Arduino.h>
#include <FastLED.h>

// LED Configuration
#define LED_PIN 5
#define NUM_LEDS 2

// External LED array
extern CRGB leds[NUM_LEDS];

// Function declarations
void initializeLeds();
void updateRainbowLeds();
void updateSolidLeds();
void updateLeds();

// LED timing
extern unsigned long lastLedUpdate;
extern const unsigned long LED_UPDATE_INTERVAL;
extern int ledMode;

#endif