#include <Arduino.h>
#include <FastLED.h>
#include <SPI.h>
#include "Pervasive_Wide_Small.h"
#include <Adafruit_GFX.h>
#include "hV_HAL_Peripherals.h"

// ----------------------
// Display Test - Isoliert ohne NFC/WiFi
// ----------------------

// LEDs für visuelles Feedback
#define LED_PIN 5
#define NUM_LEDS 2
CRGB leds[NUM_LEDS];

// Buttons für Counter
#define BUTTON_UP_PIN    18
#define BUTTON_DOWN_PIN  23
#define BUZZER_PIN       8

const unsigned long debounceDelay = 50;
unsigned long lastDebounceTime = 0;

// Display Setup
#define MY_SCREEN_TYPE eScreen_EPD_213_KS_0E
const int EPD_WIDTH  = 104;
const int EPD_HEIGHT = 212;

#ifndef NOT_CONNECTED
#define NOT_CONNECTED (uint8_t)0xff
#endif

pins_t myESP32Pins = {
  .panelBusy  = 11, .panelDC   = 10, .panelReset = 7, .flashCS = NOT_CONNECTED,
  .panelCS    = 6,  .panelCSS  = NOT_CONNECTED, .flashCSS = NOT_CONNECTED,
  .touchInt   = NOT_CONNECTED, .touchReset = NOT_CONNECTED, .panelPower = NOT_CONNECTED,
  .cardCS     = NOT_CONNECTED, .cardDetect = NOT_CONNECTED
};

#define EPD_SCK   21
#define EPD_MOSI  19

Pervasive_Wide_Small myDriver(MY_SCREEN_TYPE, myESP32Pins);
GFXcanvas1 canvas(EPD_WIDTH, EPD_HEIGHT);
const int buffer_size = (EPD_WIDTH * EPD_HEIGHT / 8);
uint8_t previous_buffer[buffer_size];

// Menü-System Variablen
const char* menuItems[] = {
  "WiFi Settings",
  "NFC Reader",
  "Display Test",
  "QR Code",
  "System Info",
  "Device Status",
  "About"
};
const int menuItemCount = 7;
int selectedItem = 0;
int scrollOffset = 0;
const int maxVisibleItems = 3;
bool menuNeedsUpdate = true;

// QR-Code System
bool qrCodeMode = false;
unsigned long qrModeStartTime = 0;
const unsigned long qrDisplayTime = 10000; // 10 Sekunden anzeigen

// Zentrale Koordinaten-Transformation API für gedrehtes Display
// Arbeitet mit User-Koordinaten: x: 1-212 (links->rechts), y: 1-104 (unten->oben)
void transformCoordinates(int userX, int userY, int* displayX, int* displayY);
void drawPixelTransformed(int userX, int userY, int color);
void drawTextTransformed(const String& text, int userX, int userY, int textSize = 1);
void drawTextCentered(const String& text, int textSize = 1);
void updateDisplayTransformed();
void clearDisplay();

// Menü-System Funktionen
void drawMenu();
void navigateUp();
void navigateDown();
void handleMenuButtons();

// QR-Code Funktionen
void generateQRCode();
void drawQRCode();
void exitQRMode();

// ======================================================================
// Setup
// ======================================================================
void setup() {
  Serial.begin(115200);
  delay(200);

  Serial.println("ESP32-C6 Display Test");
  Serial.println("=====================");

  // LEDs für Status-Feedback
  FastLED.addLeds<WS2812, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(80);
  leds[0] = CRGB::Blue;    // Display Status
  leds[1] = CRGB::Green;   // Animation Status
  FastLED.show();

  // Buttons & Buzzer
  pinMode(BUTTON_UP_PIN,   INPUT_PULLUP);
  pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  // Startup-Signal
  tone(BUZZER_PIN, 1000, 150);
  delay(200);
  tone(BUZZER_PIN, 1500, 150);

  Serial.println("Hardware initialisiert");

  // Display initialisieren
  Serial.println("Display wird initialisiert...");

  hV_HAL_begin();
  hV_HAL_SPI3_define(EPD_SCK, EPD_MOSI);
  myDriver.begin();

  // SPI Frequenz anpassen
  hV_HAL_SPI_end();
  hV_HAL_SPI_begin(8000000); // 8MHz

  Serial.println("Display bereit!");

  // Initialisierung des Menü-Systems
  Serial.println("Menü-System wird initialisiert...");
  clearDisplay();
  drawMenu();

  // Display mit updateNormal refreshen (erste Anzeige)
  myDriver.updateNormal(canvas.getBuffer(), buffer_size);
  memcpy(previous_buffer, canvas.getBuffer(), buffer_size);

  leds[0] = CRGB::Green; // Display bereit
  FastLED.show();

  Serial.println("Display-Test läuft!");
  Serial.println("UP/DOWN Buttons: Counter ändern");
  Serial.println("Automatische Animation läuft...");
}

// ======================================================================
// Loop
// ======================================================================
void loop() {
  // QR-Code Modus verwalten
  if (qrCodeMode) {
    // QR-Code Timeout prüfen
    if (millis() - qrModeStartTime > qrDisplayTime) {
      exitQRMode();
    }

    // Beide Buttons zum Beenden
    if (digitalRead(BUTTON_UP_PIN) == LOW && digitalRead(BUTTON_DOWN_PIN) == LOW) {
      exitQRMode();
      delay(500); // Entprellung
    }
  } else {
    // Normale Menü-Navigation
    handleMenuButtons();

    // Display Update bei Menü-Änderung
    if (menuNeedsUpdate) {
      clearDisplay();
      drawMenu();
      updateDisplayTransformed();
      menuNeedsUpdate = false;
      Serial.printf("[MENU] Aktualisiert - Item %d/%d\n", selectedItem + 1, menuItemCount);
    }
  }

  delay(10);
}

// ======================================================================
// Zentrale Transformierte Display-API
// ======================================================================

void transformCoordinates(int userX, int userY, int* displayX, int* displayY) {
  // Zentrale Transformation: User-Koordinaten -> Display-Koordinaten
  // User: x: 1-212 (links->rechts), y: 1-104 (unten->oben)
  // Display: x: 0-103, y: 0-211
  // 180° Rotation wegen gedrehtem Display

  *displayX = 104 - userY;  // Y-User wird zu X-Display (gespiegelt)
  *displayY = 212 - userX;  // X-User wird zu Y-Display (gespiegelt)
}

void clearDisplay() {
  canvas.fillScreen(0);
  canvas.setTextWrap(false);  // Text-Wrapping global deaktivieren
}

void drawTextCentered(const String& text, int textSize) {
  // Zentrierte Position in User-Koordinaten
  int centerX = 212 / 2;  // 106
  int centerY = 104 / 2;  // 52

  drawTextTransformed(text, centerX, centerY, textSize);
}

void drawTextTransformed(const String& text, int userX, int userY, int textSize) {
  // Validierung
  if (userX < 1 || userX > 212 || userY < 1 || userY > 104) {
    Serial.printf("[ERROR] Text-Position außerhalb: (%d, %d)\n", userX, userY);
    return;
  }

  // Text richtig rotiert rendern mit Offscreen Canvas
  canvas.setTextSize(textSize);
  int16_t x1, y1;
  uint16_t tw, th;
  canvas.getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);

  if (tw == 0 || th == 0) return;

  // Offscreen Canvas für Text erstellen
  GFXcanvas1 textCanvas(tw, th);
  textCanvas.fillScreen(0);
  textCanvas.setTextSize(textSize);
  textCanvas.setTextColor(1);
  textCanvas.setTextWrap(false);  // Text-Wrapping deaktivieren!
  textCanvas.setCursor(-x1, -y1);
  textCanvas.print(text);

  // 270° Rotation des Textes (damit er richtig rum steht)
  const uint8_t* src = textCanvas.getBuffer();
  const int srcPitch = (tw + 7) / 8;

  const int rotW = th;
  const int rotH = tw;
  const int rotPitch = (rotW + 7) / 8;
  const size_t rotSize = (size_t)rotPitch * rotH;

  uint8_t* rotBuf = (uint8_t*)malloc(rotSize);
  if (!rotBuf) return;
  memset(rotBuf, 0x00, rotSize);

  // 270° Rotation: (x,y) -> (y, w-1-x)
  for (int yy = 0; yy < th; ++yy) {
    for (int xx = 0; xx < tw; ++xx) {
      bool on = (src[yy * srcPitch + (xx >> 3)] & (0x80 >> (xx & 7)));
      if (on) {
        int rx = yy;
        int ry = tw - 1 - xx;
        rotBuf[ry * rotPitch + (rx >> 3)] |= (0x80 >> (rx & 7));
      }
    }
  }

  // Position für zentrierten Text berechnen
  int displayX, displayY;
  transformCoordinates(userX, userY, &displayX, &displayY);

  // Text zentriert positionieren
  int finalX = displayX - (rotW / 2);
  int finalY = displayY - (rotH / 2);

  // Sicherstellen dass Text nicht außerhalb der Canvas gezeichnet wird
  if (finalX < 0) finalX = 0;
  if (finalY < 0) finalY = 0;
  if (finalX + rotW > EPD_WIDTH) finalX = EPD_WIDTH - rotW;
  if (finalY + rotH > EPD_HEIGHT) finalY = EPD_HEIGHT - rotH;

  // Rotierter Text auf Canvas zeichnen
  canvas.drawBitmap(finalX, finalY, rotBuf, rotW, rotH, 1, 0);
  free(rotBuf);

  Serial.printf("[TEXT] '%s' User(%d,%d) -> Display(%d,%d) Rotated:%dx%d Size:%d Bounds:(%d,%d)\n",
                text.c_str(), userX, userY, finalX, finalY, rotW, rotH, textSize, EPD_WIDTH, EPD_HEIGHT);
}

// ======================================================================
// Koordinaten-Transformation für gedrehtes Display
// ======================================================================

void drawPixelTransformed(int userX, int userY, int color) {
  // Validierung der Eingabe-Koordinaten
  if (userX < 1 || userX > 212 || userY < 1 || userY > 104) {
    Serial.printf("[ERROR] Koordinaten außerhalb des Bereichs: (%d, %d)\n", userX, userY);
    return;
  }

  // Zentrale Transformation nutzen
  int displayX, displayY;
  transformCoordinates(userX, userY, &displayX, &displayY);

  // Pixel auf Display setzen
  canvas.drawPixel(displayX, displayY, color);

  Serial.printf("[PIXEL] User(%d,%d) -> Display(%d,%d) Color:%d\n",
                userX, userY, displayX, displayY, color);
}

void updateDisplayTransformed() {
  // Wrapper für updateFast mit vorheriger Buffer-Verwaltung
  myDriver.updateFast(canvas.getBuffer(), previous_buffer, buffer_size);
  memcpy(previous_buffer, canvas.getBuffer(), buffer_size);
}

// ======================================================================
// Menü-System Implementierung
// ======================================================================

void drawMenu() {
  // Header anzeigen
  drawTextTransformed("MENU", 10, 95, 1);

  // Trennlinie (optional - einfache Linie mit Pixeln)
  for (int x = 10; x <= 200; x += 3) {
    drawPixelTransformed(x, 85, 1);
  }

  // Menü-Einträge anzeigen (maximal 3 sichtbar)
  int y = 75;
  for (int i = 0; i < maxVisibleItems && (scrollOffset + i) < menuItemCount; i++) {
    int itemIndex = scrollOffset + i;
    String displayText = "";

    // Auswahl-Pfeil für aktuellen Eintrag
    if (itemIndex == selectedItem) {
      displayText = "> " + String(menuItems[itemIndex]);
    } else {
      displayText = "  " + String(menuItems[itemIndex]);
    }

    drawTextTransformed(displayText, 10, y, 1);
    y -= 20; // Zeilenabstand
  }

  // Scroll-Indikatoren
  if (scrollOffset > 0) {
    drawTextTransformed("^", 190, 85, 1); // Nach oben scrollen möglich
  }
  if (scrollOffset + maxVisibleItems < menuItemCount) {
    drawTextTransformed("v", 190, 15, 1); // Nach unten scrollen möglich
  }

  Serial.printf("[MENU] Anzeige: Item %d/%d, Scroll: %d\n", selectedItem + 1, menuItemCount, scrollOffset);
}

void navigateUp() {
  if (selectedItem > 0) {
    selectedItem--;

    // Scroll-Offset anpassen wenn nötig
    if (selectedItem < scrollOffset) {
      scrollOffset = selectedItem;
    }

    menuNeedsUpdate = true;
    Serial.printf("[NAV] Hoch -> Item %d\n", selectedItem + 1);
  }
}

void navigateDown() {
  if (selectedItem < menuItemCount - 1) {
    selectedItem++;

    // Scroll-Offset anpassen wenn nötig
    if (selectedItem >= scrollOffset + maxVisibleItems) {
      scrollOffset = selectedItem - maxVisibleItems + 1;
    }

    menuNeedsUpdate = true;
    Serial.printf("[NAV] Runter -> Item %d\n", selectedItem + 1);
  }
}

void handleMenuButtons() {
  static unsigned long lastDebounceTime = 0;
  static const unsigned long debounceDelay = 200; // Länger für bessere Navigation

  unsigned long now = millis();

  if ((now - lastDebounceTime) > debounceDelay) {
    bool upPressed = digitalRead(BUTTON_UP_PIN) == LOW;
    bool downPressed = digitalRead(BUTTON_DOWN_PIN) == LOW;
    bool pressed = false;

    // Beide Buttons gleichzeitig = QR-Code aktivieren
    if (upPressed && downPressed) {
      generateQRCode();
      pressed = true;
      Serial.println("[QR] Beide Buttons gedrückt - QR-Code wird angezeigt");
    }
    // Einzelne Button-Presses
    else if (upPressed) {
      navigateUp();
      pressed = true;
    }
    else if (downPressed) {
      navigateDown();
      pressed = true;
    }

    if (pressed) {
      lastDebounceTime = now;

      // Audio + Visuelles Feedback
      tone(BUZZER_PIN, 880, 80);
      leds[1] = CRGB::Blue;  // Blaue LED für Navigation
      FastLED.show();
      delay(100);
      leds[1] = CRGB::Green;
      FastLED.show();
    }
  }
}

// ======================================================================
// QR-Code System Implementierung
// ======================================================================

void generateQRCode() {
  qrCodeMode = true;
  qrModeStartTime = millis();

  clearDisplay();
  drawQRCode();
  updateDisplayTransformed();

  Serial.println("[QR] QR-Code für google.de wird angezeigt");
}

void drawQRCode() {
  // QR-Code für "https://google.de" - vereinfacht als Pixelmuster
  // Ein echter QR-Code wäre komplexer, das ist eine Demo-Version

  drawTextTransformed("QR: google.de", 10, 95, 1);

  // QR-Code Rahmen
  int qrSize = 60;
  int qrX = 80;  // Zentriert
  int qrY = 70;

  // Äußerer Rahmen
  for (int i = 0; i < qrSize; i++) {
    drawPixelTransformed(qrX + i, qrY, 1);          // Oben
    drawPixelTransformed(qrX + i, qrY - qrSize + 1, 1); // Unten
    drawPixelTransformed(qrX, qrY - i, 1);          // Links
    drawPixelTransformed(qrX + qrSize - 1, qrY - i, 1); // Rechts
  }

  // Vereinfachtes QR-Code Muster (Demo)
  // Ecken-Marker (typisch für QR-Codes)

  // Oben links
  for (int x = 0; x < 7; x++) {
    for (int y = 0; y < 7; y++) {
      if (x == 0 || x == 6 || y == 0 || y == 6 || (x >= 2 && x <= 4 && y >= 2 && y <= 4)) {
        drawPixelTransformed(qrX + 3 + x, qrY - 3 - y, 1);
      }
    }
  }

  // Oben rechts
  for (int x = 0; x < 7; x++) {
    for (int y = 0; y < 7; y++) {
      if (x == 0 || x == 6 || y == 0 || y == 6 || (x >= 2 && x <= 4 && y >= 2 && y <= 4)) {
        drawPixelTransformed(qrX + qrSize - 10 + x, qrY - 3 - y, 1);
      }
    }
  }

  // Unten links
  for (int x = 0; x < 7; x++) {
    for (int y = 0; y < 7; y++) {
      if (x == 0 || x == 6 || y == 0 || y == 6 || (x >= 2 && x <= 4 && y >= 2 && y <= 4)) {
        drawPixelTransformed(qrX + 3 + x, qrY - qrSize + 10 - y, 1);
      }
    }
  }

  // Einige Demo-Datenpunkte
  for (int i = 0; i < 20; i++) {
    int x = qrX + 15 + (i % 8) * 3;
    int y = qrY - 15 - (i / 8) * 4;
    if ((i % 3) == 0) {  // Einfaches Muster
      drawPixelTransformed(x, y, 1);
    }
  }

  // Anweisungen
  drawTextTransformed("Scan with phone", 10, 15, 1);
  drawTextTransformed("Both buttons: exit", 10, 5, 1);
}

void exitQRMode() {
  qrCodeMode = false;
  menuNeedsUpdate = true;

  // LEDs zurücksetzen
  leds[0] = CRGB::Green;
  leds[1] = CRGB::Green;
  FastLED.show();

  Serial.println("[QR] QR-Code Modus beendet - zurück zum Menü");
}