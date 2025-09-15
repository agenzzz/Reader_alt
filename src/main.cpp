#include <Arduino.h>
#include <HardwareSerial.h>
#include <FastLED.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include "Pervasive_Wide_Small.h"
#include <Adafruit_GFX.h>
#include <cstring>
#include "esp_timer.h"
#include "driver/gpio.h"
#include <DNSServer.h>
#include "esp_wifi.h"
#include "hV_HAL_Peripherals.h"

// ----------------------
// NFC + LED Setup
// ----------------------
#define NFC_RX_PIN 2
#define NFC_TX_PIN 22
#define NFC_BAUD   115200

#define NFC_RESET_PIN 20
#define NFC_RESET_ACTIVE_LOW 1
#define RESET_PERIOD_MS 900
#define RESET_LOW_MS    10

HardwareSerial nfcSerial(1);

// ----------------------
// LEDs
// leds[0] = UID-Status (grün/rot)
// leds[1] = nur bei HTTP-Ping blau
// ----------------------
#define LED_PIN 5
#define NUM_LEDS 2
CRGB leds[NUM_LEDS];

// ----------------------
// Buzzer & Buttons
// ----------------------
#define BUZZER_PIN        8
#define BUTTON_UP_PIN    18
#define BUTTON_DOWN_PIN  23
const unsigned long debounceDelay = 20; // feinere Entprellung
unsigned long lastDebounceTime = 0;

// ----------------------
// Timer für NFC Reset
// ----------------------
static esp_timer_handle_t resetTimer;
static bool phaseLow = false;

String apIPStr;
DNSServer dnsServer;

const byte DNS_PORT = 53;

// AP IP-Konfiguration
IPAddress apIP(192,168,4,1);
IPAddress apGW(192,168,4,1);
IPAddress apMASK(255,255,255,0);

static void IRAM_ATTR resetTimerCb(void*){
  if (NFC_RESET_ACTIVE_LOW) {
    gpio_set_level((gpio_num_t)NFC_RESET_PIN, phaseLow ? 1 : 0);
  } else {
    gpio_set_level((gpio_num_t)NFC_RESET_PIN, phaseLow ? 0 : 1);
  }
  int64_t next_us = (phaseLow ? (RESET_PERIOD_MS - RESET_LOW_MS)
                              : RESET_LOW_MS) * 1000LL;
  phaseLow = !phaseLow;
  esp_timer_stop(resetTimer);
  esp_timer_start_once(resetTimer, next_us);
}

// ----------------------
// Display Setup
// ----------------------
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

// ----------------------
// Animation (2x2-Rand mit Lücke)
// ----------------------
const int SQUARE_X = 30;
const int SQUARE_Y = 140;
const int SQUARE_SIZE = 30;
const int GAP_SIZE = 10;
const int PERIMETER_LENGTH = 4 * (SQUARE_SIZE - 1);
 int animation_step = GAP_SIZE;
unsigned long lastAnimationTime = 0;
const int animationInterval = 150; // ms

// ----------------------
// Counter & NFC Timing
// ----------------------
int counter = 0;
bool displayNeedsUpdate = true;

unsigned long lastUIDTime = 0;         // Zeit letzter angenommener UID
//Alexander Fahl 08.09.2025
// Manche CHipkarten brauchen längerzum auslsesn als andere, studierendenausweis klappt 300/600ms billig karten und Tagas eher 1200/1600ms

const unsigned long uidMinGap  = 300;  // min 300ms zwischen UIDs 
const unsigned long uidTimeout = 1000;  // nach 600ms → LED rot

// ----------------------
// Wi-Fi AP + HTTP
// ----------------------
WebServer server(80);
String apDigits = "0000";
String apSSID = "Magister_Test_0000";

// Ping-Event (LED[1] blau + „Pong!“ Overlay)
bool pingActive = false;
unsigned long pingLEDUntil = 0;
bool pongOverlayActive = false;
unsigned long pongOverlayUntil = 0;

// ----------------------
// Vorwärtsdeklarationen
// ----------------------
void drawInitialSquare();
void updateDisplayAnimation();
void getCoordsForStep(int step, int *x, int *y);
void drawBlock(int x, int y, int color);
void drawCounterRotatedInSquare();

// Rotierte Text-Helfer (270°)
void drawText270InBox(const String& txt, int x, int y, int w, int h, int textSize, int xOff = 0, int yOff = 0);

// AP-Ziffern oben (270°)
void drawHeaderAndIP();

// „Pong!“ Overlay (270°), true=zeigen / false=löschen
void showPongOverlay(bool show);

// ----------------------
// Wi-Fi/HTTP Handler
// ----------------------
const char* HTML_PAGE = R"HTML(
<!doctype html>
<html>
<head>
<meta charset="utf-8">
<title>Magister Test</title>
<style>
  body { font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif; background:#0b0b0d; color:#eaeaea; margin:0; display:flex; flex-direction:column; align-items:center; gap:24px; padding:32px;}
  .card { background:#15161a; border:1px solid #2a2c32; border-radius:16px; padding:24px; max-width:560px; width:100%; box-shadow:0 10px 30px rgba(0,0,0,0.35); }
  h1 { margin:0 0 8px 0; font-size:22px; font-weight:700; letter-spacing:.2px;}
  .ssid { opacity:.85; margin-bottom:16px; }
  #pingBtn {
    display:inline-block; font-size:22px; font-weight:700;
    padding:18px 28px; border-radius:14px; border:none; cursor:pointer;
    background:linear-gradient(180deg,#3ea6ff,#0066ff); color:white;
    box-shadow:0 8px 24px rgba(0,102,255,.35), inset 0 1px 0 rgba(255,255,255,.25);
    transition: transform .06s ease, filter .15s ease;
  }
  #pingBtn:active { transform: translateY(1px) scale(.99); filter:brightness(.95);}
  #status { margin-top:14px; min-height:24px; opacity:.9;}
</style>
</head>
<body>
  <div class="card">
    <h1>Magister Test</h1>
    <div class="ssid">SSID: <b id="ssid"></b></div>
    <button id="pingBtn">PING</button>
    <div id="status"></div>
  </div>
<script>
  document.getElementById('ssid').textContent = '%SSID%';
  const btn = document.getElementById('pingBtn');
  const st = document.getElementById('status');
  btn.addEventListener('click', async (e) => {
    e.preventDefault();
    try {
      const res = await fetch('/ping', {cache:'no-store'});
      const txt = await res.text();
      st.textContent = 'Server: ' + txt;
    } catch(err) {
      st.textContent = 'Fehler: ' + err;
    }
  });
</script>
</body>
</html>
)HTML";

void handleRoot() {
  String page = HTML_PAGE;
  page.replace("%SSID%", apSSID);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html", page);

}

void handlePing() {
  unsigned long now = millis();
  // LED[1] Blau + Pong! Overlay 2s
  pingActive = true;
  pingLEDUntil = now + 2000;
  pongOverlayActive = true;
  pongOverlayUntil = now + 2000;
  // Buzzer 1 Sekunde
  tone(BUZZER_PIN, 1000, 1000);

  // Anzeige sofort aktualisieren
  showPongOverlay(true);
  server.send(200, "text/plain", "Pong!");
}

// ======================================================================
// Setup
// ======================================================================
void setup() {
  Serial.begin(115200);
  delay(200);

    // --- NFC Reset: immer sauber initialisieren ---
  pinMode(NFC_RESET_PIN, OUTPUT);
  digitalWrite(NFC_RESET_PIN, LOW);   // Reset aktiv
  delay(200);                          // 20ms warten
  digitalWrite(NFC_RESET_PIN, HIGH);  // Reset loslassen
  delay(50);                          // dem NFC-Modul Zeit zum Hochfahren geben

  // LEDs
  FastLED.addLeds<WS2812, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(80);
  leds[0] = CRGB::Red;   // Start: rot (kein Tag)
  leds[1] = CRGB::Black; // zweite LED: aus
  FastLED.show();

  // Buttons & Buzzer
  pinMode(BUTTON_UP_PIN,   INPUT_PULLUP);
  pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  // NFC Reset
  pinMode(NFC_RESET_PIN, OUTPUT);
  digitalWrite(NFC_RESET_PIN, HIGH);
  const esp_timer_create_args_t args = {
    .callback = &resetTimerCb,
    .arg = nullptr,
    .dispatch_method = ESP_TIMER_TASK,
    .name = "nfc_reset_timer"
  };
  esp_timer_create(&args, &resetTimer);
  esp_timer_start_once(resetTimer, RESET_LOW_MS * 1000LL);

  // NFC UART
  nfcSerial.begin(NFC_BAUD, SERIAL_8N1, NFC_RX_PIN, NFC_TX_PIN);

  // Wi-Fi AP
randomSeed(esp_random());
char buf[5]; snprintf(buf, sizeof(buf), "%04u", (uint16_t)random(0,10000));
apDigits = String(buf);
apSSID = "Magister_Test_" + apDigits;

// Land/Regulatory domain auf DE setzen (Kanäle 1–13)
wifi_country_t cc = { "DE", 1, 13, WIFI_COUNTRY_POLICY_AUTO };
esp_wifi_set_country(&cc);

// AP nicht schlafen lassen (stabilere Verbindungen)
WiFi.setSleep(false);

// Statische IP/DHCP Range festlegen
WiFi.mode(WIFI_AP);
WiFi.softAPConfig(apIP, apGW, apMASK);

// WPA2 (empfohlen; viele Clients meiden offene Netze)
//             SSID            Passwort   Kanal=1  hidden=0  maxconn=8
WiFi.softAP(apSSID.c_str(), nullptr, 1, 0, 8);


apIPStr = WiFi.softAPIP().toString();
Serial.print("AP SSID: "); Serial.println(apSSID);
Serial.print("AP IP:   "); Serial.println(WiFi.softAPIP());

// Captive-Portal DNS: alle Domains -> unsere AP-IP
dnsServer.start(DNS_PORT, "*", WiFi.softAPIP());

// HTTP-Server
server.on("/", handleRoot);
server.on("/ping", handlePing);

// Alles andere auf Root umleiten (hilft bei Bookmarks/Fremdpfaden)
server.onNotFound([](){
  server.sendHeader("Location", "/", true);
  server.send(302, "text/plain", "");
});
server.begin();


  // Display

  hV_HAL_begin();
  hV_HAL_SPI3_define(EPD_SCK, EPD_MOSI);
  myDriver.begin();

  //Alexanderfahl bin mir nicht 100% sicher ob die frequenz richtig überschrieben wird, muss mit oszi am pin überprüft werden
  hV_HAL_SPI_end();
  hV_HAL_SPI_begin(8000000); //16MHz ist standard ich habs mal auf 8Mhz gesetzt

  // Startframe
  canvas.fillScreen(0);
  drawHeaderAndIP();            // 270° rotiert oben
  drawInitialSquare();
  drawCounterRotatedInSquare();  // Zahl rotiert im Quadrat
  myDriver.updateNormal(canvas.getBuffer(), buffer_size);
  memcpy(previous_buffer, canvas.getBuffer(), buffer_size);
}

// ======================================================================
// Loop
// ======================================================================
void loop() {
  unsigned long now = millis();

  dnsServer.processNextRequest();
  server.handleClient();

// --- NFC lesen (Zeilenweise mit Debug) ---
static String nfcLine = "";
while (nfcSerial.available() > 0) {
  char c = nfcSerial.read();

  if (c == '\r') continue;  // CR ignorieren
  if (c == '\n') {
    // Zeile fertig -> auswerten
    if (nfcLine.length() > 0) {
      Serial.print("[LINE] ");
      Serial.println(nfcLine);
    }

    if (nfcLine.startsWith("+ISO14443A=")) {
      String uid = nfcLine.substring(strlen("+ISO14443A="));
      Serial.print("[UID] ");
      Serial.println(uid);

      // LED Handling nur bei neuer UID (Gap beachten)
      if (now - lastUIDTime >= uidMinGap) {
        leds[0] = CRGB::Green;
        FastLED.show();
        lastUIDTime = now;
        Serial.println("[NFC] LED -> Grün");
      }
    }

    nfcLine = "";  // Buffer leeren
  } else {
    // Nur druckbare Zeichen sammeln (keine Quadrate)
    if (c >= 0x20 && c <= 0x7E) {
      nfcLine += c;
    }
  }
}


  // Timeout auf Rot
  if (now - lastUIDTime > uidTimeout) {
    if (leds[0] != CRGB::Red) {
      leds[0] = CRGB::Red;
      Serial.println("[NFC] Timeout -> LED rot");
      FastLED.show();
    }
  }

  // --- Buttons ---
  if ((now - lastDebounceTime) > debounceDelay) {
    bool pressed = false;
    if (digitalRead(BUTTON_UP_PIN) == LOW)        { counter++; pressed = true; }
    else if (digitalRead(BUTTON_DOWN_PIN) == LOW) { counter--; pressed = true; }
    if (pressed) {
      lastDebounceTime = now;
      displayNeedsUpdate = true;
      tone(BUZZER_PIN, 880, 80);

      // Linke LED (leds[1]) kurz lila leuchten lassen
      leds[1] = CRGB::Purple;
      FastLED.show();
      delay(200);  // 200ms lila

      Serial.printf("[BUTTON] Neuer Counter: %d\n", counter);
    }
  }

  // --- Ping-LED ---
  if (pingActive && now < pingLEDUntil) {
    leds[1] = CRGB::Blue;
  } else {
    leds[1] = CRGB::Black;
    pingActive = false;
  }
  FastLED.show();

  // --- Pong Overlay ---
  if (pongOverlayActive && now >= pongOverlayUntil) {
    showPongOverlay(false);
    pongOverlayActive = false;
    Serial.println("[PING] Overlay ausgeblendet");
  }

  // --- Display Update ---
  if (displayNeedsUpdate) {
    drawCounterRotatedInSquare();
    myDriver.updateFast(canvas.getBuffer(), previous_buffer, buffer_size);
    memcpy(previous_buffer, canvas.getBuffer(), buffer_size);
    displayNeedsUpdate = false;
    Serial.println("[DISPLAY] Counter aktualisiert");
  }

  // --- Rand-Animation ---
  if (now - lastAnimationTime > animationInterval) {
    lastAnimationTime = now;
    updateDisplayAnimation();
    Serial.printf("[ANIMATION] Step %d\n", animation_step);
  }
}


// ======================================================================
// Anzeige / Animation
// ======================================================================
void drawBlock(int x, int y, int color) {
  for (int dx = 0; dx < 2; dx++) {
    for (int dy = 0; dy < 2; dy++) {
      canvas.drawPixel(x + dx, y + dy, color);
    }
  }
}

void drawInitialSquare() {
  int x, y;
  for (int i = GAP_SIZE; i < PERIMETER_LENGTH; i++) {
    getCoordsForStep(i, &x, &y);
    drawBlock(x, y, 1);
  }
}

void updateDisplayAnimation() {
  int headX, headY, tailX, tailY;

  int tail_step = (animation_step - GAP_SIZE + PERIMETER_LENGTH) % PERIMETER_LENGTH;
  getCoordsForStep(tail_step, &tailX, &tailY);
  drawBlock(tailX, tailY, 1); // einschalten

  getCoordsForStep(animation_step, &headX, &headY);
  drawBlock(headX, headY, 0); // ausschalten

  myDriver.updateFast(canvas.getBuffer(), previous_buffer, buffer_size);
  memcpy(previous_buffer, canvas.getBuffer(), buffer_size);

  animation_step = (animation_step + 1) % PERIMETER_LENGTH;
}

void getCoordsForStep(int step, int *x, int *y) {
  int side_length = SQUARE_SIZE - 1;

  if (step < side_length) { // Top edge
    *x = SQUARE_X + step * 2;
    *y = SQUARE_Y;
  } else if (step < 2 * side_length) { // Right edge
    *x = SQUARE_X + side_length * 2;
    *y = SQUARE_Y + (step - side_length) * 2;
  } else if (step < 3 * side_length) { // Bottom edge
    *x = SQUARE_X + side_length * 2 - (step - 2 * side_length) * 2;
    *y = SQUARE_Y + side_length * 2;
  } else { // Left edge
    *x = SQUARE_X;
    *y = SQUARE_Y + side_length * 2 - (step - 3 * side_length) * 2;
  }
}

// ======================================================================
// Zahl 270° rotiert im Quadrat rendern (Innenbereich vorher sauber löschen)
// + Wunsch-Offsets +10 / +15
// ======================================================================
void drawCounterRotatedInSquare() {
  const int innerX = SQUARE_X + 2;
  const int innerY = SQUARE_Y + 2;
  const int innerW = SQUARE_SIZE - 4;
  const int innerH = SQUARE_SIZE - 4;
  canvas.fillRect(innerX, innerY, innerW, innerH, 0);

  String s = String(counter);
  // Wir nutzen die generische 270°-Textfunktion; Offsets für Feintuning:
  drawText270InBox(s, innerX, innerY, innerW, innerH, 2, /*xOff*/10, /*yOff*/15);
}

// ======================================================================
// 270° rotierter Text in eine Box rendern, zentriert (+ optionale Offsets)
// ======================================================================
void drawText270InBox(const String& txt, int x, int y, int w, int h, int textSize, int xOff, int yOff) {
  // Schritt 1: Textgröße im unrotierten Raum bestimmen
  int16_t x1, y1; uint16_t tw, th;
  canvas.setTextSize(textSize);
  canvas.getTextBounds(txt, 0, 0, &x1, &y1, &tw, &th);
  if (tw == 0 || th == 0) return;

  // Schritt 2: Offscreen 1-bit Canvas für Text
  GFXcanvas1 tcan(tw, th);
  tcan.fillScreen(0);
  tcan.setTextSize(textSize);
  tcan.setTextColor(1);
  tcan.setCursor(-x1, -y1);
  tcan.print(txt);

  // Schritt 3: 270° (90° CCW) rotieren: (x,y) -> (y, w-1-x)
  const uint8_t* src = tcan.getBuffer();
  const int srcPitch = (tw + 7) / 8;

  const int rotW = th;
  const int rotH = tw;
  const int rotPitch = (rotW + 7) / 8;
  const size_t rotSize = (size_t)rotPitch * rotH;

  uint8_t* rotBuf = (uint8_t*)malloc(rotSize);
  if (!rotBuf) return;
  memset(rotBuf, 0x00, rotSize);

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

  // Schritt 4: Zentrieren in der Ziel-Box + Offsets
  int dstX = x + (w - rotW) / 2 + xOff;
  int dstY = y + (h - rotH) / 2 + yOff;

  // Schritt 5: Zeichnen
  canvas.drawBitmap(dstX, dstY, rotBuf, rotW, rotH, 1, 0);
  free(rotBuf);
}

// ======================================================================
// Header oben: permanente 4 Ziffern anzeigen (270° rotiert)
// ======================================================================


void drawHeaderAndIP() {
  // Oben genug Platz freiräumen (höher als vorher)
  canvas.fillRect(0, 0, EPD_WIDTH, 64, 0);

  // AP oben links (270°), deutlich weiter nach links, nur leicht nach oben
  drawText270InBox(String("AP: ") + apDigits,
                   /*x=*/0, /*y=*/2,  /*w=*/104, /*h=*/24, /*textSize=*/1,
                   /*xOff=*/20, /*yOff=*/10);

  // IP darunter (270°), gleich weit nach links
  drawText270InBox(String("IP: ") + apIPStr,
                   /*x=*/0, /*y=*/26, /*w=*/104, /*h=*/28, /*textSize=*/1,
                   /*xOff=*/30, /*yOff=*/10);
}




// ======================================================================
// „Pong!“ Overlay 270° rotiert ein-/ausblenden
// Bereich wird beim Ausblenden komplett gelöscht
// ======================================================================
void showPongOverlay(bool show) {
  // Freien Bereich definieren (zwischen Header und Quadrat)
  // Header ~22px hoch, Quadrat beginnt bei y=140 → genug Platz in der Mitte
  const int areaX = 6;
  const int areaY = 50;                 // <-- vorher war ~40, jetzt sicher unter IP
  const int areaW = EPD_WIDTH - 12;
  const int areaH = 70;                 // endet bei 120; Quadrat startet bei ~140

  if (show) {
    canvas.fillRect(areaX, areaY, areaW, areaH, 0);
    drawText270InBox("Pong!", areaX, areaY, areaW, areaH, 2, 0, 0);
  } else {
    // kompletter Pong-Bereich sauber löschen
    canvas.fillRect(areaX, areaY, areaW, areaH, 0);
  }


  // Header bleibt permanent → sicherheitshalber neu schreiben
  drawHeaderAndIP();

  // Jetzt Display aktualisieren
  myDriver.updateFast(canvas.getBuffer(), previous_buffer, buffer_size);
  memcpy(previous_buffer, canvas.getBuffer(), buffer_size);
}
