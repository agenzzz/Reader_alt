// === INCLUDES VON CODE 1 & CODE 2 GEMISCHT UND ANGEPASST ===
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>         // UDP (wird oft von OTA oder mDNS benötigt)
#include <PubSubClient.h>    // MQTT
#include <ArduinoJson.h>     // JSON Verarbeitung
#include <EEPROM.h>          // EEPROM Speicherung
#include "esp_task_wdt.h"    // Watchdog Timer
#include <string>            // String manipulation
#include <ArduinoOTA.h>      // Over-the-Air Updates
#include <freertos/FreeRTOS.h> // FreeRTOS Tasking (implizit genutzt)
#include <freertos/task.h>     // FreeRTOS Tasking (für Stack Check)
#include <map>               // Für Session Management
#include <cstdlib>           // Für random()
//#include <ctime>             // Für time() als Seed (optional besser)
#include <ESPAsyncWebServer.h> // HTTP Async Server (aus Code 1)
#include <AsyncTCP.h>        // TCP für Async Server (aus Code 1)
#include <SPI.h>             // Für MFRC522 (aus Code 2)
#include <MFRC522.h>         // Für MFRC522 (aus Code 2)
#include <driver/ledc.h>     // Für LEDC PWM (aus Code 2)

#include <HTTPClient.h>      // NEU: Für Shelly Provisioning

//Aktuelle Versionsnummer
const char* version = "alpha_v37"; // Ihre aktuelle Versionsnummer

// === Pin-Konfiguration (aus Code 2, angepasst) ===
// LEDs (Code 2)
#define RGB1_blue 13
#define RGB1_green 14
#define RGB1_red 12 

// Buzzer (Code 2)
#define BUZZER_PIN 33
#define LEDC_CHANNEL_BLUE   0
#define LEDC_CHANNEL_GREEN  1
#define LEDC_CHANNEL_RED    2
#define LEDC_CHANNEL_BUZZER 3

// NFC Reader (MFRC522 - Code 2)
#define RST_PIN 22
#define SS_PIN 21
MFRC522 mfrc522(SS_PIN, RST_PIN);
#define NOTE_A3  220
#define NOTE_C5  523
#define NOTE_E5  659
#define NOTE_G5  784


// Erfolgsmelodie für Anmeldung (aufsteigend)
int melody_signIn[] = {
  NOTE_C5, NOTE_E5, NOTE_G5
};
int tempo_signIn[] = {
  12, 12, 10 
};

// Abschlussmelodie für Abmeldung (absteigend)
int melody_signOut[] = {
  NOTE_G5, NOTE_E5, NOTE_C5
};
int tempo_signOut[] = {
  12, 12, 10
};

// Warnmelodie für unbekannte Karte
int melody_warning[] = {
  NOTE_A3, NOTE_A3, NOTE_A3, NOTE_A3, NOTE_A3, NOTE_A3
};
int tempo_warning[] = {
  16, 16, 16 , 16, 16, 16 
};

// PWM-Einstellungen (Code 2)
const int ledFreq = 5000;
const int buzzerFreq = 2000; // Frequenz für den Piepton
const int resolution = 8;   // 8-Bit Auflösung (0-255)

// === EEPROM-Einstellungen (aus Code 1, Größe angepasst) ===
#define EEPROM_SIZE 1025 // Wie in Code 1, für Web-Enable-Flag
#define EEPROM_ADDR_WEB_ENABLED 1024 // Adresse für Web Interface Aktivierungsstatus

char storedSSID[128] = "";
char storedPassword[128] = "";
char storedMQTTServer[128] = "";
char storedMQTTPort[128] = "";
char storedDST[128] = "";
char storedSRC[128] = ""; // Dient auch als MQTT Client ID
char storedOTA_name[128] = "";
char storedOTA_pass[128] = "";

bool webInterfaceEnabled = true; // Nur Konfig-Seite aktiv, übrige Seiten entfernt

// === Netzwerk & MQTT (Kombiniert, AsyncWebServer von Code 1) ===
AsyncWebServer server(80); // Async Webserver von Code 1
#if 0
AsyncWebSocket ws("/ws");  // WebSocket Server (deaktiviert)
#endif

#define MQTT_MAX_PACKET_SIZE 1024
WiFiClient espClient;
PubSubClient client(espClient);
String macAddress = ""; // Wird in setup gefüllt

// === Globale Zustandsvariablen (Kombiniert und angepasst) ===
const String PURGE_CARD_UID = "F3A07AF6"; // UID der Purge-Karte
bool knownOutputState = false;
bool currentOutput = false;
unsigned long lastKeepAliveTime = 0;
unsigned long lastMQTTReconnectAttempt = 0;
bool setupMode = false;

// NEU: Globale Variable für BigBrother-Modus und dessen Standardfarbe
bool isBigBrotherMode = false;
const byte TURQUOISE_R = 0;
const byte TURQUOISE_G = 175;
const byte TURQUOISE_B = 175;

// NEUE Variablen für periodische Anfrage und Timeout
unsigned long lastPeriodicSwitchRequestTime = 0;
const unsigned long periodicSwitchRequestInterval = 30000; // 30 Sekunden
bool waitingForSwitchResponse = false;
unsigned long switchResponseTimeoutTime = 0;
// Timeout-Dauer sollte kürzer als das Sendeintervall sein,
// damit eine neue Anfrage nicht gesendet wird, während noch auf den Timeout einer alten gewartet wird.
// Oder der Timeout setzt waitingForSwitchResponse zurück.
const unsigned long switchResponseTimeoutDuration = 5000; // 2 Sekunden Timeout für Antwort
bool inInitialRequestPhase = false; // NEU: True direkt nach der initialen Anfrage aus reconnect()

// NFC/Scan Debounce
unsigned long lastScanTime = 0;
String lastUID = "";
const unsigned long scanDebounceTime = 2000;
bool newUserModeActive = false;
unsigned long newUserModeStartTime = 0;
const unsigned long newUserModeDuration = 20000; // 20 Sekunden
bool oldUserModeActive = false;          // NEU
unsigned long oldUserModeStartTime = 0;  // NEU

// === Funktionsdeklarationen (Erweitert und angepasst) ===
void savePreferences();
void loadPreferences();
void purgeEEPROM();
void reconnect();
void setLEDStatus(byte r, byte g, byte b); // Angepasst für RGB Pins
void mqttCallback(char* topic, byte* payload, unsigned int length);
void setup_wifi();
void startAccessPoint();
void sendKeepAlive();
void sendRequest();
void sendDeviceIP();
void sendVersionInfo();
void sendNFCDataToBroker(String uid); // Nimmt jetzt UID
void setupWiFiAndOTA();
void beep(int durationMs = 50); // Angepasst für PWM Buzzer
void processSerialInput();
void serial_eprom_set();
void pseudoDisplayMessage(String line1, String line2 = "", String line3 = "", String line4 = "", int size = 1, bool clear = true); // Ersetzt displayMessage
bool attemptToConfigureSlaveReader(JsonObject slaveConfigJson, const char* slaveAP_SSID, const char* slaveAP_Password);;
String urlEncode(const String& str);
void buildBaseMqttJson(JsonDocument& doc);
void sendPurgeNotificationToBroker();

// WebSocket
void sendWsMqttMessage(const char* direction, const char* topic, const String& payload);
void onWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len);

// MQTT Sende-Helfer
void sendStatusInfoToBroker();
void sendHeapInfoToBroker();

// Webserver Handler (von Code 1)
void handleRootGet(AsyncWebServerRequest *request);
void handleConfigGet(AsyncWebServerRequest *request);
void handleConfigPost(AsyncWebServerRequest *request);
void handleActionsGet(AsyncWebServerRequest *request);
void handleActionsPost(AsyncWebServerRequest *request);
void handleDangerGet(AsyncWebServerRequest *request);
void handleDangerPost(AsyncWebServerRequest *request);

// Hilfsfunktion für HTML-Generierung (von Code 1)
String generatePageWrapper(const String& title, const String& bodyContent, bool includeWebSocketJS = false);
String generateNavigation();
// LEDC Setup (von Code 2)
void setupLEDC();
bool handleShellyProvisioning(JsonObject& shellyParams); // NEU
bool connectToWiFi_ShellyProvisioner(const char* ssid, const char* password, int maxAttempts = 20); // NEU
unsigned long getNextShellyRequestId(); // NEU
bool configureShellyWiFiAndGetIP(const char* currentShellyApIp, const char* targetSsid, const char* targetPassword, char* foundIpBuffer, size_t bufferSize, const char* shelly_ap_ssid_for_connect, const char* shelly_ap_password_for_connect); // NEU (angepasst)
bool configureShellyMqttOnHomeNetwork(const char* shellyHomeIp, const char* mqtt_server_host, int mqtt_server_port, const char* mqtt_user, const char* mqtt_password, const char* mqtt_topic_prefix); // NEU (angepasst)
bool deployMjsScriptToShellyOnHomeNetwork(const char* shellyHomeIp); // NEU (angepasst)
bool rebootShellyOnHomeNetwork(const char* shellyHomeIp); // NEU (angepasst
bool disableShellyBluetoothOnHomeNetwork(const char* shellyHomeIp);
unsigned long shelly_request_id_counter = 0; // Umbenannt
void sendProvisioningStatus(bool isBusy, const char* type, bool success = true);

const char* MJS_SCRIPT_NAME_FOR_SHELLY = "MQTT_V44"; // Name aus Shelly Provisioner
int mjsScriptId_for_shelly = -1; // Wird dynamisch gesetzt
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Das mJS-Skript aus dem Shelly Provisioner (bereinigt)
char MJS_SCRIPT_FOR_SHELLY[] PROGMEM = R"MJS_END(
let DEVICE_MODEL = Shelly.getDeviceInfo().model; let SWITCH_ID = -1; if (Shelly.getComponentConfig("switch", 0) !== null) { SWITCH_ID = 0; } else if (Shelly.getComponentConfig("switch", 100) !== null) { SWITCH_ID = 100; } if (SWITCH_ID === -1) { return; } let isProLedDevice = (Shelly.getComponentConfig("light", 0) !== null); let isPlugLedDevice = (Shelly.getComponentConfig("plugs_ui", 0) !== null); let mqtt_config = Shelly.getComponentConfig("mqtt"); let mqtt_prefix = ""; if (mqtt_config && typeof mqtt_config.topic_prefix === 'string' && mqtt_config.topic_prefix !== "") { mqtt_prefix = mqtt_config.topic_prefix; } else { mqtt_prefix = Shelly.getDeviceInfo().id; } let unified_topic = mqtt_prefix; let autoOffWaitMinutes = 2; let autoOffMinWatt = null; let autoOffCheckIntervalSeconds = 1; let belowSinceTs = null; const AUTO_OFF_STORAGE_KEY = "autoOffConfig"; function saveAutoOffConfig() { let obj = { minWatt: (typeof autoOffMinWatt === 'number') ? autoOffMinWatt : null, waitMin: (typeof autoOffWaitMinutes === 'number') ? autoOffWaitMinutes : 2 }; Script.storage.setItem(AUTO_OFF_STORAGE_KEY, JSON.stringify(obj)); } function loadAutoOffConfig() { let raw = Script.storage.getItem(AUTO_OFF_STORAGE_KEY); if (raw) { try { let config = JSON.parse(raw); if (config) { autoOffMinWatt = (typeof config.minWatt === 'number' || config.minWatt === null) ? config.minWatt : null; autoOffWaitMinutes = (typeof config.waitMin === 'number' && config.waitMin >= 0) ? config.waitMin : 2; } } catch (e) {} } } let C_BLUE = { r: 0, g: 0, b: 255, name: "Blau (System-Status)" }; let C_GREEN = { r: 0, g: 255, b: 0, name: "Gruen (An)" }; let C_RED = { r: 255, g: 0, b: 0, name: "Rot (Aus)" }; let currentActiveLEDLogicName = ""; let requestSwitchTimeoutSeconds = 60; let ledCheckIntervalSeconds = 10; let readerActivityTimeoutCounter = 0; let readerActivityTimeoutMaxCount = requestSwitchTimeoutSeconds / ledCheckIntervalSeconds; function getDeviceIp() { let wifiStatus = Shelly.getComponentStatus("wifi"); return (wifiStatus && wifiStatus.sta_ip) ? wifiStatus.sta_ip : "N/A"; } function nowSeconds() { return Shelly.getComponentStatus("sys").uptime; } function applyProLedConfig(onColorRgb, offColorRgb, logicalStateDebugName) { let configToSet = { id: 0, config: { "default": { on_color: [onColorRgb.r, onColorRgb.g, onColorRgb.b], off_color: [offColorRgb.r, offColorRgb.g, offColorRgb.b], on_brightness: 100, off_brightness: 100 } } }; Shelly.call("Light.SetConfig", configToSet, function(result, error_code, error_message, ud) { if (error_code === 0) { currentActiveLEDLogicName = ud.stateName; } }, { stateName: logicalStateDebugName }); } function applyPlugUILedConfig(onColorRgb, offColorRgb, logicalStateDebugName) { let scale = function(v) { return Math.round((v / 255) * 100); }; let configToSet = { "leds": { "mode": "switch", "colors": { "switch:0": { "on": { "rgb": [scale(onColorRgb.r), scale(onColorRgb.g), scale(onColorRgb.b)], "brightness": 100 }, "off": { "rgb": [scale(offColorRgb.r), scale(offColorRgb.g), scale(offColorRgb.b)], "brightness": 100 } } } } }; Shelly.call("PLUGS_UI.SetConfig", { id: 0, config: configToSet }, function(result, error_code, error_message, ud) { if (error_code === 0) { currentActiveLEDLogicName = ud.stateName; } }, { stateName: logicalStateDebugName }); } function setDeviceLed(onColor, offColor, stateName) { if (currentActiveLEDLogicName === stateName) return; if (isProLedDevice) { applyProLedConfig(onColor, offColor, stateName); } else if (isPlugLedDevice) { applyPlugUILedConfig(onColor, offColor, stateName); } else { return; } } function updateDeviceLED() { if (!isProLedDevice && !isPlugLedDevice) return; let desiredOnColor, desiredOffColor, logicalStateName; if (!MQTT.isConnected() || readerActivityTimeoutCounter >= readerActivityTimeoutMaxCount) { logicalStateName = "SYSTEM_STATUS"; desiredOnColor = C_BLUE; desiredOffColor = C_BLUE; } else { let status = Shelly.getComponentStatus("switch", SWITCH_ID); if (status && typeof status.output === 'boolean') { logicalStateName = status.output ? "NORMAL_ON" : "NORMAL_OFF"; desiredOnColor = C_GREEN; desiredOffColor = C_RED; } else { logicalStateName = "UNKNOWN_STATE"; desiredOnColor = C_BLUE; desiredOffColor = C_BLUE; } } setDeviceLed(desiredOnColor, desiredOffColor, logicalStateName); } function publishSwitchStatus() { let status = Shelly.getComponentStatus("switch", SWITCH_ID); if (status) { let payloadObject = JSON.parse(JSON.stringify(status)); payloadObject.device_ip = getDeviceIp(); let payloadString = JSON.stringify(payloadObject); MQTT.publish(unified_topic, payloadString, 0, true); } } function setSwitchState(turnOn) { Shelly.call("Switch.Set", { id: SWITCH_ID, on: turnOn }); } function autoOffCheckFunction() { if (autoOffMinWatt === null || typeof autoOffMinWatt !== 'number') { if (belowSinceTs !== null) belowSinceTs = null; return; } let st = Shelly.getComponentStatus('switch', SWITCH_ID); if (!st || !st.output) { if (belowSinceTs !== null) belowSinceTs = null; return; } let p = (typeof st.apower === 'number') ? st.apower : -1; if (p >= autoOffMinWatt) { if (belowSinceTs !== null) belowSinceTs = null; return; } let now = nowSeconds(); if (belowSinceTs === null) { belowSinceTs = now; return; } let elapsed = now - belowSinceTs; if (elapsed >= (autoOffWaitMinutes * 60)) { setSwitchState(false); belowSinceTs = null; if (MQTT.isConnected()) { let payload = { event: "auto_off", elapsed_s: elapsed, device_ip: getDeviceIp() }; MQTT.publish(unified_topic, JSON.stringify(payload), 0, false); } } } function mqttCommandHandler(topic, message) { readerActivityTimeoutCounter = 0; if (message === "ping") { MQTT.publish(unified_topic, JSON.stringify({ response: "pong", src: Shelly.getDeviceInfo().id }), 0, false); return; } try { let parsed = JSON.parse(message); if (!parsed || typeof parsed.method !== 'string') return; let response; switch(parsed.method) { case "turn_on": setSwitchState(true); break; case "turn_off": setSwitchState(false); break; case "request_switch": publishSwitchStatus(); break; case "set_autooff_watt": autoOffMinWatt = (typeof parsed.value === 'number' && parsed.value >= 0) ? parsed.value : null; saveAutoOffConfig(); response = { response: "set_autooff_watt_ok", new_value: autoOffMinWatt }; MQTT.publish(unified_topic, JSON.stringify(response), 0, false); break; case "set_autooff_minutes": autoOffWaitMinutes = (typeof parsed.value === 'number' && parsed.value >= 0) ? parsed.value : 0; saveAutoOffConfig(); response = { response: "set_autooff_minutes_ok", new_value: autoOffWaitMinutes }; MQTT.publish(unified_topic, JSON.stringify(response), 0, false); break; case "get_autooff_config": response = { response: "get_autooff_config_response", value: { minWatt: autoOffMinWatt, waitMin: autoOffWaitMinutes }}; MQTT.publish(unified_topic, JSON.stringify(response), 0, false); break; default: } } catch (e) {} } MQTT.subscribe(unified_topic, mqttCommandHandler); Shelly.addStatusHandler(function(event) { if (event.component === "switch:" + SWITCH_ID && typeof event.delta.output !== 'undefined') { publishSwitchStatus(); belowSinceTs = null; readerActivityTimeoutCounter = 0; updateDeviceLED(); if (DEVICE_MODEL === "SPSW-202PE16EU") { let newState = event.delta.output; Shelly.call("Switch.Set", { id: 1, on: newState }); } } }); Timer.set(autoOffCheckIntervalSeconds * 1000, true, autoOffCheckFunction); Timer.set(ledCheckIntervalSeconds * 1000, true, function() { if (MQTT.isConnected()) { readerActivityTimeoutCounter++; } updateDeviceLED(); }); MQTT.setConnectHandler(function() { MQTT.subscribe(unified_topic, mqttCommandHandler); readerActivityTimeoutCounter = 0; publishSwitchStatus(); updateDeviceLED(); }); MQTT.setDisconnectHandler(function() { updateDeviceLED(); }); loadAutoOffConfig(); updateDeviceLED();
)MJS_END";

void playMelody(int melody[], int noteDurations[], int melodySize) {
  for (int thisNote = 0; thisNote < melodySize; thisNote++) {
    int noteDuration = 1000 / noteDurations[thisNote];
    int frequency = melody[thisNote];
    
    if (frequency == 0) {
      ledcWrite(LEDC_CHANNEL_BUZZER, 0);
      delay(noteDuration);
    } else {
      ledcWriteTone(LEDC_CHANNEL_BUZZER, frequency);
      delay(noteDuration);
      ledcWrite(LEDC_CHANNEL_BUZZER, 0);
    }

    delay(noteDuration * 0.20);
  }
}


String generatePageWrapper(const String& title, const String& bodyContent, bool includeWebSocketJS) { // Default-Argument in Deklaration, nicht hier
    String html = "";
    html.reserve(9000); // Speicherreservierung
    html += R"rawliteral(
<!DOCTYPE html><html lang="de"><head><meta charset="UTF-8"><title>)rawliteral";
    html += title;
    html += R"rawliteral( - IGAS Reader</title><meta name='viewport' content='width=device-width, initial-scale=1'><style>
:root { --primary-color: #4CAF50; --primary-dark: #45a049; --secondary-color: #f44336; --secondary-dark: #d32f2f; --light-gray: #f4f4f4; --medium-gray: #ccc; --dark-gray: #555; --text-color: #333; --white: #fff; --info-bg: #e7f3fe; --info-border: #2196F3; --warning-bg: #fff3e0; --warning-text: #e65100; --warning-border: #ff9800; --success-bg: #e8f5e9; --success-text: #2e7d32; --success-border: var(--primary-color); --border-radius: 5px; --box-shadow: 0 2px 8px rgba(0,0,0,0.1); }
body { font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif; line-height: 1.6; margin: 0; background-color: var(--light-gray); color: var(--text-color); display: flex; justify-content: center; padding: 20px; }
.container { max-width: 700px; width: 100%; background-color: var(--white); padding: 30px; border-radius: var(--border-radius); box-shadow: var(--box-shadow); margin: 20px 0; }
h1, h2 { color: var(--dark-gray); margin-bottom: 0.5em; } h1 { text-align: center; border-bottom: 1px solid #eee; padding-bottom: 15px; margin-bottom: 25px; color: var(--primary-color); }
h2 { margin-top: 30px; border-bottom: 1px solid #eee; padding-bottom: 8px; margin-bottom: 20px; } label { display: block; margin-bottom: 5px; font-weight: bold; color: var(--dark-gray); }
input[type=text], input[type=password] { width: 100%; padding: 12px; margin-bottom: 10px; border: 1px solid var(--medium-gray); border-radius: var(--border-radius); box-sizing: border-box; font-size: 1em; transition: border-color 0.2s; }
input[type=text]:focus, input[type=password]:focus { border-color: var(--primary-color); outline: none; }
input[type=submit], button[type=submit] { background-color: var(--primary-color); color: var(--white); padding: 10px 20px; border: none; border-radius: var(--border-radius); cursor: pointer; font-size: 1em; font-weight: bold; width: 100%; margin-top: 10px; transition: background-color 0.2s; display: block;}
input[type=submit]:hover, button[type=submit]:hover { background-color: var(--primary-dark); }
input[type=submit].logout { background-color: var(--secondary-color); margin-top: 15px; width: auto; padding: 10px 25px;} input[type=submit].logout:hover { background-color: var(--secondary-dark); }
input[type=submit].disable { background-color: var(--secondary-color); margin-top: 5px;} input[type=submit].disable:hover { background-color: var(--secondary-dark); }
input[type=submit].purge { background-color: var(--secondary-color); margin-top: 5px;} input[type=submit].purge:hover { background-color: var(--secondary-dark); }
button.action { background-color: #555; width: auto; min-width: 150px; display: inline-block; margin-right: 10px; margin-bottom: 10px; padding: 10px 15px; font-size: 0.9em;}
button.action:hover { background-color: #333; }
button.danger { background-color: var(--secondary-color); } button.danger:hover { background-color: var(--secondary-dark); }
.info { background-color: var(--info-bg); border-left: 5px solid var(--info-border); padding: 15px 20px; margin-bottom: 25px; border-radius: var(--border-radius); font-size: 0.95em; } .info b { color: #333; }
.feedback { background-color: var(--success-bg); border-left: 5px solid var(--success-border); color: var(--success-text); padding: 15px 20px; margin-bottom: 25px; border-radius: var(--border-radius); font-weight: bold; font-size: 0.95em; display: none; /* Wird per JS eingeblendet */ }
.warning { background-color: var(--warning-bg); border-left: 5px solid var(--warning-border); color: var(--warning-text); padding: 15px 20px; margin-bottom: 15px; border-radius: var(--border-radius); font-weight: bold; font-size: 0.95em; }
small { display: block; margin-top: -5px; margin-bottom: 15px; color: #777; font-size: 0.9em; } hr { border: none; border-top: 1px solid #eee; margin: 30px 0; }
.action-button-group button { display: inline-block; margin-right: 5px; margin-bottom: 5px; } /* Angepasst für Buttons */
#mqtt-incoming, #mqtt-outgoing { min-height: 150px; max-height: 300px; overflow-y: scroll; border: 1px solid #ccc; background-color: #f9f9f9; padding: 5px; font-size: 0.8em; white-space: pre-wrap; word-break: break-all; margin-top: 5px; }
#mqtt-outgoing { background-color: #eef9ee; } .mqtt-log-line { margin-bottom: 5px; border-bottom: 1px dashed #eee; padding-bottom: 3px; }
.mqtt-log-line .timestamp { color: #888; font-size: 0.9em; margin-right: 5px;} .mqtt-log-line .topic { font-weight: bold; } .mqtt-log-line .payload { margin-left: 10px; white-space: pre-wrap; }
.mqtt-log-line.system { color: blue; } .mqtt-log-line.error { color: red; }
.navigation { margin-bottom: 20px; padding-bottom: 10px; border-bottom: 1px solid #eee; text-align: center; } .navigation a { margin: 0 10px; text-decoration: none; color: var(--primary-color); font-weight: bold; } .navigation a:hover { text-decoration: underline; }
@media (max-width: 768px) { .container { padding: 20px; } h1 { font-size: 1.8em; } input[type=submit], button[type=submit] { padding: 12px 20px; } }
@media (max-width: 480px) { body { padding: 10px; } .container { padding: 15px; margin: 10px 0;} h1 { font-size: 1.5em; } .action-button-group button { display: block; width: 100%; margin-right: 0;} }
</style></head><body><div class='container'><h1>)rawliteral";
    html += title;
    html += R"rawliteral(</h1>)rawliteral";
    html += generateNavigation();
    html += bodyContent;

    if (includeWebSocketJS) {
     html += R"rawliteral(<script>
     const incomingDiv = document.getElementById('mqtt-incoming'); const outgoingDiv = document.getElementById('mqtt-outgoing'); const feedbackDiv = document.getElementById('action-feedback'); const MAX_LINES = 50;
     let gateway = `ws://${window.location.hostname}/ws`; let websocket;
     window.addEventListener('load', initWebSocket);
     function initWebSocket() { console.log('Versuche WS...'); websocket = new WebSocket(gateway); websocket.onopen = onWsOpen; websocket.onclose = onWsClose; websocket.onmessage = onWsMessage;}
     function onWsOpen(event) { console.log('WS geöffnet.'); logMessage(incomingDiv, '[WebSocket Verbunden]', 'system');}
     function onWsClose(event) { console.log('WS geschlossen.'); logMessage(incomingDiv, '[WebSocket Getrennt]', 'system error'); setTimeout(initWebSocket, 5000);}
     function onWsMessage(event) { console.log('WS Rx:', event.data); try { let msg = JSON.parse(event.data); let targetDiv = (msg.type === 'incoming') ? incomingDiv : outgoingDiv; let direction = (msg.type === 'incoming') ? '<=' : '=>'; let payloadFmt = msg.payload; try { if ((payloadFmt.startsWith('{')&&payloadFmt.endsWith('}')) || (payloadFmt.startsWith('[')&&payloadFmt.endsWith(']'))) { payloadFmt = JSON.stringify(JSON.parse(msg.payload), null, 2); } } catch(e){} let html = `<span class="topic">${direction} [${escapeHtml(msg.topic)}]</span><pre class="payload">${escapeHtml(payloadFmt)}</pre>`; logMessage(targetDiv, html, msg.type); } catch (e) { console.error("WS Parse Error:", e); logMessage(incomingDiv, `[RAW] ${escapeHtml(event.data)}`, 'error');}}
     function escapeHtml(unsafe) { if (typeof unsafe !== 'string') { try { unsafe = JSON.stringify(unsafe); } catch (e) { unsafe = String(unsafe); } } return unsafe.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;").replace(/'/g, "&#039;");}
     function logMessage(element, messageHtml, type) { if (!element) return; const ts = new Date().toLocaleTimeString(); const line = document.createElement('div'); line.classList.add('mqtt-log-line'); if (type === 'error' || type === 'system error') { line.classList.add('error'); } else if (type === 'system') { line.classList.add('system'); } else if (type === 'outgoing') { line.classList.add('outgoing'); } else { line.classList.add('incoming'); } line.innerHTML = `<span class="timestamp">[${ts}]</span> ${messageHtml}`; element.appendChild(line); while (element.childNodes.length > MAX_LINES) { element.removeChild(element.firstChild); } element.scrollTop = element.scrollHeight;}
     if(document.getElementById('btn-request-status')) { // Prüft ob die Buttons auf der aktuellen Seite existieren
       document.getElementById('btn-request-status')?.addEventListener('click', () => handleActionButtonClick('request_status'));
       document.getElementById('btn-send-status')?.addEventListener('click', () => handleActionButtonClick('send_status'));
       document.getElementById('btn-heap-check')?.addEventListener('click', () => handleActionButtonClick('heap_check'));
       document.getElementById('btn-simulate-nfc')?.addEventListener('click', () => handleActionButtonClick('simulate_nfc', { nfc_id: 'TestUID123' })); // Angepasste Test-UID
       document.getElementById('btn-reboot')?.addEventListener('click', () => {if (confirm('Sicher, dass Sie das Gerät neu starten möchten?')) {handleActionButtonClick('reboot');}});
     }
     function handleActionButtonClick(actionName, params = {}) { if(!feedbackDiv) { console.error("Feedback DIV nicht gefunden!"); return; } feedbackDiv.style.display = 'none'; feedbackDiv.textContent = `Sende Aktion: ${actionName}...`; feedbackDiv.className = 'feedback'; feedbackDiv.style.backgroundColor = '#e7f3fe'; feedbackDiv.style.borderColor = '#2196F3'; feedbackDiv.style.color = '#333'; feedbackDiv.style.display = 'block'; const formData = new URLSearchParams(); formData.append('action', actionName); for (const key in params) { formData.append(key, params[key]); } fetch('/actions', { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded', }, body: formData }) .then(response => { if (!response.ok) { return response.text().then(text => { throw new Error(`HTTP ${response.status}: ${text || 'Server Fehler'}`); }); } return response.text(); }) .then(text => { feedbackDiv.textContent = `Aktion '${actionName}' erfolgreich ausgelöst. Antwort: ${text}`; feedbackDiv.style.backgroundColor = ''; feedbackDiv.style.borderColor = ''; feedbackDiv.style.color = ''; console.log(`Aktion ${actionName} OK: ${text}`); setTimeout(() => { feedbackDiv.style.display = 'none'; }, 5000); }) .catch(error => { feedbackDiv.textContent = `Fehler bei Aktion '${actionName}': ${error.message}`; feedbackDiv.style.backgroundColor = '#ffebee'; feedbackDiv.style.borderColor = '#d32f2f'; feedbackDiv.style.color = '#c62828'; console.error(`Fehler bei Aktion ${actionName}:`, error); if (actionName === 'reboot') { feedbackDiv.textContent = `Aktion '${actionName}' ausgelöst. Verbindung wird/wurde getrennt...`; } }); }
     </script>)rawliteral";
    }
    html += R"rawliteral(</div></body></html>)rawliteral";
    return html;
}

String generateNavigation() {
    String nav = "<div class='navigation'>";
    nav += "<a href='/config'>Konfiguration</a>";
    nav += "</div><hr>";
    return nav;
}

void handleRootGet(AsyncWebServerRequest *request) {
    request->redirect("/config");
}

void handleConfigGet(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    
    Serial.println("handleConfigGet: Sende Konfigurationsseite");
    String formContent = "";
    formContent.reserve(3000);
    formContent += R"rawliteral(<form method='POST' action='/config'>)rawliteral";
    formContent += R"rawliteral(<h2>Netzwerk Konfiguration</h2><label for='ssid'>WLAN SSID:</label><input type='text' id='ssid' name='ssid' value=')rawliteral"; formContent += String(storedSSID); formContent += R"rawliteral(' required placeholder='WLAN Name'><label for='password'>WLAN Passwort:</label><input type='password' id='password' name='password' value=')rawliteral"; formContent += String(storedPassword); formContent += R"rawliteral(' placeholder='WLAN Passwort'><small>Leer lassen für offenes WLAN.</small><hr>)rawliteral";
    formContent += R"rawliteral(<h2>MQTT Konfiguration</h2><label for='mqtt_server'>MQTT Server:</label><input type='text' id='mqtt_server' name='mqtt_server' value=')rawliteral"; formContent += String(storedMQTTServer); formContent += R"rawliteral(' required placeholder='IP oder Hostname'><label for='mqtt_port'>MQTT Port:</label><input type='text' id='mqtt_port' name='mqtt_port' value=')rawliteral"; formContent += String(storedMQTTPort); formContent += R"rawliteral(' required pattern='\d+' title='Nur Zahlen' placeholder='1883'><label for='dst'>MQTT Ziel-Topic:</label><input type='text' id='dst' name='dst' value=')rawliteral"; formContent += String(storedDST); formContent += R"rawliteral(' required placeholder='ziel/topic'><small>Basis-Topic für Nachrichten vom Reader.</small><label for='src'>MQTT Eigene ID:</label><input type='text' id='src' name='src' value=')rawliteral"; formContent += String(storedSRC); formContent += R"rawliteral(' required placeholder='reader_keller'><small>Client ID & Teil des Sende-Topics.</small><hr>)rawliteral";
    formContent += R"rawliteral(<h2>OTA Konfiguration</h2><label for='ota_name'>OTA Hostname:</label><input type='text' id='ota_name' name='ota_name' value=')rawliteral"; formContent += String(storedOTA_name); formContent += R"rawliteral(' required placeholder='reader_keller_ota'><small>Name für drahtlose Updates.</small><label for='ota_pass'>OTA Passwort:</label><input type='password' id='ota_pass' name='ota_pass' value=')rawliteral"; formContent += String(storedOTA_pass); formContent += R"rawliteral(' placeholder='OTA Update Passwort'><small>Optional.</small><hr>)rawliteral";
    formContent += R"rawliteral(<input type='hidden' name='action' value='save_settings'><input type='submit' value='Speichern und Neustarten'></form>)rawliteral";
    request->send(200, "text/html", generatePageWrapper("Konfiguration", formContent)); // includeWebSocketJS ist false by default
}

void handleConfigPost(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    
    Serial.println("handleConfigPost: Verarbeite Konfigurations-POST");
    String action = request->hasParam("action", true) ? request->getParam("action", true)->value() : "";
    if (!action.equals("save_settings")) {
        request->send(400, "text/plain", "Bad Request: Invalid action for /config");
        return;
    }
    String ssid = request->hasParam("ssid", true) ? request->getParam("ssid", true)->value() : "";
    String password = request->hasParam("password", true) ? request->getParam("password", true)->value() : "";
    String mqtt_serv = request->hasParam("mqtt_server", true) ? request->getParam("mqtt_server", true)->value() : "";
    String mqtt_port = request->hasParam("mqtt_port", true) ? request->getParam("mqtt_port", true)->value() : "";
    String dst_topic = request->hasParam("dst", true) ? request->getParam("dst", true)->value() : "";
    String src_id = request->hasParam("src", true) ? request->getParam("src", true)->value() : "";
    String ota_name = request->hasParam("ota_name", true) ? request->getParam("ota_name", true)->value() : "";
    String ota_pass = request->hasParam("ota_pass", true) ? request->getParam("ota_pass", true)->value() : "";

    if (ssid.isEmpty() || mqtt_serv.isEmpty() || mqtt_port.isEmpty() || dst_topic.isEmpty() || src_id.isEmpty() || ota_name.isEmpty()) {
        Serial.println("Fehler: Essentielle Felder fehlen bei /config POST.");
        String errorHtml = R"rawliteral(<!DOCTYPE html><html><head><title>Fehler</title><meta name='viewport' content='width=device-width, initial-scale=1'><style>body{font-family:sans-serif;padding:20px;background-color:#ffebee;color:#c62828;}.container{max-width:600px;margin:auto;background:#fff;padding:20px;border-radius:8px;box-shadow:0 2px 4px rgba(0,0,0,0.1);}h1{color:#d32f2f;}</style></head><body><div class='container'><h1>Fehler</h1><p>Nicht alle erforderlichen Felder (SSID, MQTT Server/Port, DST, SRC, OTA Name) wurden ausgefüllt.</p><p><a href='/config'>Zurück zur Konfiguration</a></p></div></body></html>)rawliteral";
        request->send(400, "text/html", errorHtml);
        return;
    }
    Serial.println("Speichere Konfiguration von /config POST...");
    strncpy(storedSSID, ssid.c_str(), sizeof(storedSSID) - 1); storedSSID[sizeof(storedSSID)-1] = '\0';
    strncpy(storedPassword, password.c_str(), sizeof(storedPassword) - 1); storedPassword[sizeof(storedPassword)-1] = '\0';
    strncpy(storedMQTTServer, mqtt_serv.c_str(), sizeof(storedMQTTServer) - 1); storedMQTTServer[sizeof(storedMQTTServer)-1] = '\0';
    strncpy(storedMQTTPort, mqtt_port.c_str(), sizeof(storedMQTTPort) - 1); storedMQTTPort[sizeof(storedMQTTPort)-1] = '\0';
    strncpy(storedDST, dst_topic.c_str(), sizeof(storedDST) - 1); storedDST[sizeof(storedDST)-1] = '\0';
    strncpy(storedSRC, src_id.c_str(), sizeof(storedSRC) - 1); storedSRC[sizeof(storedSRC)-1] = '\0';
    strncpy(storedOTA_name, ota_name.c_str(), sizeof(storedOTA_name) - 1); storedOTA_name[sizeof(storedOTA_name)-1] = '\0';
    strncpy(storedOTA_pass, ota_pass.c_str(), sizeof(storedOTA_pass) - 1); storedOTA_pass[sizeof(storedOTA_pass)-1] = '\0';
    savePreferences();
    String successHtml = R"rawliteral(<!DOCTYPE html><html><head><title>Gespeichert</title><meta name='viewport' content='width=device-width, initial-scale=1'><meta http-equiv='refresh' content='7;url=/'><style>body{font-family:sans-serif;padding:20px;background-color:#e8f5e9;color:#2e7d32;}.container{max-width:600px;margin:auto;background:#fff;padding:20px;border-radius:8px;box-shadow:0 2px 4px rgba(0,0,0,0.1);text-align:center;}h1{color:#388e3c;}</style></head><body><div class='container'><h1>Gespeichert</h1><p>Einstellungen wurden gespeichert. Gerät startet neu...</p><p>(Weiterleitung zur Hauptseite in 7s)</p></div></body></html>)rawliteral";
    request->send(200, "text/html", successHtml);
    delay(2000); ESP.restart(); return;
}

#if 0
void handleActionsGet(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    
    Serial.println("handleActionsGet: Sende Aktionsseite mit WS Monitor");
    String pageBody = "";
    pageBody.reserve(4000);
    pageBody += "<div id='action-feedback' class='feedback'></div>"; // Feedback Bereich
    pageBody += R"rawliteral(<h2>Geräteaktionen</h2><div class="action-button-group">
        <button id='btn-request-status' type='button' class='action'>MQTT Status Anfordern</button>
        <button id='btn-send-status' type='button' class='action'>Verbindungsstatus Senden (MQTT)</button>
        <button id='btn-heap-check' type='button' class='action'>Speicherinfo Senden (MQTT)</button>
        <button id='btn-simulate-nfc' type='button' class='action'>NFC 'TestUID123' Simulieren</button> 
        <button id='btn-reboot' type='button' class='action danger'>Gerät Neu Starten</button>
    </div><hr>)rawliteral";
    pageBody += R"rawliteral(<h2>MQTT Monitor (Live via WebSocket)</h2><div style="display: flex; flex-wrap: wrap; gap: 10px;"><div style="flex: 1; min-width: 250px;"><h3>Eingehend:</h3><div id="mqtt-incoming"></div></div><div style="flex: 1; min-width: 250px;"><h3>Ausgehend:</h3><div id="mqtt-outgoing"></div></div></div><hr>)rawliteral";
    request->send(200, "text/html", generatePageWrapper("Aktionen & Monitor", pageBody, true)); // WebSocket JS aktivieren
}

void handleActionsPost(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    Serial.println("handleActionsPost: Verarbeite Aktions-POST");
    String action = request->hasParam("action", true) ? request->getParam("action", true)->value() : "";

    if (action.equals("request_status")) {
        Serial.println("Aktion: Statusanfrage via Web"); sendRequest();
        request->send(200, "text/plain", "OK: Status Requested");
    } else if (action.equals("heap_check")) {
        Serial.println("Aktion: Heap Check via Web"); sendHeapInfoToBroker();
        request->send(200, "text/plain", "OK: Heap Info Sent");
    } else if (action.equals("send_status")) {
        Serial.println("Aktion: Status senden via Web"); sendStatusInfoToBroker();
        request->send(200, "text/plain", "OK: Status Sent");
    } else if (action.equals("simulate_nfc")) {
        if (request->hasParam("nfc_id", true)) {
            String nfcId = request->getParam("nfc_id", true)->value();
            Serial.println("Aktion: NFC Scan simulieren ('" + nfcId + "') via Web"); 
            pseudoDisplayMessage("Web Aktion", "Simuliere NFC:", nfcId); // Kein Display, nur Serial
            sendNFCDataToBroker(nfcId); // Diese Funktion sendet die UID via MQTT
            request->send(200, "text/plain", "OK: NFC Simulated");
        } else {
            Serial.println("Fehler: NFC Simulation ohne nfc_id Parameter.");
            request->send(400, "text/plain", "ERROR: Missing nfc_id parameter");
        }
    } else if (action.equals("reboot")) {
        Serial.println("Aktion: Reboot via Web"); 
        pseudoDisplayMessage("Web Aktion", "Neustart..."); // Kein Display, nur Serial
        request->send(200, "text/plain", "OK: Reboot initiated");
        delay(1000); ESP.restart(); // Neustart nach dem Senden der Antwort
    } else {
        Serial.println("Unbekannte POST Aktion auf /actions: " + action);
        request->send(400, "text/plain", "Bad Request: Unknown action");
    }
}

void handleDangerGet(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    
    Serial.println("handleDangerGet: Sende Gefahrenzone-Seite");
    String pageBody = "";
    pageBody.reserve(2000);
    pageBody += R"rawliteral(<form method='POST' action='/danger' style='margin-top: 20px;'><h2>Web Interface Deaktivieren</h2><div class='warning'><strong>Achtung:</strong> Nach dem Deaktivieren ist diese Konfigurationsseite nicht mehr erreichbar! Eine Reaktivierung ist nur über MQTT oder die serielle Konsole möglich.</div><input type='hidden' name='action' value='disable_web'><input type='submit' value='Web Interface Dauerhaft Deaktivieren' class='disable'></form><hr>)rawliteral";
    pageBody += R"rawliteral(<form method='POST' action='/danger' style='margin-top: 20px;'><h2>EEPROM Löschen (Purge)</h2><div class='warning' style='border-color: var(--secondary-color);'><strong>EXTREME VORSICHT:</strong> Löscht ALLE Einstellungen (WLAN, MQTT, etc.) und startet das Gerät im Setup-Modus neu! Nur verwenden, wenn Sie wissen, was Sie tun! Das Web Interface wird danach wieder aktiviert sein.</div><input type='hidden' name='action' value='purge_via_web'><input type='submit' value='EEPROM LÖSCHEN (PURGE)' class='purge danger' onclick="return confirm('WARNUNG: Sind Sie sicher, dass Sie ALLE Einstellungen löschen möchten?');"></form>)rawliteral";
    request->send(200, "text/html", generatePageWrapper("Gefahrenzone", pageBody)); // includeWebSocketJS ist false by default
}

void handleDangerPost(AsyncWebServerRequest *request) {
    if (!webInterfaceEnabled) { request->send(403, "text/plain", "Web interface disabled."); return; }
    
    Serial.println("handleDangerPost: Verarbeite Gefahren-POST");
    String action = request->hasParam("action", true) ? request->getParam("action", true)->value() : "";

    if (action.equals("disable_web")) {
        Serial.println("Aktion: Web Interface deaktivieren.");
        webInterfaceEnabled = false; savePreferences(); 
        pseudoDisplayMessage("Web Interface", "Deaktiviert!", "Siehe Konsole"); // Kein Display
        String disableConfirmHtml = R"rawliteral(<!DOCTYPE html><html><head><title>Deaktiviert</title><meta name='viewport' content='width=device-width, initial-scale=1'><meta http-equiv='refresh' content='5;url=/login'><style>body { font-family: sans-serif; padding: 20px; background-color: #fff3e0; color: #e65100; } .container { max-width: 600px; margin: auto; background: #fff; padding: 20px; border-radius: 8px; box-shadow: 0 2px 4px rgba(0,0,0,0.1); text-align: center;} h1 { color: #ef6c00; }</style></head><body><div class='container'><h1>Web Interface Deaktiviert</h1><p>Das Web Interface wurde deaktiviert.</p><p style='font-weight:bold; color:red;'>Reaktivierung nur via MQTT/Serial.</p><p>Weiterleitung zum Login...</p><p><a href='/logout'>Logout</a></p></div></body></html>)rawliteral";
        request->send(200, "text/html", disableConfirmHtml); return;
    } else if (action.equals("purge_via_web")) {
        Serial.println("Aktion: Purge via Web"); 
        pseudoDisplayMessage("Web Aktion", "EEPROM Purge!"); // Kein Display
        String purgeHtml = "<html><head><title>EEPROM Gelöscht</title><meta http-equiv='refresh' content='7;url=/login'></head><body><h1>EEPROM wird gelöscht...</h1><p>Gerät startet neu im Setup-Modus.</p></body></html>";
        request->send(200, "text/html", purgeHtml); delay(1000); purgeEEPROM(); ESP.restart(); return;
    } else {
        Serial.println("Unbekannte POST Aktion auf /danger: " + action);
        request->send(400, "text/plain", "Bad Request: Unknown action on /danger");
        return;
    }
}
#endif
// ENDE TEIL 1
// ================================================================
// WebSocket (von Code 1)
// ================================================================
void sendWsMqttMessage(const char* /*direction*/, const char* /*topic*/, const String& /*payload*/) {
    // WebSocket/Website bis auf Konfig-Seite entfernt: Stub spart Speicher
}

void onWsEvent(AsyncWebSocket * /*server*/, AsyncWebSocketClient * /*client*/, AwsEventType /*type*/, void * /*arg*/, uint8_t * /*data*/, size_t /*len*/) {
    // WebSocket-Events werden nicht verwendet
}

// ================================================================
// MQTT Sende-Helfer (von Code 1, pseudoDisplayMessage statt displayMessage)
// ================================================================
void sendStatusInfoToBroker() {
    if (!client.connected()) {
        Serial.println("Kann Status nicht senden, MQTT nicht verbunden.");
        pseudoDisplayMessage("Fehler", "Status Senden", "MQTT nicht verb.");
        return;
    }
    Serial.println("Sende Status-Infos via MQTT...");
    pseudoDisplayMessage("MQTT Info", "Sende Status...");
    DynamicJsonDocument statusJson(400);
    statusJson["wifiStatus"] = (WiFi.status() == WL_CONNECTED);
    if(WiFi.status() == WL_CONNECTED) statusJson["ipAddress"] = WiFi.localIP().toString();
    statusJson["mqttStatus"] = client.connected();
    statusJson["knownOutputState"] = knownOutputState;
    if(knownOutputState) statusJson["currentOutput"] = currentOutput; else statusJson["currentOutput"] = "unknown";
    statusJson["webInterfaceEnabled"] = webInterfaceEnabled;
    statusJson["src"] = storedSRC;
    statusJson["method"] = "status_report";
    String statusResponse;
    serializeJson(statusJson, statusResponse);
    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
    if(!client.publish(finalTopic, statusResponse.c_str())) {
        Serial.println("Fehler beim Senden der Status-Infos via MQTT!");
        pseudoDisplayMessage("MQTT Fehler", "Status Senden", "fehlgeschlagen");
    } else {
        Serial.println("Status-Infos erfolgreich via MQTT gesendet.");
        sendWsMqttMessage("outgoing", finalTopic, statusResponse);
    }
}

void sendHeapInfoToBroker() {
    if (!client.connected()) {
        Serial.println("Kann Heap nicht senden, MQTT nicht verbunden.");
        pseudoDisplayMessage("Fehler", "Heap Senden", "MQTT nicht verb.");
        return;
    }
    Serial.println("Sende Heap-Infos via MQTT...");
    pseudoDisplayMessage("MQTT Info", "Sende Heap Info");
    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t maxAllocHeap = ESP.getMaxAllocHeap();
    uint32_t minFreeStack = uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t); // Stack Info für aktuellen Task
    DynamicJsonDocument heapJson(300);
    heapJson["freeHeap"] = freeHeap;
    heapJson["maxAllocHeap"] = maxAllocHeap;
    heapJson["minFreeStack"] = minFreeStack; // Minimal freier Stack seit Task-Start
    heapJson["src"] = storedSRC;
    heapJson["method"] = "heap_report";
    String heapResponse;
    serializeJson(heapJson, heapResponse);
    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
    if(!client.publish(finalTopic, heapResponse.c_str())) {
        Serial.println("Fehler beim Senden der Heap-Infos via MQTT!");
        pseudoDisplayMessage("MQTT Fehler", "Heap Senden", "fehlgeschlagen");
    } else {
        Serial.println("Heap-Infos erfolgreich via MQTT gesendet.");
        sendWsMqttMessage("outgoing", finalTopic, heapResponse);
    }
}

// ================================================================
// LEDC Setup (Alternative - näher an original Code 2)
// ================================================================
void setupLEDC() {
    Serial.println("Initialisiere LEDC-PWM...");

    ledcSetup(LEDC_CHANNEL_BLUE, ledFreq, resolution);
    ledcAttachPin(RGB1_blue, LEDC_CHANNEL_BLUE);

    ledcSetup(LEDC_CHANNEL_GREEN, ledFreq, resolution);
    ledcAttachPin(RGB1_green, LEDC_CHANNEL_GREEN);

    ledcSetup(LEDC_CHANNEL_RED, ledFreq, resolution);
    ledcAttachPin(RGB1_red, LEDC_CHANNEL_RED);

    ledcSetup(LEDC_CHANNEL_BUZZER, buzzerFreq, resolution);
    ledcAttachPin(BUZZER_PIN, LEDC_CHANNEL_BUZZER);

    ledcWrite(LEDC_CHANNEL_BLUE, 0);
    ledcWrite(LEDC_CHANNEL_GREEN, 0);
    ledcWrite(LEDC_CHANNEL_RED, 0);
    ledcWrite(LEDC_CHANNEL_BUZZER, 0);
    
    Serial.println("LEDC PWM initialisiert.");
}


// ================================================================
// SETUP (Kombiniert und angepasst)
// ================================================================
void setup() {
    Serial.begin(115200);
    while (!Serial && millis() < 2000); // Warte max 2s auf Serial
    Serial.println("\n\n=== IGAS NFC Reader (ESP32DevModule Version) startet ===");
    delay(2000); // Gibt Zeit zum Lesen der Startmeldung

    // --- Watchdog ---
    Serial.println("Registriere Haupt-Task beim Watchdog...");
    esp_err_t wdt_add_err = esp_task_wdt_add(NULL); // Registriert aktuellen Task (setup/loop)
    if (wdt_add_err != ESP_OK) {
        Serial.printf("FEHLER Watchdog Add: %d\n", wdt_add_err);
    } else {
        Serial.println("Haupt-Task beim Watchdog registriert.");
    }

    // --- Hardware Initialisierung ---
    setupLEDC(); // LEDC für LEDs und Buzzer initialisieren
    setLEDStatus(0, 0, 0); // LEDs initial aus

    Serial.println("Initialisiere MFRC522 NFC Reader...");
    SPI.begin();          // Init SPI bus
    mfrc522.PCD_Init();   // Init MFRC522
    delay(4);             // Optional delay nach Init
    mfrc522.PCD_DumpVersionToSerial(); // Zeigt Infos zum RFID Chip
    Serial.println("MFRC522 initialisiert.");
    pseudoDisplayMessage("Booting...", "NFC Init OK"); // Nur Serial Output

    // --- EEPROM Laden ---
    Serial.println("Lade EEPROM Einstellungen...");
    loadPreferences(); // Lädt jetzt auch webInterfaceEnabled

    // NEU: BigBrother-Modus prüfen, nachdem die Einstellungen geladen wurden
    if (String(storedSRC).indexOf("Big_Brother") != -1) {
        isBigBrotherMode = true;
        Serial.println("###################################");
        Serial.println("### Big_Brother Modus AKTIVIERT ###");
        Serial.println("###################################");
    }

    // --- Zufallsgenerator ---
    randomSeed(micros() + millis()); // Für Session IDs

    // --- Webserver Handler registrieren (NUR wenn aktiviert) ---
    if (webInterfaceEnabled) {
        Serial.println("Registriere Webserver: nur Konfiguration aktiv...");
        // Nur Konfig-Seite bereitstellen und Root auf /config umleiten
        server.on("/config", HTTP_GET, handleConfigGet);
        server.on("/config", HTTP_POST, handleConfigPost);
        server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){ request->redirect("/config"); });

        server.onNotFound([](AsyncWebServerRequest *request){
            request->send(44, "text/plain", "404: Not Found");
        });
        Serial.println("Webserver-Handler registriert: /config (GET/POST)");

    } else {
        // Web Interface ist deaktiviert
        Serial.println("Web Interface ist deaktiviert. Webserver Handler werden NICHT registriert.");
        // Minimaler NotFound Handler, um immer 403 zu senden
        server.onNotFound([](AsyncWebServerRequest *request){
            request->send(403, "text/plain", "Web interface is currently disabled via configuration.");
        });
    }

    // --- Setup-Modus oder Normaler Start ---
    if (strlen(storedSSID) == 0 || strlen(storedMQTTServer) == 0 || strlen(storedMQTTPort) == 0 || strlen(storedDST) == 0 || strlen(storedSRC) == 0 || strlen(storedOTA_name) == 0) {
        // === Setup Modus ===
        Serial.println("Wichtige Einstellungen fehlen. Starte Setup Modus (AP).");
        pseudoDisplayMessage("Setup Modus", "Verbinde mit", "IGAS_Reader_ESP32");
        setLEDStatus(0, 0, 255); // Blau für Setup Modus
        setupMode = true;
        startAccessPoint(); // Diese Funktion startet auch den Server im AP Modus
        Serial.println("Setup Modus aktiv. Webserver sollte im AP Modus laufen.");

    } else {
        // === Normaler Start ===
        setupMode = false;
        pseudoDisplayMessage("Verbinde WLAN", storedSSID);
        setLEDStatus(255, 255, 0); // Yellow for connecting
        Serial.print("Versuche Verbindung zu WLAN: ");
        Serial.println(storedSSID);
        WiFi.mode(WIFI_STA);
        WiFi.begin(storedSSID, storedPassword); // Just START the connection
    }
    // KORREKTUR: Die überflüssige schließende Klammer "}" wurde an dieser Stelle entfernt.

    // Initiale LED Anzeige nach Setup / Verbindung (wenn nicht im Setup Mode)
    if (!setupMode) {
        // NEU: BigBrother hat eigenen LED-Status
        if (isBigBrotherMode) {
            pseudoDisplayMessage("Big Brother Mode", "Bereit", "Warte auf Karte...");
            setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B); // Türkis für BigBrother
        } else {
            // Bestehende Logik für Shelly-Reader
            // Im non-blocking Modus kann hier noch keine MQTT-Verbindung bestehen.
            // Die LED wird im loop() gesetzt. Hier nur eine Startanzeige.
            pseudoDisplayMessage("Bereit", "Warte auf NFC", "Verbinde...");
            setLEDStatus(255, 0, 0); // Startet Rot, da noch keine Verbindung besteht
        }
    } // Im Setup-Modus (AP) ist LED blau

    Serial.println("Setup abgeschlossen.");
}


// ENDE TEIL 2

void loop() {
    esp_task_wdt_reset(); // Watchdog füttern
    processSerialInput(); // Serielle Befehle immer verarbeiten

    if (setupMode) {
        // Setup-Modus Aktionen (z.B. LED blinken lassen)
        static unsigned long lastBlink = 0;
        static bool ledState = false;
        if (millis() - lastBlink > 500) {
            setLEDStatus(0, 0, ledState ? 255 : 0); // Blau blinkend
            ledState = !ledState;
            lastBlink = millis();
        }
    } else { // Normaler Betriebsmodus
        // ================== NEUE, NICHT-BLOCKIERENDE VERBINDUNGSLOGIK ==================
        if (WiFi.status() != WL_CONNECTED) {
            // --- Wir sind nicht mit dem WLAN verbunden, dies zuerst behandeln ---
            static unsigned long lastWifiAttempt = 0;
            knownOutputState = false; // Status ist ohne WLAN unbekannt
            waitingForSwitchResponse = false;
            
            // Alle 15 Sekunden einen neuen Verbindungsversuch starten
            if (millis() - lastWifiAttempt > 15000 || lastWifiAttempt == 0) {
                Serial.println("WLAN nicht verbunden! Versuche (erneut) zu verbinden...");
                pseudoDisplayMessage("WLAN Fehler!", "Verbinde...", storedSSID);
                // WiFi.begin() muss nicht immer wieder aufgerufen werden, es versucht es im Hintergrund weiter.
                // Einmal im setup() gestartet, genügt. Wir setzen hier nur den Timer zurück.
                lastWifiAttempt = millis();
            }
            
            // Zeigt den Verbindungsversuch an (z.B. gelb blinkend)
            setLEDStatus((millis() / 250) % 2 == 0 ? 255 : 0, (millis() / 250) % 2 == 0 ? 255 : 0, 0);

        } else {
            // --- WLAN IST VERBUNDEN ---
            
            // Dieser Block läuft nur EINMAL, wenn die Verbindung frisch hergestellt wurde
            static bool justConnected = true;
            if (justConnected) {
                macAddress = WiFi.macAddress();
                Serial.print("WLAN verbunden. IP: "); Serial.println(WiFi.localIP());
                pseudoDisplayMessage("WLAN OK", "IP: " + WiFi.localIP().toString(), "Verbinde MQTT");
                
                // MQTT Client konfigurieren
                int port = atoi(storedMQTTPort);
                if (port == 0) { port = 1883; } // Default Port
                client.setServer(storedMQTTServer, port);
                client.setCallback(mqttCallback);
                client.setBufferSize(MQTT_MAX_PACKET_SIZE);
                
                // OTA starten
                setupWiFiAndOTA();
                
                // Webserver starten, wenn aktiviert
                if (webInterfaceEnabled) {
                    server.begin();
                    Serial.println("Async Webserver gestartet.");
                }
                justConnected = false; // Verhindert, dass dieser Block erneut ausgeführt wird
                lastMQTTReconnectAttempt = 0; // Erzwingt einen sofortigen MQTT-Verbindungsversuch
            }

            // --- Ab hier laufen die regulären Aufgaben bei bestehender WLAN-Verbindung ---
            ArduinoOTA.handle(); // OTA muss kontinuierlich behandelt werden

            if (!client.connected()) {
                // Die reconnect() Funktion hat bereits einen internen Timer, ist also nicht-blockierend
                reconnect();
            } else {
                // MQTT ist verbunden, führe die Hauptlogik aus
                client.loop(); // MQTT-Nachrichten verarbeiten

                // ########## BEGINN DER ORIGINALEN LOOP-LOGIK ##########
                unsigned long currentMillisLoop = millis();

                if (newUserModeActive || oldUserModeActive) {
                    unsigned long startTime = newUserModeActive ? newUserModeStartTime : oldUserModeStartTime;
                    if (millis() - startTime > newUserModeDuration) {
                        if (newUserModeActive) { Serial.println("BEENDET: 'new_user' Modus durch Timeout."); } 
                        else { Serial.println("BEENDET: 'old_user' Modus durch Timeout."); }
                        pseudoDisplayMessage("Modus-Ende", "Timeout", "Normalbetrieb");
                        newUserModeActive = false;
                        oldUserModeActive = false;
                        if (isBigBrotherMode) { setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B); } 
                        else if (client.connected()) {
                            sendRequest();
                            waitingForSwitchResponse = true;
                            switchResponseTimeoutTime = millis() + switchResponseTimeoutDuration;
                            setLEDStatus(255, 255, 255);
                        } else { setLEDStatus(255, 0, 0); }
                    } else {
                        if ((millis() / 500) % 2 == 0) { setLEDStatus(128, 0, 128); } 
                        else { setLEDStatus(255, 255, 0); }
                    }
                }

                if (!isBigBrotherMode) {
                    if (currentMillisLoop - lastPeriodicSwitchRequestTime >= periodicSwitchRequestInterval) {
                        sendRequest();
                        lastPeriodicSwitchRequestTime = currentMillisLoop;
                        waitingForSwitchResponse = true;
                        switchResponseTimeoutTime = currentMillisLoop + switchResponseTimeoutDuration;
                        if (!knownOutputState) { setLEDStatus(255, 255, 255); }
                    }
                    if (waitingForSwitchResponse && (currentMillisLoop >= switchResponseTimeoutTime)) {
                        knownOutputState = false;
                        setLEDStatus(255, 255, 255);
                        pseudoDisplayMessage("Status?", "Timeout!", "Keine Antwort.");
                        waitingForSwitchResponse = false;
                        inInitialRequestPhase = false;
                    }
                }

                if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
                    String uid = "";
                    for (byte i = 0; i < mfrc522.uid.size; i++) {
                        uid += (mfrc522.uid.uidByte[i] < 0x10 ? "0" : "");
                        uid += String(mfrc522.uid.uidByte[i], HEX);
                    }
                    uid.toUpperCase();
                    mfrc522.PICC_HaltA();
                    mfrc522.PCD_StopCrypto1();

                    if (uid.equals(PURGE_CARD_UID)) {
                        pseudoDisplayMessage("PURGE CARD", "EEPROM Reset!", "Neustart...");
                        setLEDStatus(255, 0, 255);
                        beep(250); delay(50); beep(250); delay(50); beep(500);
                        purgeEEPROM();
                        delay(3000);
                        ESP.restart();
                        return;
                    } else {
                        if (uid == lastUID && (currentMillisLoop - lastScanTime < scanDebounceTime)) {
                            // Debounce-Logik
                        } else {
                            lastUID = uid;
                            lastScanTime = currentMillisLoop;
                            beep(100);
                            setLEDStatus(0, 0, 255);
                            pseudoDisplayMessage("NFC gelesen:", uid.substring(0, 10), "Verarbeite...");
                            sendNFCDataToBroker(uid);

                            if (!isBigBrotherMode) {
                                knownOutputState = false;
                                waitingForSwitchResponse = true;
                                switchResponseTimeoutTime = currentMillisLoop + switchResponseTimeoutDuration;
                                setLEDStatus(255, 255, 255);
                                pseudoDisplayMessage("NFC gelesen:", uid.substring(0, 10), "MQTT gesendet", "Warte...");
                                sendRequest();
                            } else {
                               pseudoDisplayMessage("NFC Scan:", uid.substring(0,10), "Gesendet...", "Warte Antwort");
                               delay(200);
                               setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B);
                            }
                        }
                    }
                }

                if (currentMillisLoop - lastKeepAliveTime >= 60000) {
                    sendKeepAlive();
                    lastKeepAliveTime = currentMillisLoop;
                }
                // ########## ENDE DER ORIGINALEN LOOP-LOGIK ##########
            }
        }
    }
    delay(20); // Minimales Delay für Stabilität
}


// ================================================================
// FUNKTIONEN (Implementierungen - angepasst)
// ================================================================

// --- EEPROM Funktionen (von Code 1) ---
void loadPreferences() {
    if (!EEPROM.begin(EEPROM_SIZE)) {
        Serial.println("FEHLER EEPROM Init!");
        pseudoDisplayMessage("EEPROM Fehler!", "Init fehlgeschl.");
        return;
    }
    EEPROM.readString(0).toCharArray(storedSSID, sizeof(storedSSID));
    EEPROM.readString(128).toCharArray(storedPassword, sizeof(storedPassword));
    EEPROM.readString(256).toCharArray(storedMQTTServer, sizeof(storedMQTTServer));
    EEPROM.readString(384).toCharArray(storedMQTTPort, sizeof(storedMQTTPort));
    EEPROM.readString(512).toCharArray(storedDST, sizeof(storedDST));
    EEPROM.readString(640).toCharArray(storedSRC, sizeof(storedSRC));
    EEPROM.readString(768).toCharArray(storedOTA_name, sizeof(storedOTA_name));
    EEPROM.readString(896).toCharArray(storedOTA_pass, sizeof(storedOTA_pass));
    byte enabledState = EEPROM.read(EEPROM_ADDR_WEB_ENABLED);
    // 0 bedeutet explizit deaktiviert. Jeder andere Wert (inkl. 1 oder initial 0xFF) bedeutet aktiviert.
    if (enabledState == 0) {
        webInterfaceEnabled = false;
    } else {
        webInterfaceEnabled = true;
    }
    EEPROM.end();
    Serial.println("EEPROM Daten geladen.");
    Serial.printf("  SSID: %s\n", storedSSID);
    Serial.printf("  MQTT Server: %s:%s\n", storedMQTTServer, storedMQTTPort);
    Serial.printf("  DST: %s, SRC: %s\n", storedDST, storedSRC);
    Serial.printf("  OTA Host: %s\n", storedOTA_name);
    Serial.printf("  Web Interface Enabled: %s\n", webInterfaceEnabled ? "Ja" : "Nein");
}

void savePreferences() {
    if (!EEPROM.begin(EEPROM_SIZE)) {
        Serial.println("FEHLER EEPROM Init zum Speichern!");
        pseudoDisplayMessage("EEPROM Fehler!", "Speichern fehlgeschl.");
        return;
    }
    Serial.println("Speichere EEPROM Einstellungen...");
    EEPROM.writeString(0, storedSSID);
    EEPROM.writeString(128, storedPassword);
    EEPROM.writeString(256, storedMQTTServer);
    EEPROM.writeString(384, storedMQTTPort);
    EEPROM.writeString(512, storedDST);
    EEPROM.writeString(640, storedSRC);
    EEPROM.writeString(768, storedOTA_name);
    EEPROM.writeString(896, storedOTA_pass);
    // Web Interface Status speichern (1=true, 0=false)
    EEPROM.write(EEPROM_ADDR_WEB_ENABLED, webInterfaceEnabled ? 1 : 0);
    Serial.printf("  Web Interface Enabled state saved: %s\n", webInterfaceEnabled ? "Ja" : "Nein");

    if (EEPROM.commit()) {
        Serial.println("EEPROM erfolgreich gespeichert.");
    } else {
        Serial.println("FEHLER beim Speichern ins EEPROM!");
        pseudoDisplayMessage("EEPROM Fehler!", "Commit fehlgeschl.");
    }
    EEPROM.end();
}

void sendPurgeNotificationToBroker() {
  // Prüfen, ob eine MQTT-Verbindung besteht.
  if (!client.connected()) {
    Serial.println("FEHLER: Kann Purge-Benachrichtigung nicht senden, MQTT nicht verbunden.");
    pseudoDisplayMessage("Purge Fehler", "MQTT nicht verb.");
    return; // Funktion abbrechen, wenn keine Verbindung besteht.
  }

  Serial.println("Sende Purge-Benachrichtigung an den MQTT-Broker...");
  pseudoDisplayMessage("Purge...", "Sende MQTT-Signal");

  // JSON-Dokument für die Nachricht erstellen.
  DynamicJsonDocument jsonDoc(512);
  buildBaseMqttJson(jsonDoc); // Fügt Standard-Infos wie src, device_ip, mac_address hinzu.

  // Die spezifische Methode für den Purge-Befehl definieren.
  jsonDoc["method"] = "purge_device_data";
  JsonObject params = jsonDoc["params"];
  params["message"] = "Device is about to be purged. Associated data should be deleted.";
  params["origin"] = "device_purge_command";

  // Sende-Topic definieren.
  char finalTopic[256];
  snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);

  // Nachricht serialisieren und senden.
  String output;
  serializeJson(jsonDoc, output);

  if (client.publish(finalTopic, output.c_str())) {
    Serial.println("Purge-Benachrichtigung erfolgreich gesendet.");
    sendWsMqttMessage("outgoing", finalTopic, output); // Auch an WebSocket senden
  } else {
    Serial.println("FEHLER beim Senden der Purge-Benachrichtigung!");
  }
}

void purgeEEPROM() {

    sendPurgeNotificationToBroker();
    delay(1000);
    
    
    if (!EEPROM.begin(EEPROM_SIZE)) {
        Serial.println("FEHLER EEPROM Init zum Löschen!");
        pseudoDisplayMessage("EEPROM Fehler!", "Löschen fehlgeschl.");
        return;
    }
    Serial.println("Lösche EEPROM...");
    for (int i = 0; i < EEPROM_SIZE; i++) {
        EEPROM.write(i, 0); // Alle Bytes auf 0 setzen
    }
    // Web Interface nach Purge wieder auf Standard (aktiviert=1) setzen
    EEPROM.write(EEPROM_ADDR_WEB_ENABLED, 1);

    if (EEPROM.commit()) {
        Serial.println("EEPROM erfolgreich gelöscht (Web Interface wieder aktiviert).");
    } else {
        Serial.println("FEHLER beim Löschen des EEPROMs!");
        pseudoDisplayMessage("EEPROM Fehler!", "Purge fehlgeschl.");
    }
    EEPROM.end();

    // RAM-Variablen auch leeren/zurücksetzen
    memset(storedSSID, 0, sizeof(storedSSID));
    memset(storedPassword, 0, sizeof(storedPassword));
    memset(storedMQTTServer, 0, sizeof(storedMQTTServer));
    memset(storedMQTTPort, 0, sizeof(storedMQTTPort));
    memset(storedDST, 0, sizeof(storedDST));
    memset(storedSRC, 0, sizeof(storedSRC));
    memset(storedOTA_name, 0, sizeof(storedOTA_name));
    memset(storedOTA_pass, 0, sizeof(storedOTA_pass));
    webInterfaceEnabled = true; // RAM-Variable auch zurücksetzen
}

// Ersatz für displayMessage - gibt nur auf Serial aus
void pseudoDisplayMessage(String line1, String line2, String line3, String line4, int size, bool clear) {
    // 'size' und 'clear' sind hier irrelevant
    Serial.println("[Display Simulation] L1: " + line1 + " | L2: " + line2 + " | L3: " + line3 + " | L4: " + line4);
}

// Angepasst für RGB Pins mit LEDC (Alternative)
void setLEDStatus(byte r, byte g, byte b) {
    ledcWrite(LEDC_CHANNEL_RED, r);
    ledcWrite(LEDC_CHANNEL_GREEN, g);
    ledcWrite(LEDC_CHANNEL_BLUE, b);
}


// Angepasst für PWM Buzzer (Alternative)
void beep(int durationMs) {
    ledcWrite(LEDC_CHANNEL_BUZZER, 128);
    delay(durationMs);
    ledcWrite(LEDC_CHANNEL_BUZZER, 0);
}

// --- WiFi Setup & AP Mode (von Code 1, aber server.begin() in startAccessPoint) ---
void setup_wifi() {
    Serial.print("Verbinde mit WLAN: "); Serial.println(storedSSID);
    WiFi.mode(WIFI_STA); // Station Mode
    WiFi.begin(storedSSID, storedPassword);

    unsigned long startTime = millis();
    while (WiFi.status() != WL_CONNECTED) {
        // Gelb blinkend während Verbindungsaufbau
        setLEDStatus(255, 255, 0); delay(250);
        setLEDStatus(0, 0, 0); delay(250);

        Serial.print(".");
        if (millis() - startTime > 20000) { // 20 Sekunden Timeout
            Serial.println("\nWLAN Verbindungstimeout!");
            return; // Exit, wird in setup() behandelt
        }
        esp_task_wdt_reset(); // Watchdog füttern während Warten
    }

    Serial.println("\nWLAN verbunden!");
    setLEDStatus(0, 255, 0); // Kurz grün für Erfolg
    delay(500); // Macht Grün sichtbar
}

// Startet Access Point und den Webserver für den Setup Modus
void startAccessPoint() {
    
    char setup_ssid[32];
    int random_suffix = random(10000, 99999); // 5-stellige Zufallszahl
    snprintf(setup_ssid, sizeof(setup_ssid), "Magister_Reader_WLAN_%d", random_suffix);
    const char* setup_password = "Magister123456";

    Serial.print("Starte Access Point '");
    Serial.print(setup_ssid);
    Serial.println("'...");

    WiFi.softAP(setup_ssid, setup_password); // AP mit neuen, dynamischen Daten starten
    delay(100); // Kurze Pause nach AP Start
    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP Adresse: "); Serial.println(IP);
    
    // Display-Ausgabe mit der neuen, zufälligen SSID
    //pseudoDisplayMessage("Setup Modus", "AP: " + String(setup_ssid), "IP: " + IP.toString(), "Pass: Magister123456");

    // Handler für /setup im AP Modus (JSON basiert)
    server.on("/setup", HTTP_POST, [](AsyncWebServerRequest *request){
        if (!setupMode) { // Sollte hier immer true sein
            request->send(403, "text/plain", "Forbidden - Not in setup mode");
            return;
        }
        // Prüfen, ob der Body als 'plain' gesendet wurde
        if (request->hasParam("plain", true)) {
            String plainBody = request->getParam("plain", true)->value();
            Serial.println("Empfangener /setup Body (plain): " + plainBody);
            DynamicJsonDocument jsonDoc(1024); // Ausreichend Platz für JSON
            DeserializationError error = deserializeJson(jsonDoc, plainBody);

            if (error) {
                Serial.print("JSON Fehler (/setup): "); Serial.println(error.c_str());
                request->send(400, "application/json", "{\"message\":\"Invalid JSON\"}");
                return;
            }

            // JSON-Felder extrahieren (mit Default-Werten '')
            const char* ssid = jsonDoc["ssid"] | "";
            const char* password = jsonDoc["password"] | "";
            const char* mqttServer = jsonDoc["mqtt_server"] | "";
            const char* mqttPort = jsonDoc["mqtt_port"] | "";
            const char* dst = jsonDoc["dst"] | "";
            const char* src = jsonDoc["src"] | "";
            const char* ota_name = jsonDoc["ota_name"] | "";
            const char* ota_pass = jsonDoc["ota_pass"] | "";

            // Web Interface Status aus JSON lesen (Default: true im Setup)
            bool requestedWebEnabled = true;
            JsonVariant webEnabledVariant = jsonDoc["web_interface_enabled"];
            if (webEnabledVariant.is<bool>()) {
                requestedWebEnabled = webEnabledVariant.as<bool>();
                Serial.printf("Web Interface Status aus JSON gelesen: %s\n", requestedWebEnabled ? "Aktiviert" : "Deaktiviert");
            } else {
                Serial.println("Kein 'web_interface_enabled' im JSON gefunden, Standard: Aktiviert.");
            }

            // Validierung der Pflichtfelder
            if (strlen(ssid) == 0 || strlen(mqttServer) == 0 || strlen(mqttPort) == 0 || strlen(dst) == 0 || strlen(src) == 0 || strlen(ota_name) == 0) {
                Serial.println("Fehlende essentielle Parameter im JSON (/setup).");
                request->send(400, "application/json", "{\"message\":\"Fehlende essentielle Parameter (ssid, mqtt_server, mqtt_port, dst, src, ota_name benötigt)\"}");
                return;
            }

            // Werte in globale Variablen kopieren
            strncpy(storedSSID, ssid, sizeof(storedSSID) - 1); storedSSID[sizeof(storedSSID)-1] = '\0';
            strncpy(storedPassword, password, sizeof(storedPassword) - 1); storedPassword[sizeof(storedPassword)-1] = '\0';
            strncpy(storedMQTTServer, mqttServer, sizeof(storedMQTTServer) - 1); storedMQTTServer[sizeof(storedMQTTServer)-1] = '\0';
            strncpy(storedMQTTPort, mqttPort, sizeof(storedMQTTPort) - 1); storedMQTTPort[sizeof(storedMQTTPort)-1] = '\0';
            strncpy(storedDST, dst, sizeof(storedDST) - 1); storedDST[sizeof(storedDST)-1] = '\0';
            strncpy(storedSRC, src, sizeof(storedSRC) - 1); storedSRC[sizeof(storedSRC)-1] = '\0';
            strncpy(storedOTA_name, ota_name, sizeof(storedOTA_name) - 1); storedOTA_name[sizeof(storedOTA_name)-1] = '\0';
            strncpy(storedOTA_pass, ota_pass, sizeof(storedOTA_pass) - 1); storedOTA_pass[sizeof(storedOTA_pass)-1] = '\0';
            webInterfaceEnabled = requestedWebEnabled; // Globale Variable setzen

            savePreferences(); // Alles speichern

            // Erfolgsantwort senden
            AsyncWebServerResponse *response = request->beginResponse(200, "application/json", "{\"message\":\"Einstellungen gespeichert. Neustart...\"}");
            request->send(response);

            Serial.println("Einstellungen über /setup JSON erhalten (Async). Neustart in 3 Sek.");
            pseudoDisplayMessage("Setup OK", "JSON erhalten", "Gespeichert.", "Neustart...");
            delay(3000);
            ESP.restart(); // Neustart auslösen

        } else {
            Serial.println("Ungültige Anfrage an /setup (kein 'plain' body gefunden).");
            request->send(400, "application/json", "{\"message\":\"Ungueltige Anfrage ('plain' body fehlt)\"}");
        }
    }); // Ende des Lambda-Handlers für /setup

    Serial.println("Access Point und /setup Endpunkt bereit.");

    // WICHTIG: Server im AP-Modus starten!
    server.begin();
    Serial.println("Async Webserver im AP-Modus gestartet.");
} // Ende startAccessPoint


// --- MQTT Funktionen (von Code 1, angepasst) ---
void reconnect() {
    const long reconnectInterval = 15000;
    if (millis() - lastMQTTReconnectAttempt < reconnectInterval && lastMQTTReconnectAttempt != 0) { // lastMQTTReconnectAttempt != 0 für den ersten Versuch
        return;
    }
    lastMQTTReconnectAttempt = millis();

    if (client.connected()) {
        return;
    }

    Serial.print("Versuche MQTT Verbindung zu '"); Serial.print(storedMQTTServer); Serial.println("' ...");
    pseudoDisplayMessage("Verbinde MQTT", storedMQTTServer, "", String(storedSRC).substring(0,10));
    setLEDStatus(255, 165, 0); // Orange während Verbindungsversuch

    if (client.connect(storedSRC)) {
        Serial.println("MQTT verbunden!");
        char subscribeTopic[256];
        snprintf(subscribeTopic, sizeof(subscribeTopic), "%s/#", storedDST);
        if (client.subscribe(subscribeTopic)) {
            Serial.print("Abonniert: "); Serial.println(subscribeTopic);
        } else { /* ... Fehlerbehandlung ... */ }

        sendDeviceIP();
        sendVersionInfo();
        lastKeepAliveTime = millis();

        // GEÄNDERT: LED Status nach Reconnect
        if (isBigBrotherMode) {
            setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B);
            pseudoDisplayMessage("MQTT OK", "BigBrother Mode", "Bereit");
        } else {
            if (!knownOutputState) {
                Serial.println("MQTT verbunden, Status unbekannt. Fordere initial an.");
                sendRequest();
                lastPeriodicSwitchRequestTime = millis();
                setLEDStatus(255, 255, 255); // Weiß: Warte auf Status
                pseudoDisplayMessage("MQTT OK", "Status?", "Frage an...");
                waitingForSwitchResponse = true;
                switchResponseTimeoutTime = millis() + switchResponseTimeoutDuration;
                inInitialRequestPhase = true; // << NEU: Flag hier setzen
            } else {
                // Status ist bereits bekannt (z.B. nach schnellem Reconnect)
                setLEDStatus(currentOutput ? 0 : 255, currentOutput ? 255 : 0, 0);
                pseudoDisplayMessage("MQTT OK", "Status bekannt:", currentOutput ? "GRUEN" : "ROT");
                waitingForSwitchResponse = false;
                inInitialRequestPhase = false; // << NEU: Sicherstellen, dass es false ist, wenn Status bekannt
            }
        }
    } else {
        Serial.print("MQTT Verbindung fehlgeschlagen, rc="); /* ... Fehlerdetails ... */
        String errorMsg = "MQTT Fehler: "; /* ... Fehlerdetails ... */
        Serial.println(" - " + errorMsg);
        pseudoDisplayMessage("MQTT Fehler", errorMsg, "Naechster Versuch", "");
        // LED-Status wird im Loop behandelt, wenn nicht verbunden
        knownOutputState = false; // Status ist definitiv unbekannt
        waitingForSwitchResponse = false;
        inInitialRequestPhase = false; // << NEU: Bei Verbindungsfehler auch zurücksetzen
    }
}

// Baut Basis-JSON für MQTT Nachrichten
void buildBaseMqttJson(JsonDocument& doc) {
    doc["src"] = storedSRC;
    // Optional: Basis-DST-Topic zur Info hinzufügen
    // doc["dst_topic_base"] = storedDST;

    // Immer IP und MAC hinzufügen (wenn verfügbar)
    JsonObject params = doc.createNestedObject("params");
    if (WiFi.status() == WL_CONNECTED) {
        params["device_ip"] = WiFi.localIP().toString();
    } else {
        params["device_ip"] = "N/A";
    }
    // Sicherstellen, dass macAddress gefüllt ist
    if (macAddress.length() == 0) macAddress = WiFi.macAddress();
    params["mac_address"] = macAddress;
}

// Sendet gelesene NFC UID an den Broker
void sendNFCDataToBroker(String uid) {
    if (!client.connected()) {
        Serial.println("Kann NFC Daten nicht senden, MQTT nicht verbunden.");
        pseudoDisplayMessage("NFC Fehler", uid.substring(0, 10), "MQTT nicht verb."); // Gekürzte UID
        setLEDStatus(255, 0, 0); // Rot
        lastMQTTReconnectAttempt = 0; // Erlaube sofortigen Reconnect-Versuch
        reconnect();
        return;
    }

    DynamicJsonDocument jsonDoc(512);
    buildBaseMqttJson(jsonDoc);

    // === ANFANG DER Big_Brother ÄNDERUNG ===
    if (isBigBrotherMode) {
        jsonDoc["method"] = "big_brother_scan";
        Serial.println("BigBrother Modus: Sende 'big_brother_scan'.");
    } else {
      // Bestehende Logik für Shelly-Reader
      if (newUserModeActive) {
          // Im "new_user"-Modus wird die Methode zu "new_user_card"
          Serial.println("Sende NFC-Daten im 'new_user' Modus.");
          jsonDoc["method"] = "new_user_card";
          
          // WICHTIG: Modus nach dem Senden deaktivieren
          newUserModeActive = false; 
          Serial.println("BEENDET: 'new_user' Modus durch Karten-Scan.");
          pseudoDisplayMessage("Benutzer Erfasst", uid.substring(0,10), "Normalbetrieb...");

      } else if (oldUserModeActive) { // NEU
          // Im "old_user"-Modus wird die Methode zu "old_user_card"
          Serial.println("Sende NFC-Daten im 'old_user' Modus.");
          jsonDoc["method"] = "old_user_card";
          
          // WICHTIG: Modus nach dem Senden deaktivieren
          oldUserModeActive = false; 
          Serial.println("BEENDET: 'old_user' Modus durch Karten-Scan.");
          pseudoDisplayMessage("Benutzer Update", uid.substring(0,10), "Normalbetrieb...");

      } else {
          // Im Normalbetrieb ist die Methode "switch" oder "off"
          if (knownOutputState && currentOutput) {
              jsonDoc["method"] = "off";
          } else {
              jsonDoc["method"] = "on";
          }
      }
    }
    // === ENDE DER Big_Brother ÄNDERUNG ===

    // NFC UID zu params hinzufügen. Der Parameter-Name ist jetzt für beide Fälle gleich.
    JsonObject params = jsonDoc["params"];
    params["nfcid_id"] = uid;
    params["origin"] = "nfc_scan";

    // Topic bauen: dst/src
    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);

    // JSON serialisieren
    String output;
    size_t len = serializeJson(jsonDoc, output);

    Serial.print("Sende MQTT an '"); Serial.print(finalTopic);
    Serial.print("' ("); Serial.print(len); Serial.print(" Bytes): ");
    Serial.println(output);

    // Nachricht publizieren
    if (!client.publish(finalTopic, output.c_str())) {
        Serial.println("FEHLER beim Senden der MQTT Nachricht!");
        pseudoDisplayMessage("MQTT Fehler", "Senden fehlgeschl.", String(finalTopic).substring(0,10)); // Gekürztes Topic
        setLEDStatus(255, 0, 0); // Rot
        // Trigger reconnect attempt if connection was the issue
        if (!client.connected()) {
            lastMQTTReconnectAttempt = 0; // Erlaube sofortigen Reconnect
            reconnect();
        }
    } else {
        Serial.println("MQTT Nachricht erfolgreich gesendet.");
        // An WebSocket senden
        sendWsMqttMessage("outgoing", finalTopic, output);
    }
}

// Sendet Keep-Alive Nachricht
void sendKeepAlive() {
    if (!client.connected()) return;
    DynamicJsonDocument jsonDoc(300); // Kleinere Größe sollte reichen
    buildBaseMqttJson(jsonDoc);
    jsonDoc["method"] = "keep_alive";
    JsonObject params = jsonDoc["params"];
    params["origin"] = "system_keepalive";

    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
    String output;
    serializeJson(jsonDoc, output);

    Serial.print("Sende Keep-Alive an '"); Serial.print(finalTopic); Serial.println("'");
    // Publizieren und an WS senden
    if (client.publish(finalTopic, output.c_str())) {
        sendWsMqttMessage("outgoing", finalTopic, output); // An WebSocket senden
    } else {
        Serial.println("FEHLER beim Senden des Keep-Alive!");
        // Optional: Fehler an WS senden
        // sendWsMqttMessage("error", finalTopic, "Failed to publish keep-alive");
    }
}

// Sendet Status-Anfrage (request_switch)
void sendRequest() {
    if (!client.connected()) return;
    DynamicJsonDocument jsonDoc(300);
    buildBaseMqttJson(jsonDoc);
    jsonDoc["method"] = "request_switch"; // Methode wie in Code 1
    JsonObject params = jsonDoc["params"];
    params["origin"] = "system_request";

    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
    String output;
    serializeJson(jsonDoc, output);

    Serial.print("Sende Status-Anfrage an '"); Serial.print(finalTopic); Serial.println("'");
    // Publizieren und an WS senden
    if (client.publish(finalTopic, output.c_str())) {
        sendWsMqttMessage("outgoing", finalTopic, output); // An WebSocket senden
    } else {
        Serial.println("FEHLER beim Senden der Status-Anfrage!");
    }
}

// Sendet Geräte-IP und MAC nach Verbindung
void sendDeviceIP() {
    if (!client.connected()) return;
    DynamicJsonDocument jsonDoc(300);
    buildBaseMqttJson(jsonDoc); // Enthält bereits IP und MAC
    jsonDoc["method"] = "device_ip";
    JsonObject params = jsonDoc["params"];
    params["origin"] = "system_startup";

    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
    String output;
    serializeJson(jsonDoc, output);

    Serial.print("Sende Geräte-IP an '"); Serial.print(finalTopic); Serial.println("'");
    // Publizieren und an WS senden
    if (client.publish(finalTopic, output.c_str())) {
        sendWsMqttMessage("outgoing", finalTopic, output); // An WebSocket senden
    } else {
        Serial.println("FEHLER beim Senden der Geräte-IP!");
    }
}

// NEU: Sendet die Versionsnummer und IP-Adresse nach dem Verbinden
void sendVersionInfo() {
  if (!client.connected()) return; // Nur senden, wenn verbunden

  //const char* version = "alpha_v25"; // Ihre aktuelle Versionsnummer

  DynamicJsonDocument jsonDoc(300);
  buildBaseMqttJson(jsonDoc); // Fügt Standard-Infos wie src, device_ip, mac hinzu
  jsonDoc["method"] = "version_info";
  
  JsonObject params = jsonDoc["params"];
  params["version"] = version;
  // Die IP-Adresse wird bereits von buildBaseMqttJson() hinzugefügt

  char finalTopic[256];
  snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
  String output;
  serializeJson(jsonDoc, output);

  Serial.print("Sende Versions-Info an '"); Serial.print(finalTopic); Serial.println("'");
  
  // Nachricht publizieren und an WebSocket senden
  if (client.publish(finalTopic, output.c_str())) {
    sendWsMqttMessage("outgoing", finalTopic, output);
    Serial.println("Versions-Info erfolgreich gesendet.");
  } else {
    Serial.println("FEHLER beim Senden der Versions-Info!");
  }
}

// Callback für eingehende MQTT Nachrichten
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    Serial.print("MQTT Nachricht empfangen ["); Serial.print(topic); Serial.print("]: ");
    String payloadStr; payloadStr.reserve(length + 1); // Speicher reservieren
    for (unsigned int i = 0; i < length; i++) {
        payloadStr += (char)payload[i];
    }
    Serial.println(payloadStr);

    // Empfangene Nachricht an WebSocket senden
    sendWsMqttMessage("incoming", topic, payloadStr);


      // Diese Prüfung erfolgt VOR dem JSON-Parsing.
    if (payloadStr.equalsIgnoreCase("ping")) {
      Serial.println("Ping-Anfrage empfangen. Sende Pong...");
  
      // Antwort-Topic definieren (das zentrale DST-Topic)
      char responseTopic[256];
      snprintf(responseTopic, sizeof(responseTopic), "%s", storedDST);
      
      // Einfache "pong"-Nachricht mit eigener SRC-ID erstellen
      String pongPayload = "pong"; // Wie gewünscht, einfach nur "pong"
      
      // Nachricht senden
      if (client.publish(responseTopic, pongPayload.c_str())) {
        Serial.println("Pong-Antwort erfolgreich gesendet.");
        sendWsMqttMessage("outgoing", responseTopic, pongPayload); // Auch im Web-Monitor anzeigen
      } else {
        Serial.println("FEHLER beim Senden der Pong-Antwort!");
      }
      
      // WICHTIG: Funktion hier beenden, um nicht fälschlicherweise JSON zu parsen.
      return; 
    }

    // JSON parsen
    DynamicJsonDocument jsonDoc(1024); // Größe anpassen falls nötig
    DeserializationError error = deserializeJson(jsonDoc, payloadStr);

    if (error) {
        Serial.print("JSON Fehler beim Parsen: "); Serial.println(error.c_str());
        pseudoDisplayMessage("MQTT Fehler", "Ungueltiges JSON", String(topic).substring(0,10));
        // Bei JSON Fehler wird der Status nicht als bekannt gewertet.
        // waitingForSwitchResponse bleibt ggf. true und führt zum Timeout in loop().
        // Optional: setLEDStatus(255, 165, 0); // Orange bei Parse-Fehler
        return;
    }

    // --- Befehle und Methoden verarbeiten ---
    JsonVariant methodVariant = jsonDoc["method"]; // Erneut holen für Klarheit
    JsonVariant outputVariant = jsonDoc["output"]; 
    bool methodProcessedLocal = false; // Lokales Flag für diese Callback-Instanz
    char responseTopic[256];      // Topic für Antworten definieren
    // Antwort immer an das *alte* Topic/SRC senden, falls sich SRC ändert!
    snprintf(responseTopic, sizeof(responseTopic), "%s", storedDST);
    String responsePayloadStr = ""; // Für Antworten und WS Logging

     // START DER  LOGIKSTRUKTUR
    if (isBigBrotherMode) {
        // ========== BIG BROTHER MODUS LOGIK ==========
        if (methodVariant.is<const char*>()) {
            String method = methodVariant.as<const char*>();
            Serial.print("BigBrother - Empfangene Methode: "); Serial.println(method);

            if (method.equalsIgnoreCase("user_sign_in")) {
                methodProcessedLocal = true;
                Serial.println("BigBrother: 'user_sign_in' empfangen.");
                pseudoDisplayMessage("Anmeldung", "Erfolgreich", "OK");
                setLEDStatus(0, 255, 0); // Grün
                
                // Spielt die Anmelde-Melodie
                playMelody(melody_signIn, tempo_signIn, sizeof(melody_signIn) / sizeof(int));
                
                delay(500); // Kurze Pause, damit man die grüne LED sieht
                setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B);

            } else if (method.equalsIgnoreCase("user_sign_ff")) {
                methodProcessedLocal = true;
                Serial.println("BigBrother: 'user_sign_ff' (Abmeldung) empfangen.");
                pseudoDisplayMessage("Abmeldung", "Erfolgreich", "OK");
                setLEDStatus(255, 165, 0); // Orange

                // Spielt die Abmelde-Melodie
                playMelody(melody_signOut, tempo_signOut, sizeof(melody_signOut) / sizeof(int));
                
                delay(500);
                setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B);

            } else if (method.equalsIgnoreCase("unknow_user")) {
                methodProcessedLocal = true;
                Serial.println("BigBrother: 'unknow_user' empfangen.");
                pseudoDisplayMessage("Fehler", "Unbekannte Karte!");

                // Spielt die Warn-Melodie
                playMelody(melody_warning, tempo_warning, sizeof(melody_warning) / sizeof(int));

                // Visuelles Feedback: Weiß-rotes Blinken
                for (int i=0; i<3; i++) {
                  setLEDStatus(255, 255, 255); // Weiß
                  delay(150);
                  setLEDStatus(255, 0, 0); // Rot
                  delay(150);
                }
                setLEDStatus(TURQUOISE_R, TURQUOISE_G, TURQUOISE_B);
            }
        }
    } else {

    // Prüfen ob "method" existiert und ein String ist
    if (methodVariant.is<const char*>()) {
        String method = methodVariant.as<const char*>();
        Serial.print("Empfangene Methode: "); Serial.println(method);

        // --- Purge Command ---
        if (method.equalsIgnoreCase("purge")) {
            methodProcessedLocal = true;
            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>() && paramsVariant.as<JsonObject>().containsKey("reader_src")) {
                JsonVariant readerSrcVariant = paramsVariant.as<JsonObject>()["reader_src"];
                if (readerSrcVariant.is<const char*>()) {
                    String targetSrc = readerSrcVariant.as<const char*>();
                    if (targetSrc.equalsIgnoreCase(storedSRC)) {
                        Serial.println("Purge-Befehl via MQTT erhalten. Lösche EEPROM und starte neu...");
                        pseudoDisplayMessage("EEPROM Reset", "via MQTT", "Neustart...");
                        responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Purging EEPROM and restarting...\"}";
                        if (client.publish(responseTopic, responsePayloadStr.c_str())) {
                            sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr);
                        }
                        beep(500);
                        purgeEEPROM();
                        delay(1000);
                        ESP.restart();
                        return;
                    } else {
                        responsePayloadStr = "{\"status\":\"error\", \"message\":\"Purge ignored, wrong reader_src.\"}";
                        Serial.println(responsePayloadStr);
                    }
                } else {
                    responsePayloadStr = "{\"status\":\"error\", \"message\":\"Purge ignored, reader_src not a string.\"}";
                    Serial.println(responsePayloadStr);
                }
            } else {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"Purge ignored, params or reader_src missing.\"}";
                Serial.println(responsePayloadStr);
            }
            // Sende Fehlerantwort, wenn Purge nicht erfolgreich war (und nicht schon returnt wurde)
            if (!responsePayloadStr.isEmpty()) { // Prüfen, ob responsePayloadStr gesetzt wurde (impliziert Fehler oben)
                 if (client.publish(responseTopic, responsePayloadStr.c_str())) {
                     sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr);
                 }
            }
        } // Ende Purge

        // --- configure_new_shelly Command (NEU) ---
        else if (method.equalsIgnoreCase("configure_new_shelly")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'configure_new_shelly' via MQTT empfangen.");
            pseudoDisplayMessage("MQTT Befehl", "Config Shelly...", "Starte Prozess");

            if (setupMode) {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"Master reader is in setup mode, cannot configure new shelly.\"}";
                Serial.println(responsePayloadStr);
                if (client.connected() && client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
                return; // Exit callback
            }

            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>()) {
                JsonObject shellyParams = paramsVariant.as<JsonObject>();
                bool provisioningSuccess = handleShellyProvisioning(shellyParams); // Dies ist eine blockierende Funktion

                // Antwort senden, nachdem der Reader wieder mit seinem MQTT verbunden ist
                if (client.connected()) {
                    DynamicJsonDocument provisionResponseJson(512);
                    buildBaseMqttJson(provisionResponseJson); // src, device_ip, mac_address des Readers
                    provisionResponseJson["method_processed"] = "configure_new_shelly_result";
                    JsonObject resultParams = provisionResponseJson.createNestedObject("params");
                    resultParams["shelly_ap_ssid_attempted"] = shellyParams["shelly_ap_ssid"] | "N/A"; // Echo
                    resultParams["provisioning_successful"] = provisioningSuccess;
                    resultParams["message"] = provisioningSuccess ? "Shelly provisioning process completed successfully." : "Shelly provisioning process failed or completed with errors. Check ESP32 Reader logs.";
                    
                    String finalResponsePayload;
                    serializeJson(provisionResponseJson, finalResponsePayload);
                    if (client.publish(responseTopic, finalResponsePayload.c_str())) {
                        sendWsMqttMessage("outgoing", responseTopic, finalResponsePayload);
                        Serial.println("Antwort über Shelly Provisionierungsversuch gesendet.");
                    } else {
                        Serial.println("FEHLER beim Senden der Antwort über Shelly Provisionierungsversuch!");
                    }
                } else {
                    Serial.println("Master Reader nicht mit MQTT verbunden nach Shelly Provisionierungsversuch. Keine Ergebnis-MQTT gesendet.");
                }
            } else {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"'params' object missing or invalid for configure_new_shelly.\"}";
                Serial.println(responsePayloadStr);
                if (client.connected() && client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
            }
        } // Ende configure_new_shelly

        // --- Help Command ---
        else if (method.equalsIgnoreCase("help")) {
            methodProcessedLocal = true;
            Serial.println("Help-Anfrage empfangen. Sende Hilfe via MQTT...");
            pseudoDisplayMessage("MQTT Info", "Sende Hilfe...", "", String(topic).substring(0,10));
            String helpMsg = "Verfuegbare MQTT/Serial Befehle:\n";
            helpMsg += "- purge: Loescht EEPROM & Neustart (Web wird aktiviert!) (MQTT: params.reader_src={ID})\n";
            helpMsg += "- enable_web: Aktiviert Web Interface (Neustart nötig!) (MQTT: params.reader_src={ID})\n";
            helpMsg += "- disable_web: Deaktiviert Web Interface (MQTT: params.reader_src={ID})\n";
            helpMsg += "- configure: Sendet neue Konfiguration (Neustart!) (MQTT: params.{reader_src, ssid, password, ...})\n";
            helpMsg += "- help: Zeigt diese Hilfe\n";
            helpMsg += "- request: Fragt Status via MQTT an\n"; // alias für request_switch
            helpMsg += "- heap_check: Sendet Speicherinfo via MQTT\n";
            helpMsg += "- status: Sendet Verbindungsstatus via MQTT\n"; // alias für status_report
            helpMsg += "- reboot: Startet Reader neu (MQTT: params.reader_src={ID})\n";
            helpMsg += "- nfc: Simuliert NFC Scan (MQTT: params.nfc_data={UID})\n"; // oder nfcid_id
            helpMsg += "--- Nur Serial Befehle ---\n";
            helpMsg += "- set_eprom: Startet EEPROM Setup";

            if (client.publish(responseTopic, helpMsg.c_str(), false)) { // Help nicht retained
                Serial.println("Hilfe erfolgreich via MQTT gesendet.");
                sendWsMqttMessage("outgoing", responseTopic, helpMsg);
            } else {
                Serial.println("FEHLER beim Senden der Hilfe via MQTT!");
            }
        } // Ende Help

        // --- enable_web Command ---
        else if (method.equalsIgnoreCase("enable_web")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'enable_web' via MQTT empfangen.");
            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>() && paramsVariant.as<JsonObject>().containsKey("reader_src")) {
                JsonVariant readerSrcVariant = paramsVariant.as<JsonObject>()["reader_src"];
                if (readerSrcVariant.is<const char*>()) {
                    String targetSrc = readerSrcVariant.as<const char*>();
                    if (targetSrc.equalsIgnoreCase(storedSRC)) {
                        if (webInterfaceEnabled) {
                            responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Web interface was already enabled.\"}";
                            Serial.println(responsePayloadStr);
                            pseudoDisplayMessage("MQTT Info", "Web Interface", "war schon AN");
                        } else {
                            Serial.println("Aktiviere Web Interface und speichere EEPROM...");
                            webInterfaceEnabled = true;
                            savePreferences();
                            pseudoDisplayMessage("MQTT Befehl", "Web Interface", "Aktiviert", "Neustart nötig!");
                            responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Web interface enabled. Restart device for changes to take effect.\"}";
                            Serial.println("Web Interface aktiviert. Neustart erforderlich.");
                        }
                    } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"enable_web ignored, wrong reader_src.\"}"; Serial.println(responsePayloadStr); }
                } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"enable_web ignored, reader_src not a string.\"}"; Serial.println(responsePayloadStr); }
            } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"enable_web ignored, params or reader_src missing.\"}"; Serial.println(responsePayloadStr); }
            if (!responsePayloadStr.isEmpty()) { if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); } }
        } // Ende enable_web

        // --- disable_web Command ---
        else if (method.equalsIgnoreCase("disable_web")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'disable_web' via MQTT empfangen.");
            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>() && paramsVariant.as<JsonObject>().containsKey("reader_src")) {
                JsonVariant readerSrcVariant = paramsVariant.as<JsonObject>()["reader_src"];
                if (readerSrcVariant.is<const char*>()) {
                    String targetSrc = readerSrcVariant.as<const char*>();
                    if (targetSrc.equalsIgnoreCase(storedSRC)) {
                        if (!webInterfaceEnabled) {
                            responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Web interface was already disabled.\"}";
                            Serial.println(responsePayloadStr);
                            pseudoDisplayMessage("MQTT Info", "Web Interface", "war schon AUS");
                        } else {
                            Serial.println("Deaktiviere Web Interface und speichere EEPROM...");
                            webInterfaceEnabled = false;
                            savePreferences();
                            pseudoDisplayMessage("MQTT Befehl", "Web Interface", "Deaktiviert!");
                            responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Web interface disabled. Access will be blocked.\"}";
                            Serial.println("Web Interface deaktiviert.");
                        }
                    } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"disable_web ignored, wrong reader_src.\"}"; Serial.println(responsePayloadStr); }
                } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"disable_web ignored, reader_src not a string.\"}"; Serial.println(responsePayloadStr); }
            } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"disable_web ignored, params or reader_src missing.\"}"; Serial.println(responsePayloadStr); }
            if (!responsePayloadStr.isEmpty()) { if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); } }
        } // Ende disable_web

        // --- configure Command ---
        else if (method.equalsIgnoreCase("configure")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'configure' via MQTT empfangen.");
            JsonVariant paramsVariant = jsonDoc["params"];
            if (!paramsVariant.is<JsonObject>() || !paramsVariant.as<JsonObject>().containsKey("reader_src")) {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"Configure ignored, params or reader_src missing.\"}"; Serial.println(responsePayloadStr);
            } else {
                JsonVariant readerSrcVariant = paramsVariant.as<JsonObject>()["reader_src"];
                if (!readerSrcVariant.is<const char*>()) { responsePayloadStr = "{\"status\":\"error\", \"message\":\"Configure ignored, reader_src not a string.\"}"; Serial.println(responsePayloadStr); }
                else {
                    String targetSrc = readerSrcVariant.as<const char*>();
                    if (!targetSrc.equalsIgnoreCase(storedSRC)) { responsePayloadStr = "{\"status\":\"error\", \"message\":\"Configure ignored, wrong reader_src.\"}"; Serial.println(responsePayloadStr); }
                    else {
                        JsonObject params = paramsVariant.as<JsonObject>();
                        JsonVariant v_ssid = params["ssid"]; JsonVariant v_password = params["password"];
                        JsonVariant v_mqtt_server = params["mqtt_server"]; JsonVariant v_mqtt_port = params["mqtt_port"];
                        JsonVariant v_dst = params["dst"]; JsonVariant v_src = params["src"]; // Erlaubt auch Änderung der eigenen SRC ID
                        JsonVariant v_ota_name = params["ota_name"]; JsonVariant v_ota_pass = params["ota_pass"];
                        JsonVariant v_web_enabled = params["web_interface_enabled"];

                        if (v_ssid.isNull() || !v_ssid.is<const char*>() ||
                            v_mqtt_server.isNull() || !v_mqtt_server.is<const char*>() ||
                            v_mqtt_port.isNull() || !v_mqtt_port.is<const char*>() || // Port als String erwartet
                            v_dst.isNull() || !v_dst.is<const char*>() ||
                            v_src.isNull() || !v_src.is<const char*>() || // SRC ID ist jetzt auch Pflicht hier
                            v_ota_name.isNull() || !v_ota_name.is<const char*>())
                        {
                            responsePayloadStr = "{\"status\":\"error\", \"message\":\"Configure failed, missing or invalid essential parameters (ssid, mqtt_server, mqtt_port, dst, src, ota_name)\"}";
                            Serial.println(responsePayloadStr);
                        } else {
                            Serial.println("Konfigurationsdaten via MQTT empfangen. Aktualisiere Einstellungen...");
                            strncpy(storedSSID, v_ssid.as<const char*>(), sizeof(storedSSID) - 1); storedSSID[sizeof(storedSSID)-1] = '\0';
                            if (!v_password.isNull() && v_password.is<const char*>()) { strncpy(storedPassword, v_password.as<const char*>(), sizeof(storedPassword) - 1); storedPassword[sizeof(storedPassword)-1] = '\0'; } else { storedPassword[0] = '\0'; }
                            strncpy(storedMQTTServer, v_mqtt_server.as<const char*>(), sizeof(storedMQTTServer) - 1); storedMQTTServer[sizeof(storedMQTTServer)-1] = '\0';
                            strncpy(storedMQTTPort, v_mqtt_port.as<const char*>(), sizeof(storedMQTTPort) - 1); storedMQTTPort[sizeof(storedMQTTPort)-1] = '\0';
                            strncpy(storedDST, v_dst.as<const char*>(), sizeof(storedDST) - 1); storedDST[sizeof(storedDST)-1] = '\0';
                            strncpy(storedSRC, v_src.as<const char*>(), sizeof(storedSRC) - 1); storedSRC[sizeof(storedSRC)-1] = '\0'; // Eigene SRC ID aktualisieren
                            strncpy(storedOTA_name, v_ota_name.as<const char*>(), sizeof(storedOTA_name) - 1); storedOTA_name[sizeof(storedOTA_name)-1] = '\0';
                            if (!v_ota_pass.isNull() && v_ota_pass.is<const char*>()) { strncpy(storedOTA_pass, v_ota_pass.as<const char*>(), sizeof(storedOTA_pass) - 1); storedOTA_pass[sizeof(storedOTA_pass)-1] = '\0'; } else { storedOTA_pass[0] = '\0'; }
                            if (v_web_enabled.is<bool>()) { webInterfaceEnabled = v_web_enabled.as<bool>(); }
                            Serial.printf("Neuer Web Interface Status gesetzt: %s\n", webInterfaceEnabled ? "Ja" : "Nein");

                            pseudoDisplayMessage("MQTT Config", "Speichere...", "Neustart...");
                            responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Configuration received, saving and restarting...\"}";
                            // Antwort an *altes* Topic senden (responseTopic wurde oben mit alter SRC ID gebildet)
                            if(client.publish(responseTopic, responsePayloadStr.c_str())) {
                                sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr);
                            }
                            delay(100);
                            savePreferences();
                            Serial.println("Konfiguration gespeichert. Neustart in 3 Sekunden.");
                            delay(3000);
                            ESP.restart();
                            return;
                        }
                    }
                }
            }
            if (!responsePayloadStr.isEmpty()) { if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); } }
        } // Ende configure

        // --- configure_slave_reader Command ---
        else if (method.equalsIgnoreCase("configure_slave_reader")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'configure_slave_reader' via MQTT empfangen.");
            pseudoDisplayMessage("MQTT Befehl", "Konfig. Slave...", "Starte Prozess");

            // Ensure this reader is not in setup mode itself
            if (setupMode) {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"Master reader is in setup mode, cannot configure slave.\"}";
                Serial.println(responsePayloadStr);
                if (client.connected() && client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
                return; // Exit callback
            }

            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>()) {
                JsonObject params = paramsVariant.as<JsonObject>();
                if (params.containsKey("slave_config") && params["slave_config"].is<JsonObject>() &&
                    params.containsKey("slave_ap_ssid") && params["slave_ap_ssid"].is<const char*>() &&
                    params.containsKey("slave_ap_password")) { // Passwort kann leer sein

                    JsonObject slaveConfig = params["slave_config"].as<JsonObject>();
                    const char* slave_ap_ssid = params["slave_ap_ssid"];
                    const char* slave_ap_password = params["slave_ap_password"] | ""; // Default auf leeres PW

                    // Rufe die Funktion mit den neuen Parametern auf.
                    bool success = attemptToConfigureSlaveReader(slaveConfig, slave_ap_ssid, slave_ap_password);

                    // After attemptToConfigureSlaveReader, the master should be reconnected to its MQTT.
                    // Send response back to MQTT broker *if still connected*.
                    if (client.connected()) {
                        DynamicJsonDocument responseJson(300); // Adjusted size
                        buildBaseMqttJson(responseJson); // Add src, device_ip, mac_address of the master
                        responseJson["method_processed"] = "configure_slave_reader_result";
                        responseJson["params"]["success"] = success;
                        responseJson["params"]["message"] = success ? "Slave configuration attempt finished. HTTP POST to slave was successful. Slave should restart with new settings." : "Slave configuration attempt failed or HTTP POST to slave failed.";
                        
                        String finalResponsePayload;
                        serializeJson(responseJson, finalResponsePayload);
                        // Use the original responseTopic which is based on the master's DST/SRC
                        if (client.publish(responseTopic, finalResponsePayload.c_str())) {
                            sendWsMqttMessage("outgoing", responseTopic, finalResponsePayload);
                        }
                    } else {
                        Serial.println("Master nicht mit MQTT verbunden nach Slave-Konfigurationsversuch. Keine Ergebnis-MQTT gesendet.");
                    }
                    // Display message reflects the *attempt*
                    pseudoDisplayMessage("Slave Config", success ? "POST OK" : "POST Fail", success ? "Slave startet neu?" : "Siehe Logs");

                } else {
                    responsePayloadStr = "{\"status\":\"error\", \"message\":\"'slave_config' object missing or invalid in params for configure_slave_reader.\"}";
                    Serial.println(responsePayloadStr);
                    if (client.connected() && client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
                }
            } else {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"'params' object missing or invalid for configure_slave_reader.\"}";
                Serial.println(responsePayloadStr);
                if (client.connected() && client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
            }
        } // Ende configure_slave_reader

        // --- heap_check Command ---
        else if (method.equalsIgnoreCase("heap_check")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'heap_check' via MQTT empfangen.");
            sendHeapInfoToBroker(); // Diese Funktion sendet selbst an WS
        } // Ende heap_check

        // --- status Command (sendet status_report) ---
        else if (method.equalsIgnoreCase("status")) {
            methodProcessedLocal = true;
            Serial.println("Befehl 'status' via MQTT empfangen.");
            sendStatusInfoToBroker(); // Diese Funktion sendet selbst an WS
        } // Ende status

        // --- reboot Command ---
        else if (method.equalsIgnoreCase("reboot")) {
            methodProcessedLocal = true;
            JsonVariant paramsVariant = jsonDoc["params"];
            if (paramsVariant.is<JsonObject>() && paramsVariant.as<JsonObject>().containsKey("reader_src")) {
                JsonVariant readerSrcVariant = paramsVariant.as<JsonObject>()["reader_src"];
                if (readerSrcVariant.is<const char*>()) {
                    String targetSrc = readerSrcVariant.as<const char*>();
                    if (targetSrc.equalsIgnoreCase(storedSRC)) {
                        Serial.println("Reboot-Befehl via MQTT erhalten. Starte neu...");
                        pseudoDisplayMessage("MQTT Befehl", "Neustart...");
                        responsePayloadStr = "{\"status\":\"ok\", \"message\":\"Rebooting...\"}";
                        if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
                        beep(200); delay(50); beep(200);
                        delay(1000);
                        ESP.restart();
                        return;
                    } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"Reboot ignored, wrong reader_src.\"}"; Serial.println(responsePayloadStr); }
                } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"Reboot ignored, reader_src not a string.\"}"; Serial.println(responsePayloadStr); }
            } else { responsePayloadStr = "{\"status\":\"error\", \"message\":\"Reboot ignored, params or reader_src missing.\"}"; Serial.println(responsePayloadStr); }
             // Sende Fehlerantwort, wenn Reboot nicht erfolgreich war (und nicht schon returnt wurde)
            if (!responsePayloadStr.isEmpty()) { // Prüfen, ob responsePayloadStr gesetzt wurde
                if (client.publish(responseTopic, responsePayloadStr.c_str())) {
                    sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr);
                }
            }
        } // Ende reboot

        else if (method.equalsIgnoreCase("new_user")) {
          methodProcessedLocal = true;
          Serial.println("AKTIVIERT: 'new_user' Modus für 20 Sekunden.");
          pseudoDisplayMessage("Neuer Benutzer", "Bitte Karte", "auflegen...", "(20s Zeit)");
          
          newUserModeActive = true;
          newUserModeStartTime = millis();
          
          // Es ist keine MQTT-Antwort erforderlich, der Modus wird nur lokal aktiviert.
        }

        // NEUER BLOCK FÜR OLD_USER
       else if (method.equalsIgnoreCase("old_user")) {
         methodProcessedLocal = true;
         Serial.println("AKTIVIERT: 'old_user' Modus für 20 Sekunden.");
         pseudoDisplayMessage("Benutzer Update", "Bitte Karte", "auflegen...", "(20s Zeit)");
         
         oldUserModeActive = true;
         oldUserModeStartTime = millis();
       }

        // --- nfc Command (Simulation) ---
        else if (method.equalsIgnoreCase("nfc")) {
            methodProcessedLocal = true;
            Serial.println("Simuliere NFC Scan via MQTT...");
            JsonVariant paramsVariant = jsonDoc["params"];
            String nfcDataToSimulate = "";
            if (paramsVariant.is<JsonObject>()) {
                JsonObject paramsObj = paramsVariant.as<JsonObject>();
                JsonVariant nfcDataVariant = paramsObj["nfc_data"]; // Erwartet UID
                if (nfcDataVariant.isNull()) { // Fallback auf nfcid_id für Kompatibilität
                    nfcDataVariant = paramsObj["nfcid_id"];
                }
                if (nfcDataVariant.is<const char*>()) { nfcDataToSimulate = nfcDataVariant.as<const char*>(); }
            }
            if (nfcDataToSimulate.length() > 0) {
                Serial.print("Simulierte NFC UID: "); Serial.println(nfcDataToSimulate);
                pseudoDisplayMessage("Sim. NFC Scan:", nfcDataToSimulate.substring(0, 10), "Sende MQTT...");
                beep(100); setLEDStatus(0, 0, 255); // Blau
                sendNFCDataToBroker(nfcDataToSimulate); // Sendet selbst an WS
                knownOutputState = false;
                waitingForSwitchResponse = true; // Auf Antwort des simulierten Scans warten
                switchResponseTimeoutTime = millis() + switchResponseTimeoutDuration;
                setLEDStatus(255, 255, 255); // Weiß
                pseudoDisplayMessage("Sim. NFC Scan:", nfcDataToSimulate.substring(0, 10), "MQTT gesendet", "Warte...");
                lastUID = nfcDataToSimulate; lastScanTime = millis(); // Update für Debounce
                responsePayloadStr = "{\"status\":\"ok\", \"message\":\"NFC scan simulated.\"}";
            } else {
                responsePayloadStr = "{\"status\":\"error\", \"message\":\"NFC simulation requires 'params.nfc_data' or 'params.nfcid_id' string (UID)\"}";
                Serial.println(responsePayloadStr); pseudoDisplayMessage("MQTT Fehler", "nfc Simulation", "UID fehlt!");
            }
            if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
        } // Ende nfc Simulation

        // --- request Command (alias für request_switch) ---
        else if (method.equalsIgnoreCase("request") || method.equalsIgnoreCase("request_switch")) {
            bool isSelfOriginatedEcho = false;
            // Prüfen, ob die Nachricht vom eigenen System stammt (um Schleifen zu verhindern)
            if (jsonDoc.containsKey("params") && jsonDoc["params"].is<JsonObject>()) {
                JsonObject params = jsonDoc["params"].as<JsonObject>();
                if (params.containsKey("origin") && params["origin"].is<const char*>()) {
                    String origin = params["origin"].as<const char*>();
                    if (origin.equalsIgnoreCase("system_request")) {
                        // Dies ist ein Echo der eigenen periodischen/getriggerten Anfrage.
                        isSelfOriginatedEcho = true;
                    }
                }
            }

            if (isSelfOriginatedEcho) {
                Serial.println("Empfangene 'request_switch' (origin: system_request) ist ein Echo der eigenen Anfrage. Ignoriere, um Schleife zu vermeiden.");
                methodProcessedLocal = true; 
                // Hier wird absichtlich KEIN sendRequest() aufgerufen und auch keine Bestätigung gesendet.
            } else {
                // Dies ist ein 'request_switch' Befehl von einer externen Quelle
                // oder eine Nachricht, deren Ursprung nicht als "system_request" markiert ist.
                methodProcessedLocal = true;
                Serial.println("Externer oder nicht-periodischer 'request_switch'-Befehl via MQTT empfangen. Verarbeite...");
                pseudoDisplayMessage("MQTT Befehl", "Sende Status", "Anfrage...");
                
                // Aktion: Eine neue Statusanfrage aussenden.
                sendRequest(); 

                // Bestätigung an den Absender der ursprünglichen Nachricht senden, dass der Befehl verarbeitet wurde.
                responsePayloadStr = "{\"status\":\"ok\", \"message\":\"'request_switch' command processed and new request sent by device " + String(storedSRC) + "\"}";
                if (client.publish(responseTopic, responsePayloadStr.c_str())) {
                    sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr);
                    Serial.println("Bestaetigung fuer verarbeiteten 'request_switch' Befehl gesendet.");
                } else { 
                    Serial.println("Fehler beim Senden der Bestaetigung fuer 'request_switch'!"); 
                }
            }
        } // Ende request

        // --- Befehle nur für Serial (werden hier nur mit Fehler quittiert) ---
        else if (method.equalsIgnoreCase("set_eprom")) {
            methodProcessedLocal = true;
            responsePayloadStr = "{\"status\":\"error\", \"message\":\"set_eprom command only available via Serial Monitor\"}";
            if (client.publish(responseTopic, responsePayloadStr.c_str())) { sendWsMqttMessage("outgoing", responseTopic, responsePayloadStr); }
            Serial.println(responsePayloadStr);
            pseudoDisplayMessage("MQTT Info", "set_eprom", "nur via Serial!");
        } // Ende set_eprom

        // --- ping Command (NEU - für Live Device Check) ---
        else if (method.equalsIgnoreCase("ping") || method.equalsIgnoreCase("health_check")) {
            methodProcessedLocal = true;
            Serial.println("Ping-Befehl via MQTT empfangen.");
            
            // Ping Response senden
            DynamicJsonDocument pingResponse(300);
            pingResponse["src"] = storedSRC;
            pingResponse["method"] = "pong";
            pingResponse["status"] = "alive";
            pingResponse["uptime"] = millis();
            if(WiFi.status() == WL_CONNECTED) {
                pingResponse["device_ip"] = WiFi.localIP().toString();
                pingResponse["mac_address"] = macAddress;
            }
            pingResponse["wifi_connected"] = (WiFi.status() == WL_CONNECTED);
            pingResponse["mqtt_connected"] = client.connected();
            
            String pingResponseStr;
            serializeJson(pingResponse, pingResponseStr);
            
            if (client.publish(responseTopic, pingResponseStr.c_str())) {
                sendWsMqttMessage("outgoing", responseTopic, pingResponseStr);
                Serial.println("Ping-Antwort erfolgreich gesendet.");
                pseudoDisplayMessage("MQTT Ping", "Pong gesendet", "OK");
            } else {
                Serial.println("Fehler beim Senden der Ping-Antwort!");
                pseudoDisplayMessage("MQTT Ping", "Pong Fehler", "!");
            }
        } // Ende ping

    } // Ende if methodVariant.is<const char*>()

    // --- Check for "output" status update (unabhängig von "method", aber nur wenn keine Methode gepasst hat ODER "output" eine eigene Logik hat) ---
    JsonVariant outputVariant = jsonDoc["output"];
    if (outputVariant.is<bool>()) { 
        bool newOutputState = outputVariant.as<bool>(); 
        Serial.print("Neuer 'output' Status empfangen: "); Serial.println(newOutputState ? "TRUE" : "FALSE");

        bool oldKnownState = knownOutputState;
        bool oldOutputValue = currentOutput;
        bool stateActuallyChanged = false;

        bool isSourceInit = false; // Prüfen, ob die Nachricht von Shellys "init" Quelle stammt
        if (jsonDoc.containsKey("source") && jsonDoc["source"].is<const char*>()) {
            if (String(jsonDoc["source"].as<const char*>()).equalsIgnoreCase("init")) {
                isSourceInit = true;
                Serial.println("-> Nachricht hat source:init.");
            }
        }

        // Bedingung, wann der interne Zustand und die LED aktualisiert werden sollen
        if (waitingForSwitchResponse || !oldKnownState || newOutputState != oldOutputValue) {
            
            // Die folgenden Variablen und LED/Buzzer-Logik bleiben gleich:
            knownOutputState = true;
            currentOutput = newOutputState;

            if (!oldKnownState) { 
                stateActuallyChanged = true;
                Serial.println("-> Zustand war unbekannt, jetzt bekannt.");
            } else { 
                if (newOutputState != oldOutputValue) {
                    stateActuallyChanged = true;
                    Serial.println("-> Output-Wert hat sich geändert.");
                } else {
                    Serial.println("-> Output-Wert ist gleich geblieben (Bestätigung).");
                }
            }

            if (currentOutput) { 
                Serial.println("-> Setze LED auf GRUEN");
                setLEDStatus(0, 255, 0); 
                pseudoDisplayMessage("Status Update", "Status: GRUEN", "", String(topic).substring(0,10));
                if (stateActuallyChanged) { beep(50); }
            } else { 
                Serial.println("-> Setze LED auf ROT");
                setLEDStatus(255, 0, 0); 
                pseudoDisplayMessage("Status Update", "Status: ROT", "", String(topic).substring(0,10));
                if (stateActuallyChanged) { beep(50); delay(50); beep(50); }
            }
            // Ende LED/Buzzer-Logik

            // NEUE Logik für waitingForSwitchResponse und inInitialRequestPhase:
            if (inInitialRequestPhase && isSourceInit) {
                // Wir sind in der initialen Anfragephase UND es ist eine "init"-Nachricht (wahrscheinlich retained).
                // Wir haben den Status für LED/Buzzer verarbeitet.
                // ABER: waitingForSwitchResponse bleibt true, damit der ursprüngliche Timeout aus reconnect()
                // noch greifen kann, um eine "live" Antwort zu erzwingen oder auf Weiß zu schalten.
                Serial.println("-> Initiale Phase & source:init. waitingForSwitchResponse BLEIBT true für initialen Timeout.");
                // inInitialRequestPhase bleibt true. Es wird entweder durch den Timeout in loop() 
                // oder durch eine nachfolgende "live" (nicht-init) Antwort auf false gesetzt.
            } else {
                // Dies ist entweder keine "init"-Nachricht, oder wir sind nicht mehr in der initialen Phase,
                // oder es ist eine "init"-Nachricht außerhalb der initialen Phase (sollte nicht oft vorkommen).
                // Behandle es als normale Antwort.
                waitingForSwitchResponse = false;
                if (inInitialRequestPhase) { // Falls dies eine "live" Antwort während der initialen Phase war
                     Serial.println("-> Live-Antwort in initialer Phase empfangen. Beende initiale Phase.");
                }
                inInitialRequestPhase = false; // Jede "normale" Antwort beendet die initiale Phase.
            }
        } else {
            // Redundante Statusaktualisierung (keine Wertänderung, nicht auf Antwort gewartet)
            Serial.println("Status war bereits bekannt und unverändert. Keine Aktion (LED/Buzzer).");
            waitingForSwitchResponse = false; // Zur Sicherheit
            inInitialRequestPhase = false;    // Zur Sicherheit
        }
        methodProcessedLocal = true;
    }
    }

    // --- Fallback / Unknown Message ---
    if (!methodProcessedLocal) { 
        if (!methodVariant.isNull() && methodVariant.is<const char*>()) {
            Serial.println("Unbekannte MQTT Methode: " + methodVariant.as<String>());
            pseudoDisplayMessage("MQTT Info", "Unbek. Methode:", methodVariant.as<String>().substring(0,10), String(topic).substring(0,10));
        } else if (outputVariant.isNull() && (methodVariant.isNull() || (methodVariant.is<const char*>() && String(methodVariant.as<const char*>()).isEmpty())) ){ // Weder Methode noch Output, oder leere Methode
            Serial.println("Leere oder nicht interpretierbare MQTT Nachricht empfangen (keine Methode, kein Output).");
            pseudoDisplayMessage("MQTT Info", "Unbek. Nachricht", "", String(topic).substring(0,10));
        }
    }
} // Ende mqttCallback


// ================================================================
// URL Encoding Helper
// ================================================================
String urlEncode(const String& str) {
    String encodedString = "";
    char c;
    char code0;
    char code1;
    for (unsigned int i = 0; i < str.length(); i++) {
        c = str.charAt(i);
        if (c == ' ') {
            encodedString += '+';
        } else if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encodedString += c;
        } else {
            code1 = (c & 0xf) + '0';
            if ((c & 0xf) > 9) {
                code1 = (c & 0xf) - 10 + 'A';
            }
            c = (c >> 4) & 0xf;
            code0 = c + '0';
            if (c > 9) {
                code0 = c - 10 + 'A';
            }
            encodedString += '%';
            encodedString += code0;
            encodedString += code1;
        }
    }
    return encodedString;
}

// ================================================================
// Configure Slave Reader Function
// ================================================================
bool attemptToConfigureSlaveReader(JsonObject slaveConfigJson, const char* slaveAP_SSID, const char* slaveAP_Password) {
    Serial.println("Starte Konfiguration eines anderen Readers (Slave)...");
    pseudoDisplayMessage("Master-Modus", "Konfig. Slave", "...");
    sendProvisioningStatus(true, "Slave Reader");
    bool overall_success = false;

    // --- Fixed Slave AP Details (as per slave's startAccessPoint()) ---
    //const char* slaveAP_SSID = "IGAS_Reader_ESP32";
    //const char* slaveAP_Password = "12345678";
    const char* slaveAP_IP = "192.168.4.1"; // Default AP IP for ESP32
    const int slaveAP_Port = 80;
    const char* slaveAP_Path = "/setup"; // Slave's endpoint

    // --- 1. Disconnect Master from its current network ---
    Serial.println("1. Trenne aktuelles WLAN und MQTT des Masters...");
    if (client.connected()) {
        client.disconnect(); // Disconnect MQTT
    }
    WiFi.disconnect(true); // Disconnect Wi-Fi, erase station credentials
    delay(1000);           // Allow time for disconnection
    WiFi.mode(WIFI_STA);   // Ensure STA mode for next connection

    // --- 2. Connect Master to Slave's Setup AP ---
    Serial.printf("2. Verbinde mit Setup-WLAN des Slaves: %s\n", slaveAP_SSID);
    pseudoDisplayMessage("Master-Modus", "Verbinde zu AP:", slaveAP_SSID);
    setLEDStatus(0, 255, 255); // Cyan: Connecting to Slave AP

    WiFi.begin(slaveAP_SSID, slaveAP_Password);
    unsigned long connectTimeout = millis();
    bool slaveAPConnected = false;
    while (WiFi.status() != WL_CONNECTED) {
        esp_task_wdt_reset(); // Feed watchdog
        delay(500);
        Serial.print(".");
        if (millis() - connectTimeout > 30000) { // 30 seconds timeout for AP connection
            Serial.println("\nVerbindung zum Slave AP fehlgeschlagen (Timeout).");
            slaveAPConnected = false;
            break;
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.print("\nVerbunden mit Slave AP. Master IP auf Slave-Netz: ");
        Serial.println(WiFi.localIP());
        slaveAPConnected = true;
        setLEDStatus(255, 0, 255); // Magenta: Connected to Slave, ready to send config
        pseudoDisplayMessage("Master-Modus", "Slave AP OK", "Sende Config...");
    } else {
         Serial.println("\nVerbindung zum Slave AP endgültig fehlgeschlagen.");
         setLEDStatus(255,0,0); // Red
         pseudoDisplayMessage("Master-Modus", "Slave AP Fail", "");
    }

    // --- 3. If connected to Slave AP, send configuration ---
    if (slaveAPConnected) {
        Serial.println("3. Sende Konfiguration an Slave via HTTP POST...");
        String slaveJsonPayloadString;
        serializeJson(slaveConfigJson, slaveJsonPayloadString); // Convert the JsonObject to String

        WiFiClient httpClient;
        if (httpClient.connect(slaveAP_IP, slaveAP_Port)) {
            Serial.println("Verbunden mit Slave Webserver.");

            String postData = "plain=" + urlEncode(slaveJsonPayloadString);

            httpClient.println(String("POST ") + slaveAP_Path + " HTTP/1.1");
            httpClient.println(String("Host: ") + slaveAP_IP);
            httpClient.println("Content-Type: application/x-www-form-urlencoded");
            httpClient.println(String("Content-Length: ") + postData.length());
            httpClient.println("Connection: close"); // Important for simple client
            httpClient.println(); // End of headers
            httpClient.print(postData); // Send the body
            // httpClient.flush(); // Ensure data is sent, optional

            unsigned long httpTimeout = millis();
            // Wait for the start of the response
            while (httpClient.connected() && !httpClient.available()) {
                esp_task_wdt_reset(); // Feed watchdog
                if (millis() - httpTimeout > 15000) { // 15s timeout for HTTP response start
                    Serial.println("HTTP Response Timeout vom Slave.");
                    httpClient.stop(); // Ensure client is stopped on timeout
                    break;
                }
                delay(50); // Small delay
            }
            
            if (httpClient.available()) { // Check if data is available after potentially timing out
                String responseLine = httpClient.readStringUntil('\r'); // Read first line of response
                Serial.print("Slave HTTP Status: "); Serial.println(responseLine);
                if (responseLine.indexOf("200 OK") != -1) {
                    Serial.println("Slave hat Konfiguration erfolgreich empfangen (HTTP 200 OK).");
                    overall_success = true; // Configuration sent successfully
                    pseudoDisplayMessage("Master-Modus", "Config an Slave:", "Gesendet (200 OK)");
                    setLEDStatus(0,255,0); // Green flash for success
                    delay(500);
                } else {
                    Serial.println("Slave hat Konfiguration mit Fehler quittiert oder unerwartete Antwort.");
                    pseudoDisplayMessage("Master-Modus", "Config an Slave:", "Fehler (HTTP)");
                     setLEDStatus(255,165,0); // Orange flash for HTTP error
                    delay(500);
                }
                // Consume the rest of the response to properly close the connection
                while(httpClient.available()) {
                    httpClient.read();
                    esp_task_wdt_reset(); // Feed watchdog
                }
            } else if (!httpClient.connected() && !overall_success) { // If not overall_success, and client is not connected
                 Serial.println("HTTP-Verbindung zum Slave verloren bevor Antwort kam oder kein initialer Connect.");
                 pseudoDisplayMessage("Master-Modus", "Slave HTTP Fail", "");
            }
            httpClient.stop(); // Close the connection
        } else {
            Serial.println("Verbindung zum Slave Webserver fehlgeschlagen.");
            pseudoDisplayMessage("Master-Modus", "Slave Web-Fail", "");
             setLEDStatus(255,0,0); // Red
        }
        Serial.println("4. Trenne Verbindung zum Slave AP...");
        WiFi.disconnect(true); // Disconnect from Slave AP
        delay(1000);
        WiFi.mode(WIFI_STA); // Reset mode just in case
    }

    // --- 5. Reconnect Master to its original network ---
    Serial.println("5. Stelle ursprüngliche WLAN-Verbindung des Masters wieder her...");
    pseudoDisplayMessage("Master-Modus", "Reconnect Master", "WLAN...");
    setLEDStatus(255, 255, 0); // Yellow: Master reconnecting
    
    // setup_wifi() uses storedSSID and storedPassword which should be the master's.
    // It's blocking and handles its own LED/Serial messages.
    setup_wifi(); 

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Master wieder mit eigenem WLAN verbunden.");
        pseudoDisplayMessage("Master-Modus", "Master WLAN OK", "MQTT Reconnect...");
        Serial.println("6. Stelle MQTT-Verbindung des Masters wieder her...");
        // client.setServer() should still be configured for the master's broker.
        lastMQTTReconnectAttempt = 0; // Allow immediate reconnect attempt
        reconnect(); // Handles MQTT connection and initial status LED for master.
        if(client.connected()){
            Serial.println("Master wieder mit MQTT verbunden.");
            pseudoDisplayMessage("Master-Modus", "Master Online", "");
        } else {
            Serial.println("Fehler: Master konnte nicht mit MQTT verbinden nach Slave-Konfiguration.");
            pseudoDisplayMessage("Master-Modus", "Master MQTT Fail", "");
            // overall_success can remain true if slave config HTTP was ok,
            // but master is now offline, which is a partial failure.
            // For simplicity, we only reflect slave config success here.
        }
    } else {
        Serial.println("Fehler: Master konnte nicht mit eigenem WLAN verbinden nach Slave-Konfiguration.");
        pseudoDisplayMessage("Master-Modus", "Master WLAN Fail", "");
        overall_success = false; // If master can't go back online, the whole operation is a failure.
        setLEDStatus(255, 0, 0); // Red: Master connection failure
    }
    
    // Restore master's LED to normal operational status based on current master state
    // (reconnect() or setup_wifi() might have already set it, but this is a final check)
    if (!setupMode) { 
         if (client.connected()) {
            if (!knownOutputState) { // If status is unknown (e.g. after reconnect)
                sendRequest(); // Request status
                setLEDStatus(255, 255, 255); // White: awaiting status
            } else {
                setLEDStatus(currentOutput ? 0 : 255, currentOutput ? 255 : 0, 0); // Green/Red
            }
        } else if (WiFi.status() == WL_CONNECTED) { // WiFi ok, but MQTT failed
             setLEDStatus(255, 165, 0); // Orange for MQTT connection attempt phase
        } else { // WiFi failed
            setLEDStatus(255, 0, 0); // Red
        }
    }
    Serial.printf("Slave-Konfigurationsprozess beendet. Erfolg: %s\n", overall_success ? "Ja" : "Nein");
    sendProvisioningStatus(false, "Slave Reader", overall_success);
    return overall_success;
}



// --- OTA Funktionen (von Code 1, angepasst) ---
void setupWiFiAndOTA() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("OTA kann nicht gestartet werden, kein WLAN.");
        return;
    }
    if (strlen(storedOTA_name) == 0) {
        Serial.println("OTA kann nicht gestartet werden, kein OTA Hostname in EEPROM.");
        return;
    }

    Serial.println("Starte OTA...");
    ArduinoOTA.setHostname(storedOTA_name); // Hostname setzen

    // Passwort nur setzen, wenn konfiguriert
    if (strlen(storedOTA_pass) > 0) {
        ArduinoOTA.setPassword(storedOTA_pass);
        Serial.println("OTA Passwort gesetzt.");
    } else {
        Serial.println("OTA ohne Passwort.");
    }

    // OTA Callbacks
    ArduinoOTA.onStart([]() {
        String type;
        if (ArduinoOTA.getCommand() == U_FLASH) {
            type = "sketch";
        } else { // U_SPIFFS oder U_FS
            type = "filesystem";
        }
        Serial.println("Starte OTA Update: " + type);
        pseudoDisplayMessage("OTA Update", "Typ: " + type, "Empfange...");
        setLEDStatus(128, 0, 128); // Lila während OTA Update
        Serial.println("Deaktiviere Watchdog für OTA...");
        esp_task_wdt_delete(NULL); // WDT für aktuellen Task deaktivieren
        // esp_task_wdt_deinit(); // Komplette Deinitialisierung (optional, delete sollte reichen)
        Serial.println("Watchdog für OTA deaktiviert.");
    });

    ArduinoOTA.onEnd([]() {
        Serial.println("\nOTA Update Ende.");
        pseudoDisplayMessage("OTA Update", "Erfolgreich!", "Neustart...");
        setLEDStatus(0, 255, 0); // Grün nach Erfolg
        delay(1000); // Kurz anzeigen
        // Neustart erfolgt automatisch nach OTA Ende
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        int percentage = (progress / (total / 100));
        Serial.printf("OTA Fortschritt: %u%%\r", percentage);
        static int lastPercentage = -5; // Nur alle 5% auf Serial ausgeben
        if (percentage >= lastPercentage + 5) {
             pseudoDisplayMessage("OTA Update", "Fortschritt:", String(percentage) + "%", ""); // Kein Size/Clear nötig
             lastPercentage = percentage;
        }
        // LED kann während OTA blinken oder statisch leuchten
        // Hier statisch Lila belassen
    });

    ArduinoOTA.onError([](ota_error_t error) {
        Serial.printf("OTA Fehler [%u]: ", error);
        String errorMsg = "OTA Fehler: ";
        if (error == OTA_AUTH_ERROR) { Serial.println("Auth Failed"); errorMsg += "Auth"; }
        else if (error == OTA_BEGIN_ERROR) { Serial.println("Begin Failed"); errorMsg += "Begin"; }
        else if (error == OTA_CONNECT_ERROR) { Serial.println("Connect Failed"); errorMsg += "Connect"; }
        else if (error == OTA_RECEIVE_ERROR) { Serial.println("Receive Failed"); errorMsg += "Receive"; }
        else if (error == OTA_END_ERROR) { Serial.println("End Failed"); errorMsg += "End"; }
        else { errorMsg += "Unbekannt"; }

        pseudoDisplayMessage("OTA Fehler", errorMsg, "Code: " + String(error), "");
        setLEDStatus(255, 0, 0); // Rot bei Fehler

        Serial.println("Reaktiviere Watchdog nach OTA Fehler.");
        // Watchdog neu initialisieren (falls er deinitialisiert wurde) oder nur wieder hinzufügen
        // esp_task_wdt_init() // Ggf. nötig wenn deinit() verwendet wurde
        esp_task_wdt_add(NULL); // Fügt aktuellen Task wieder hinzu
        Serial.println("Watchdog nach OTA Fehler reaktiviert.");

        delay(3000); // Fehler kurz anzeigen
        // Normalen LED-Status wiederherstellen
        if (client.connected()) {
            setLEDStatus(knownOutputState ? (currentOutput ? 0 : 255) : 255, knownOutputState ? (currentOutput ? 255 : 0) : 255, knownOutputState ? 0 : 255); // G/R/W
        } else {
            setLEDStatus(255, 0, 0); // Rot wenn MQTT nicht verbunden
        }
    });

    ArduinoOTA.begin(); // OTA Listener starten
    Serial.println("OTA bereit.");
    Serial.print("OTA Hostname: "); Serial.println(storedOTA_name);
} // Ende setupWiFiAndOTA

// --- Serielle Eingabe (von Code 1, angepasst) ---
void processSerialInput() {
    if (Serial.available() > 0) {
        String input = Serial.readStringUntil('\n');
        input.trim();
        Serial.print("Serial Input: "); Serial.println(input);

        // Process known commands
        if (input.equalsIgnoreCase("purge")) {
            Serial.println("Purge-Befehl via Serial erhalten. Lösche EEPROM und starte neu...");
            pseudoDisplayMessage("EEPROM Reset", "via Serial", "Neustart...");
            beep(500);
            purgeEEPROM();
            delay(1000); ESP.restart();
        } else if (input.equalsIgnoreCase("set_eprom")) {
            serial_eprom_set(); // Ruft interaktives Setup auf
        } else if (input.equalsIgnoreCase("heap_check")) {
             sendHeapInfoToBroker(); // Refaktorierte Funktion nutzen (sendet selbst an WS)
        } else if (input.equalsIgnoreCase("status")) {
             sendStatusInfoToBroker(); // Refaktorierte Funktion nutzen (sendet selbst an WS)
        } else if (input.equalsIgnoreCase("reboot")) {
             Serial.println("Neustart über Serial ausgelöst...");
             pseudoDisplayMessage("Neustart", "via Serial...");
             delay(1000); ESP.restart();
        } else if (input.equalsIgnoreCase("request")) {
             if (!client.connected() && !setupMode) { Serial.println("Kann Status nicht anfordern, MQTT nicht verbunden."); pseudoDisplayMessage("Fehler", "MQTT nicht", "verbunden!"); return; }
             if(setupMode) { Serial.println("Statusanfrage im Setup-Modus nicht sinnvoll."); pseudoDisplayMessage("Info", "Setup Modus", "aktiv"); return; }
             Serial.println("Sende Status-Anfrage über Serial...");
             pseudoDisplayMessage("Status?", "via Serial...", "Frage MQTT an...");
             sendRequest(); // Sendet selbst an WS
             knownOutputState = false; setLEDStatus(255, 255, 255); // Weiß
        } else if (input.startsWith("nfc ")) { // Simulate NFC Scan via Serial: "nfc <UID>"
             String simNfcData = input.substring(4); simNfcData.trim();
             Serial.print("Simuliere NFC Scan (UID): "); Serial.println(simNfcData);
             pseudoDisplayMessage("Sim. NFC Scan:", simNfcData.substring(0, 10), "Sende MQTT...");
             beep(100); setLEDStatus(0, 0, 255); // Blau
             if (!setupMode) {
                 sendNFCDataToBroker(simNfcData); // Sendet selbst an WS
                 knownOutputState = false; setLEDStatus(255, 255, 255); // Weiß
                 pseudoDisplayMessage("Sim. NFC Scan:", simNfcData.substring(0, 10), "MQTT gesendet", "Warte...");
             } else {
                 pseudoDisplayMessage("Sim. NFC Scan:", simNfcData.substring(0, 10), "Setup Modus!", "");
                 setLEDStatus(0, 0, 255); // Blau im Setup Mode
             }
             lastUID = simNfcData; lastScanTime = millis(); // Update für Debounce
        }
        else if (input.startsWith("serial_config:")) {
          if (setupMode) {
              Serial.println("Befehl 'serial_config' im Setup-Modus empfangen. Verarbeite Konfiguration...");
              pseudoDisplayMessage("Serial Config", "Empfangen...", "Verarbeite...");

              // JSON-Teil der Nachricht extrahieren
              String jsonStr = input.substring(strlen("serial_config:"));
              jsonStr.trim();

              DynamicJsonDocument jsonDoc(1024);
              DeserializationError error = deserializeJson(jsonDoc, jsonStr);

              if (error) {
                  Serial.print("JSON Fehler: ");
                  Serial.println(error.c_str());
                  pseudoDisplayMessage("Serial Config", "JSON Fehler!", error.c_str());
                  return; // Funktion bei Fehler verlassen
              }

              // JSON-Felder auslesen
              const char* ssid = jsonDoc["ssid"] | "";
              const char* password = jsonDoc["password"] | "";
              const char* mqttServer = jsonDoc["mqtt_server"] | "";
              const char* mqttPort = jsonDoc["mqtt_port"] | "";
              const char* dst = jsonDoc["dst"] | "";
              const char* src = jsonDoc["src"] | "";
              const char* ota_name = jsonDoc["ota_name"] | "";
              const char* ota_pass = jsonDoc["ota_pass"] | "";
              bool webEnabled = jsonDoc["web_interface_enabled"] | true; // Standard ist 'true'

              // Überprüfen, ob alle Pflichtfelder vorhanden sind
              if (strlen(ssid) == 0 || strlen(mqttServer) == 0 || strlen(mqttPort) == 0 || strlen(dst) == 0 || strlen(src) == 0 || strlen(ota_name) == 0) {
                  Serial.println("Fehler: Essentielle Felder in JSON fehlen (ssid, mqtt_server, mqtt_port, dst, src, ota_name).");
                  pseudoDisplayMessage("Serial Config", "Fehlende Felder!", "Abbruch.");
                  return;
              }

              Serial.println("Alle Felder gültig. Speichere Konfiguration...");
              
              // Werte in die globalen Variablen kopieren
              strncpy(storedSSID, ssid, sizeof(storedSSID) - 1); storedSSID[sizeof(storedSSID) - 1] = '\0';
              strncpy(storedPassword, password, sizeof(storedPassword) - 1); storedPassword[sizeof(storedPassword) - 1] = '\0';
              strncpy(storedMQTTServer, mqttServer, sizeof(storedMQTTServer) - 1); storedMQTTServer[sizeof(storedMQTTServer) - 1] = '\0';
              strncpy(storedMQTTPort, mqttPort, sizeof(storedMQTTPort) - 1); storedMQTTPort[sizeof(storedMQTTPort) - 1] = '\0';
              strncpy(storedDST, dst, sizeof(storedDST) - 1); storedDST[sizeof(storedDST) - 1] = '\0';
              strncpy(storedSRC, src, sizeof(storedSRC) - 1); storedSRC[sizeof(storedSRC) - 1] = '\0';
              strncpy(storedOTA_name, ota_name, sizeof(storedOTA_name) - 1); storedOTA_name[sizeof(storedOTA_name) - 1] = '\0';
              strncpy(storedOTA_pass, ota_pass, sizeof(storedOTA_pass) - 1); storedOTA_pass[sizeof(storedOTA_pass) - 1] = '\0';
              webInterfaceEnabled = webEnabled;

              savePreferences(); // Alles im EEPROM speichern

              Serial.println("Konfiguration gespeichert. Starte in 3 Sekunden neu...");
              pseudoDisplayMessage("Serial Config", "Gespeichert!", "Neustart...");
              delay(3000);
              ESP.restart();

          } else {
              // Fehlermeldung, wenn der Befehl außerhalb des Setup-Modus verwendet wird
              Serial.println("Fehler: Der Befehl 'serial_config' ist nur im Setup-Modus verfügbar.");
              pseudoDisplayMessage("Befehl Fehler", "'serial_config'", "Nur im Setup-Modus");
          }
      }
        else { // Treat unknown input as MQTT method to send (if connected)
             if (!client.connected() && !setupMode) { Serial.println("Kann Serial Input nicht als MQTT senden, nicht verbunden."); pseudoDisplayMessage("Serial Fehler", input.substring(0,10), "MQTT nicht verb."); return; }
             if (setupMode) { Serial.println("MQTT nicht aktiv im Setup-Modus."); pseudoDisplayMessage("Serial Info", input.substring(0,10), "Setup Modus"); return; }

             Serial.print("Sende Serial Input als MQTT Methode '"); Serial.print(input); Serial.println("'...");
             DynamicJsonDocument jsonDoc(512); // Größe ggf. anpassen
             buildBaseMqttJson(jsonDoc);
             jsonDoc["method"] = input; // Input als Methode
             JsonObject params = jsonDoc["params"]; // params holen oder erstellen
             params["origin"] = "serial_input"; // Herkunft angeben

             char finalTopic[256];
             snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);
             String output;
             size_t len = serializeJson(jsonDoc, output);

             if (client.publish(finalTopic, output.c_str())) {
                 Serial.printf("MQTT Nachricht (%d Bytes) erfolgreich gesendet.\n", len);
                 pseudoDisplayMessage("Serial an MQTT", "Methode: " + input.substring(0,10), "Gesendet");
                 sendWsMqttMessage("outgoing", finalTopic, output); // An WS senden
             } else {
                 Serial.println("FEHLER beim Senden der MQTT Nachricht!");
                 pseudoDisplayMessage("MQTT Fehler", "Senden fehlgeschl.", String(finalTopic).substring(0,10));
                 setLEDStatus(255, 0, 0); // Rot
                 if (!client.connected()) { lastMQTTReconnectAttempt = 0; reconnect(); }
             }
        }
    }
} // Ende processSerialInput

// --- EEPROM Setup via Serial (von Code 1, angepasst) ---
// ACHTUNG: Diese Funktion ist lang und interaktiv. Sie blockiert, bis
// die Eingabe erfolgt oder ein Timeout eintritt.
void serial_eprom_set() {
    Serial.println("\n===== EEPROM Setup via Serial =====");
    Serial.println("Geben Sie den neuen Wert ein und drücken Sie ENTER.");
    Serial.println("Nur ENTER drücken, um den aktuellen Wert zu behalten.");
    Serial.println("Geben Sie 'ABBRUCH' ein, um abzubrechen.");
    Serial.println("Timeout nach 60 Sekunden Inaktivität pro Feld.");
    Serial.println("-------------------------------------");
    pseudoDisplayMessage("EEPROM Setup", "Via Serial", "Siehe Konsole");

    // Struktur zur Definition der EEPROM-Felder (mit bool flag)
    // Hilft, durch die verschiedenen Einstellungen zu iterieren
    struct EpromField { const char* label; char* storage; size_t size; bool isPassword; bool isBoolFlag; };

    // Temporäre Variable für das bool-Flag, da wir nicht direkt die Adresse von webInterfaceEnabled als char* speichern sollten.
    char webEnabledChar = webInterfaceEnabled ? '1' : '0';

    EpromField fields[] = {
        { "WLAN SSID",        storedSSID,       sizeof(storedSSID),       false, false },
        { "WLAN Passwort",    storedPassword,   sizeof(storedPassword),   true,  false },
        { "MQTT Server",      storedMQTTServer, sizeof(storedMQTTServer), false, false },
        { "MQTT Port",        storedMQTTPort,   sizeof(storedMQTTPort),   false, false },
        { "MQTT DST Topic",   storedDST,        sizeof(storedDST),        false, false },
        { "MQTT SRC (ID)",    storedSRC,        sizeof(storedSRC),        false, false },
        { "OTA Hostname",     storedOTA_name,   sizeof(storedOTA_name),   false, false },
        { "OTA Passwort",     storedOTA_pass,   sizeof(storedOTA_pass),   true,  false },
        { "Web Interface (1=An, 0=Aus)", &webEnabledChar, 2,             false, true } // Größe 2 für char + Nullterminator
    };
    const int fieldCount = sizeof(fields) / sizeof(fields[0]);
    bool changed = false;
    char originalValues[fieldCount][128]; // Backup der String-Werte
    bool originalWebEnabled = webInterfaceEnabled; // Backup des bool-Wertes

    // Backup erstellen
    for(int i=0; i<fieldCount; ++i) {
        if (!fields[i].isBoolFlag) { // Nur für String-Felder
            strncpy(originalValues[i], fields[i].storage, 127); // Kopiere max 127 Zeichen
            originalValues[i][127] = '\0'; // Sicherstellen der Nullterminierung
        }
    }
    // Serielle Puffer leeren
    while (Serial.available() > 0) Serial.read();

    bool aborted = false;
    // Schleife durch alle Felder
    for (int i = 0; i < fieldCount && !aborted; i++) {
        String currentValueStr;
        // Aktuellen Wert für die Anzeige formatieren
        if (fields[i].isBoolFlag) {
            currentValueStr = String(*fields[i].storage); // Nimmt '1' oder '0' aus webEnabledChar
        } else if (fields[i].isPassword && strlen(fields[i].storage) > 0) {
            currentValueStr = "****"; // Passwort nicht anzeigen
        } else {
            currentValueStr = String(fields[i].storage);
        }

        Serial.print(fields[i].label); Serial.print(" ["); Serial.print(currentValueStr); Serial.print("]: ");
        pseudoDisplayMessage("EEPROM Setup", String(fields[i].label).substring(0,10), currentValueStr.substring(0,10), "Eingabe?");

        String input = "";
        unsigned long entryTime = millis();
        // Warten auf Eingabe mit Timeout
        while (!Serial.available() && !aborted) {
            esp_task_wdt_reset(); // Watchdog füttern
            // Andere wichtige Loop-Aufgaben weiterlaufen lassen (falls nicht im Setup-Mode)
            if (!setupMode) { if(client.connected()) client.loop(); ArduinoOTA.handle(); /* ws disabled */ }
            if (millis() - entryTime > 60000) { // 60 Sekunden Timeout
                aborted = true;
                Serial.println("\nTimeout bei der Eingabe.");
                break;
            }
            delay(50); // Kurze Pause
        }
        if(aborted) { pseudoDisplayMessage("EEPROM Setup", "Timeout!", "Abbruch."); break; }

        // Eingabe lesen
        input = Serial.readStringUntil('\n'); input.trim();

        if (input.equalsIgnoreCase("ABBRUCH")) {
            aborted = true;
            Serial.println("Abbruch durch Benutzer.");
            pseudoDisplayMessage("EEPROM Setup", "Abbruch.");
            break;
        }

        // Eingabe verarbeiten, nur wenn etwas eingegeben wurde
        if (input.length() > 0) {
            if (fields[i].isBoolFlag) {
                // Bool-Flag behandeln (webInterfaceEnabled)
                bool newValue = (input == "1");
                if (newValue != (*fields[i].storage == '1')) { // Vergleiche neuen bool mit altem char ('1'/'0')
                    *fields[i].storage = newValue ? '1' : '0'; // Aktualisiere den char ('1' oder '0')
                    Serial.println(newValue ? " -> Neuer Wert: 1 (An)" : " -> Neuer Wert: 0 (Aus)");
                    changed = true;
                } else { Serial.println(" -> Wert unverändert."); }
            } else {
                // String-Felder behandeln
                if (input.compareTo(fields[i].storage) != 0) { // Nur wenn Wert anders ist
                    strncpy(fields[i].storage, input.c_str(), fields[i].size - 1); // Kopieren
                    fields[i].storage[fields[i].size - 1] = '\0'; // Sicherstellen der Nullterminierung
                    Serial.print(" -> Neuer Wert: "); Serial.println(fields[i].isPassword ? "****" : input);
                    changed = true;
                } else { Serial.println(" -> Wert unverändert."); }
            }
        } else { Serial.println(" -> Wert bleibt unverändert (Eingabe war leer)."); }
    } // Ende for-Schleife durch Felder

    // Ergebnis behandeln
    if (aborted) {
        // Originalwerte wiederherstellen
        for(int i=0; i<fieldCount; ++i) {
             if (!fields[i].isBoolFlag) {
                  strncpy(fields[i].storage, originalValues[i], fields[i].size - 1);
                  fields[i].storage[fields[i].size - 1] = '\0';
             }
        }
        webInterfaceEnabled = originalWebEnabled; // Bool-Flag wiederherstellen
        Serial.println("Änderungen verworfen."); delay(2000);
    } else if (changed) {
        // Änderungen speichern
        webInterfaceEnabled = (webEnabledChar == '1'); // Finalen bool-Wert aus char setzen
        Serial.println("\nSpeichere Änderungen und starte neu...");
        pseudoDisplayMessage("EEPROM Setup", "Speichere...", "Neustart...");
        savePreferences(); // Speichert auch das aktualisierte webInterfaceEnabled
        delay(1000);
        ESP.restart();
    } else {
        Serial.println("\nKeine Änderungen vorgenommen.");
        pseudoDisplayMessage("EEPROM Setup", "Keine Änderungen.");
        delay(2000);
    }

    // Normalen LED-Status wiederherstellen, wenn nicht neu gestartet wurde
    if (aborted || !changed) {
        if (!setupMode) {
            if (client.connected()) {
                 setLEDStatus(knownOutputState ? (currentOutput ? 0 : 255) : 255, knownOutputState ? (currentOutput ? 255 : 0) : 255, knownOutputState ? 0 : 255); // G/R/W
            } else {
                 setLEDStatus(255, 0, 0); // Rot
            }
        } else {
            setLEDStatus(0,0,255); // Blau im Setup Mode
        }
    }
} // Ende serial_eprom_set


// ================================================================
// SHELLY PROVISIONING FUNKTIONEN (NEU)
// ================================================================

// Verbindet mit einem WLAN (spezifisch für Shelly Provisioning Prozess)
bool connectToWiFi_ShellyProvisioner(const char* ssid, const char* password, int maxAttempts) {
  Serial.print("Verbinde mit WLAN (Provisioner): ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < maxAttempts) {
    delay(1000); // Längeres Delay für AP-Verbindungsversuche
    Serial.print(".");
    attempts++;
    esp_task_wdt_reset();
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWLAN (Provisioner) verbunden!");
    Serial.print("IP-Adresse des ESP32: ");
    Serial.println(WiFi.localIP());
    return true;
  } else {
    Serial.println("\nFehler beim Verbinden mit WLAN (Provisioner).");
    WiFi.disconnect(false); // Nur aktuelle Verbindung trennen, keine Config löschen
    return false;
  }
}

unsigned long getNextShellyRequestId() {
  return ++shelly_request_id_counter;
}

// Sendet einen RPC-Befehl an den Shelly und gibt die Antwort zurück
String sendShellyRpcCommand(const char* shellyIpAddress, const char* rpcPayload, const char* path = "/rpc", int timeoutMs = 15000) {
    HTTPClient http;
    String fullUrl = "http://" + String(shellyIpAddress) + String(path);

    Serial.print("Sende RPC an: "); Serial.println(fullUrl);
    Serial.print("Payload: "); Serial.println(rpcPayload);

    http.begin(fullUrl);
    http.addHeader("Content-Type", "application/json");
    http.setTimeout(timeoutMs); // WICHTIG: Nutzt den neuen Timeout-Parameter

    int httpCode = http.POST(rpcPayload);
    String responsePayload = "";

    if (httpCode > 0) {
        Serial.printf("[HTTP] POST... Code: %d\n", httpCode);
        responsePayload = http.getString();
        Serial.println("Antwort-Payload:");
        Serial.println(responsePayload);
    } else {
        Serial.printf("[HTTP] POST... fehlgeschlagen, Fehler: %s\n", http.errorToString(httpCode).c_str());
    }

    http.end();
    return responsePayload;
}

bool configureShellyWiFiAndGetIP(const char* currentShellyApIp, const char* targetSsid, const char* targetPassword, char* foundIpBuffer, size_t bufferSize, const char* shelly_ap_ssid_for_connect, const char* shelly_ap_password_for_connect) {
  Serial.println("\n--- Shelly Provisioning Schritt 1: Shelly WLAN konfigurieren (STA aktivieren, AP anlassen für IP-Abfrage) ---");
  strncpy(foundIpBuffer, "", bufferSize); // Puffer leeren

  DynamicJsonDocument wifiConfigDoc(512);
  wifiConfigDoc["id"] = getNextShellyRequestId();
  wifiConfigDoc["method"] = "WiFi.SetConfig";
  wifiConfigDoc["src"] = "esp32-reader-provisioner";
  JsonObject params = wifiConfigDoc.createNestedObject("params");
  JsonObject config = params.createNestedObject("config");
  JsonObject sta = config.createNestedObject("sta");
  sta["ssid"] = targetSsid;
  sta["pass"] = targetPassword;
  sta["enable"] = true;
  JsonObject ap_cfg = config.createNestedObject("ap"); // Umbenennung von 'ap' zu 'ap_cfg' um Konflikt zu vermeiden
  ap_cfg["enable"] = true; // AP vorerst anlassen

  String wifiConfigPayload;
  serializeJson(wifiConfigDoc, wifiConfigPayload);
  String response = sendShellyRpcCommand(currentShellyApIp, wifiConfigPayload.c_str(), "/rpc");

  // Fehlerprüfung für Shelly RPC: Ein leeres JSON-Objekt {} oder "code":0 bedeutet oft Erfolg bei SetConfig
  if (response.indexOf("\"error\"") != -1 && response.indexOf("\"restart_required\":true") == -1 && response.indexOf("\"code\":0") == -1 && response.indexOf("{}") == -1 && response.length() > 2 ) {
    Serial.println("Fehler beim Senden der WiFi-Konfiguration (1). Shelly antwortete mit Fehler.");
     // Kein return false hier, da Shelly manchmal trotz Fehler antwortet aber den Befehl annimmt
  }

  Serial.println("Warte 20 Sekunden, damit Shelly sich mit dem Ziel-WLAN verbinden kann...");
  for(int i=0; i<20; i++){ Serial.print("."); delay(1000); esp_task_wdt_reset(); }
  Serial.println();

  Serial.println("\n--- Shelly Provisioning Schritt 2: IP-Adresse des Shelly im Ziel-WLAN abfragen (via Shelly AP) ---");
  DynamicJsonDocument getStatusDoc(256);
  getStatusDoc["id"] = getNextShellyRequestId();
  getStatusDoc["method"] = "Shelly.GetStatus";
  getStatusDoc["src"] = "esp32-reader-provisioner";
  String getStatusPayload;
  serializeJson(getStatusDoc, getStatusPayload);
  response = sendShellyRpcCommand(currentShellyApIp, getStatusPayload.c_str(), "/rpc");

  DynamicJsonDocument statusResponseDoc(1024);
  DeserializationError error = deserializeJson(statusResponseDoc, response);

  if (error) {
    Serial.print(F("deserializeJson() für Shelly.GetStatus fehlgeschlagen: "));
    Serial.println(error.f_str());
    Serial.println("FEHLER: Die IP-Adresse des Shelly im Heimnetzwerk ist unbekannt. Weitere Konfiguration nicht möglich.");
    return false;
  }

  if (statusResponseDoc.containsKey("result") &&
      statusResponseDoc["result"].containsKey("wifi") &&
      statusResponseDoc["result"]["wifi"].containsKey("sta_ip") &&
      !statusResponseDoc["result"]["wifi"]["sta_ip"].isNull()) {
    const char* sta_ip_cstr = statusResponseDoc["result"]["wifi"]["sta_ip"];
    Serial.print("Shelly meldet Wi-Fi Client IP (sta_ip): ");
    Serial.println(sta_ip_cstr);
    strncpy(foundIpBuffer, sta_ip_cstr, bufferSize - 1);
    foundIpBuffer[bufferSize - 1] = '\0';

    Serial.println("\n--- Shelly Provisioning Schritt 3: Shelly AP deaktivieren (via Shelly AP IP) ---");
    wifiConfigDoc.clear(); // Wiederverwenden des Dokuments
    wifiConfigDoc["id"] = getNextShellyRequestId();
    wifiConfigDoc["method"] = "WiFi.SetConfig";
    wifiConfigDoc["src"] = "esp32-reader-provisioner";
    JsonObject params2 = wifiConfigDoc.createNestedObject("params");
    JsonObject config2 = params2.createNestedObject("config");
    JsonObject ap_cfg2 = config2.createNestedObject("ap"); // Umbenennung
    ap_cfg2["enable"] = false; // AP deaktivieren

    String disableApPayload;
    serializeJson(wifiConfigDoc, disableApPayload);
    sendShellyRpcCommand(currentShellyApIp, disableApPayload.c_str(), "/rpc"); // Immer noch über AP-IP senden
    Serial.println("Befehl zum Deaktivieren des Shelly AP gesendet. Shelly startet möglicherweise neu oder trennt die AP-Verbindung.");
    Serial.println("Warte 10 Sekunden...");
    for(int i=0; i<10; i++){ Serial.print("."); delay(1000); esp_task_wdt_reset(); }
    Serial.println();
    return true;

  } else {
    Serial.println("FEHLER: Wi-Fi sta_ip konnte nicht von Shelly.GetStatus abgerufen werden oder Shelly ist nicht mit dem Ziel-WLAN verbunden.");
    Serial.println("Die IP-Adresse des Shelly im Heimnetzwerk ist unbekannt. Weitere Konfiguration nicht möglich.");
    return false;
  }
}

// GEÄNDERTE VERSION
bool configureShellyMqttOnHomeNetwork(const char* shellyHomeIp, const char* mqtt_server_host, const char* mqtt_server_port_str, const char* mqtt_user, const char* mqtt_password, const char* mqtt_id_prefix, const char* mqtt_client_id) { // NEU: mqtt_client_id hinzugefügt
    Serial.println("\n--- Shelly Provisioning Schritt 5: MQTT auf Shelly konfigurieren (via Heimnetz-IP) ---");
    DynamicJsonDocument mqttConfigDoc(512);
    mqttConfigDoc["id"] = getNextShellyRequestId();
    mqttConfigDoc["method"] = "MQTT.SetConfig";
    mqttConfigDoc["src"] = "esp32-reader-provisioner";
    JsonObject params = mqttConfigDoc.createNestedObject("params");
    JsonObject config = params.createNestedObject("config");
    config["enable"] = true;
    config["server"] = String(mqtt_server_host) + ":" + String(mqtt_server_port_str);
    if (strlen(mqtt_user) > 0) config["user"] = mqtt_user;
    if (strlen(mqtt_password) > 0) config["pass"] = mqtt_password;
    config["topic_prefix"] = mqtt_id_prefix;

    // NEU: Setzt die Client-ID nur, wenn ein Wert übergeben wurde
    if (strlen(mqtt_client_id) > 0) {
        config["client_id"] = mqtt_client_id;
        Serial.printf("Setze explizite MQTT Client-ID für Shelly: %s\n", mqtt_client_id);
    } else {
        Serial.println("Keine explizite MQTT Client-ID für Shelly gesetzt, Shelly verwendet Standard.");
    }

    String mqttConfigPayload;
    serializeJson(mqttConfigDoc, mqttConfigPayload);
    String response = sendShellyRpcCommand(shellyHomeIp, mqttConfigPayload.c_str(), "/rpc");

    DynamicJsonDocument mqttResponseDoc(256);
    DeserializationError error = deserializeJson(mqttResponseDoc, response);
    if (error || (mqttResponseDoc.containsKey("error") && !mqttResponseDoc["error"].isNull()) ) {
        if (response.indexOf("\"restart_required\":true") == -1 && response.indexOf("\"code\":0") == -1 && response.indexOf("{}") == -1 && response.length() > 2) {
            Serial.println("Fehler bei der MQTT-Konfiguration oder Shelly meldet Fehler.");
            if (error) Serial.println(error.f_str());
            return false;
        }
    }
    Serial.println("MQTT-Konfiguration erfolgreich gesendet.");
    if (response.indexOf("restart_required\":true") != -1) {
        Serial.println("Shelly meldet: Neustart für MQTT-Änderungen erforderlich.");
    }
    return true;
}

bool deployMjsScriptToShellyOnHomeNetwork(const char* shellyHomeIp) {
  Serial.println("\n--- Shelly Provisioning Schritt 6: mJS-Skript auf Shelly deployen (via Heimnetz-IP) ---");

  Serial.println("Prüfe/Erstelle mJS Skript-Eintrag...");
  DynamicJsonDocument listScriptDoc(256);
  listScriptDoc["id"] = getNextShellyRequestId();
  listScriptDoc["method"] = "Script.List";
  listScriptDoc["src"] = "esp32-reader-provisioner";
  String listScriptPayload;
  serializeJson(listScriptDoc, listScriptPayload);
  String listResponse = sendShellyRpcCommand(shellyHomeIp, listScriptPayload.c_str(), "/rpc");

  DynamicJsonDocument listResponseDoc(2048);
  DeserializationError listError = deserializeJson(listResponseDoc, listResponse);

  mjsScriptId_for_shelly = -1; // Reset
  if (!listError && listResponseDoc.containsKey("result") && listResponseDoc["result"].containsKey("scripts")) {
    JsonArray scripts = listResponseDoc["result"]["scripts"];
    for (JsonObject script : scripts) {
      if (script.containsKey("name") && strcmp(script["name"], MJS_SCRIPT_NAME_FOR_SHELLY) == 0) {
        mjsScriptId_for_shelly = script["id"];
        Serial.print("Existierendes Skript gefunden mit ID: ");
        Serial.println(mjsScriptId_for_shelly);
        break;
      }
    }
  }

  if (mjsScriptId_for_shelly == -1) {
    Serial.println("Skript nicht gefunden, erstelle neues...");
    DynamicJsonDocument createScriptDoc(256);
    createScriptDoc["id"] = getNextShellyRequestId();
    createScriptDoc["method"] = "Script.Create";
    createScriptDoc["src"] = "esp32-reader-provisioner";
    JsonObject paramsCreate = createScriptDoc.createNestedObject("params");
    paramsCreate["name"] = MJS_SCRIPT_NAME_FOR_SHELLY;

    String createScriptPayload;
    serializeJson(createScriptDoc, createScriptPayload);
    String createResponse = sendShellyRpcCommand(shellyHomeIp, createScriptPayload.c_str(), "/rpc");

    DynamicJsonDocument createResponseDoc(256);
    DeserializationError createError = deserializeJson(createResponseDoc, createResponse);
    if (createError || !createResponseDoc.containsKey("result") || !createResponseDoc["result"].containsKey("id")) {
      Serial.println("Fehler beim Erstellen des Skripts.");
      if(createError) Serial.println(createError.f_str());
      return false;
    }
    mjsScriptId_for_shelly = createResponseDoc["result"]["id"];
    Serial.print("Skript erfolgreich erstellt mit ID: ");
    Serial.println(mjsScriptId_for_shelly);
  }

  Serial.println("Lade mJS Skript-Code hoch...");
  const int chunkSize = 1800; // Etwas kleiner zur Sicherheit wegen JSON Overhead
  int scriptLength = strlen_P(MJS_SCRIPT_FOR_SHELLY);
  bool firstChunk = true;

  for (int offset = 0; offset < scriptLength; offset += chunkSize) {
    Serial.print("Sende Chunk, Offset: "); Serial.print(offset);
    Serial.print(", Länge: "); Serial.println(min(chunkSize, scriptLength - offset));
    esp_task_wdt_reset();

    DynamicJsonDocument putCodeDoc(chunkSize + 512); // Genug Platz für JSON + Chunk
    putCodeDoc["id"] = mjsScriptId_for_shelly; // Hier die ID des Skripts, nicht die Request-ID

    char chunkBuffer[chunkSize + 1];
    strncpy_P(chunkBuffer, MJS_SCRIPT_FOR_SHELLY + offset, chunkSize);
    chunkBuffer[min(chunkSize, scriptLength - offset)] = '\0';

    putCodeDoc["code"] = chunkBuffer;
    putCodeDoc["append"] = !firstChunk;

    String putCodePayload;
    serializeJson(putCodeDoc, putCodePayload);

    // WICHTIG: Der Pfad für Script.PutCode ist anders!
    String putCodeResponse = sendShellyRpcCommand(shellyHomeIp, putCodePayload.c_str(), "/rpc/Script.PutCode");

    DynamicJsonDocument putCodeResponseDoc(256);
    DeserializationError putCodeError = deserializeJson(putCodeResponseDoc, putCodeResponse);
    if (putCodeError || (putCodeResponseDoc.containsKey("error") && !putCodeResponseDoc["error"].isNull()) ) {
      if(putCodeResponse.indexOf("{}") == -1 && putCodeResponse.length() > 2) {
          Serial.println("Fehler beim Hochladen des Skript-Chunks.");
          if(putCodeError) Serial.println(putCodeError.f_str());
          return false;
      }
    }
    firstChunk = false;
    delay(200); // Kurze Pause zwischen Chunks
  }
  Serial.println("Skript-Code erfolgreich hochgeladen.");
  esp_task_wdt_reset();

  Serial.println("Aktiviere mJS-Skript...");
  DynamicJsonDocument enableScriptDoc(256);
  enableScriptDoc["id"] = getNextShellyRequestId(); // Request ID
  enableScriptDoc["method"] = "Script.SetConfig";
  enableScriptDoc["src"] = "esp32-reader-provisioner";
  JsonObject paramsEnable = enableScriptDoc.createNestedObject("params");
  paramsEnable["id"] = mjsScriptId_for_shelly; // ID des Skripts
  JsonObject configEnable = paramsEnable.createNestedObject("config");
  configEnable["enable"] = true;

  String enableScriptPayload;
  serializeJson(enableScriptDoc, enableScriptPayload);
  String enableResponse = sendShellyRpcCommand(shellyHomeIp, enableScriptPayload.c_str(), "/rpc");

  DynamicJsonDocument enableResponseDoc(256);
  DeserializationError enableError = deserializeJson(enableResponseDoc, enableResponse);
  if (enableError || (enableResponseDoc.containsKey("error") && !enableResponseDoc["error"].isNull())) {
    if (enableResponse.indexOf("\"restart_required\":true") == -1 && enableResponse.indexOf("\"code\":0") == -1 && enableResponse.indexOf("{}") == -1 && enableResponse.length() > 2) {
        Serial.println("Fehler beim Aktivieren des Skripts.");
        if(enableError) Serial.println(enableError.f_str());
        return false;
    }
  }
  Serial.println("mJS-Skript erfolgreich aktiviert.");
  return true;
}

// NEUE FUNKTION: Deaktiviert Bluetooth auf dem Shelly, bevor er neu startet.
bool disableShellyBluetoothOnHomeNetwork(const char* shellyHomeIp) {
    Serial.println("\n--- Shelly Provisioning Schritt 6.5: Bluetooth deaktivieren (via Heimnetz-IP) ---");
    pseudoDisplayMessage("Shelly Prov.", "Deaktiviere BT...");

    DynamicJsonDocument bleConfigDoc(256); // Klein genug für diesen Befehl
    bleConfigDoc["id"] = getNextShellyRequestId();
    bleConfigDoc["method"] = "Ble.SetConfig";
    bleConfigDoc["src"] = "esp32-reader-provisioner";
    JsonObject params = bleConfigDoc.createNestedObject("params");
    JsonObject config = params.createNestedObject("config");
    config["enable"] = false; // Bluetooth AUSschalten

    String bleConfigPayload;
    serializeJson(bleConfigDoc, bleConfigPayload);
    String response = sendShellyRpcCommand(shellyHomeIp, bleConfigPayload.c_str(), "/rpc");

    // Einfache Erfolgsprüfung: Wenn die Antwort keinen expliziten Fehler enthält, nehmen wir Erfolg an.
    // Shelly antwortet auf SetConfig oft mit einem leeren Objekt {} bei Erfolg.
    if (response.indexOf("\"error\"") != -1) {
        Serial.println("WARNUNG: Problem beim Senden des Befehls zum Deaktivieren von Bluetooth.");
        Serial.print("Antwort: "); Serial.println(response);
        return false; // Man könnte hier auch true zurückgeben und nur warnen.
    }

    Serial.println("Befehl zum Deaktivieren von Bluetooth erfolgreich gesendet.");
    return true;
}

bool rebootShellyOnHomeNetwork(const char* shellyHomeIp) {
  Serial.println("\n--- Shelly Provisioning Schritt 7: Shelly neustarten (via Heimnetz-IP) ---");
  DynamicJsonDocument rebootDoc(128);
  rebootDoc["id"] = getNextShellyRequestId();
  rebootDoc["method"] = "Shelly.Reboot";
  rebootDoc["src"] = "esp32-reader-provisioner";

  String rebootPayload;
  serializeJson(rebootDoc, rebootPayload);
  String response = sendShellyRpcCommand(shellyHomeIp, rebootPayload.c_str(), "/rpc");

  // Erfolg, wenn Antwort "rebooted":true enthält oder leer ist ({}).
  if (response.indexOf("rebooted\":true") != -1 || response.indexOf("{}") != -1 || response.length() <=2 ) {
    Serial.println("Shelly Neustart-Befehl erfolgreich gesendet.");
    return true;
  } else {
    Serial.println("Problem beim Senden des Neustart-Befehls, aber Shelly startet evtl. trotzdem neu.");
    Serial.print("Antwort: "); Serial.println(response);
    return false; // Strikte Prüfung
  }
}

bool rebootShellyAndWait(const char* shellyIp, int timeoutSeconds = 60) {
    Serial.println("Sende Neustart-Befehl, deaktiviere Watchdog und warte auf Wiederverbindung...");
    pseudoDisplayMessage("Shelly Reboot", "Warte...", shellyIp);
    
    // WICHTIG: Watchdog für diesen blockierenden Vorgang deaktivieren
    esp_task_wdt_delete(NULL);
    Serial.println("Watchdog temporär deaktiviert.");

    // Neustart-Befehl senden
    DynamicJsonDocument rebootDoc(128);
    rebootDoc["id"] = getNextShellyRequestId();
    rebootDoc["method"] = "Shelly.Reboot";
    String rebootPayload;
    serializeJson(rebootDoc, rebootPayload);
    sendShellyRpcCommand(shellyIp, rebootPayload.c_str(), "/rpc", 5000); // Kurzer Timeout für den Reboot-Befehl selbst

    Serial.printf("Warte bis zu %d Sekunden, bis das Gerät wieder online ist...\n", timeoutSeconds);
    unsigned long startTime = millis();
    bool deviceIsBack = false;

    while (millis() - startTime < (unsigned long)timeoutSeconds * 1000) {
        delay(4000); // Prüfintervall
        Serial.print(".");

        // Ping-Versuch mit Shelly.GetStatus und sehr kurzem Timeout (2s)
        String response = sendShellyRpcCommand(shellyIp, "{\"id\":99, \"method\":\"Shelly.GetStatus\"}", "/rpc", 2000);
        if (!response.isEmpty() && response.indexOf("\"error\"") == -1) {
            Serial.println("\nGerät ist wieder online!");
            pseudoDisplayMessage("Shelly Reboot", "Wieder online!", shellyIp);
            delay(3000); // Zusätzliche Wartezeit, damit alle Dienste starten
            deviceIsBack = true;
            break; // Schleife verlassen
        }
    }
    
    if (!deviceIsBack) {
        Serial.println("\nGerät kam nicht innerhalb des Zeitlimits online.");
        pseudoDisplayMessage("Shelly Reboot", "Timeout!", shellyIp);
    }

    // WICHTIG: Watchdog in jedem Fall wieder aktivieren
    esp_task_wdt_add(NULL);
    Serial.println("Watchdog reaktiviert.");
    
    return deviceIsBack;
}

bool configurePro3EMAddon(const char* shellyHomeIp) {
    Serial.println("\n--- Starte Konfiguration für Shelly Pro 3EM Switch Add-on ---");
    pseudoDisplayMessage("Shelly Prov.", "Pro 3EM Add-on...");
    
    // Schritt 1: Prüfe und setze den Add-on-Typ auf "prooutput"
    Serial.println("1. Prüfe Add-on-Typ...");
    String getConfigResponse = sendShellyRpcCommand(shellyHomeIp, "{\"id\":1, \"method\":\"Sys.GetConfig\"}", "/rpc");
    DynamicJsonDocument sysConfigDoc(1024);
    if (deserializeJson(sysConfigDoc, getConfigResponse) == DeserializationError::Ok && 
        sysConfigDoc["result"]["device"]["addon_type"] != "prooutput") {
        
        Serial.println("Add-on-Typ ist nicht 'prooutput'. Setze ihn jetzt...");
        pseudoDisplayMessage("Shelly Prov.", "Setze Add-on Typ");
        const char* setAddonPayload = "{\"id\":2, \"method\":\"Sys.SetConfig\", \"params\":{\"config\":{\"device\":{\"addon_type\":\"prooutput\"}}}}";
        sendShellyRpcCommand(shellyHomeIp, setAddonPayload, "/rpc");
        
        if (!rebootShellyAndWait(shellyHomeIp)) return false; // Neustart erforderlich und abwarten
    } else {
        Serial.println("Add-on-Typ ist bereits 'prooutput' oder konnte nicht geprüft werden.");
    }
    esp_task_wdt_reset();

    // Schritt 2: Prüfe, ob "switch:100" existiert und füge es ggf. hinzu
    Serial.println("2. Prüfe, ob 'switch:100' existiert...");
    String getStatusResponse = sendShellyRpcCommand(shellyHomeIp, "{\"id\":3, \"method\":\"Shelly.GetStatus\"}", "/rpc");
    if (getStatusResponse.indexOf("switch:100") == -1) {
        Serial.println("'switch:100' nicht gefunden. Füge Peripheriegerät hinzu...");
        pseudoDisplayMessage("Shelly Prov.", "Füge Switch hinzu");
        const char* addPeripheralPayload = "{\"id\":4, \"method\":\"ProOutputAddon.AddPeripheral\", \"params\":{\"type\":\"digital_out\"}}";
        sendShellyRpcCommand(shellyHomeIp, addPeripheralPayload, "/rpc");
        
        if (!rebootShellyAndWait(shellyHomeIp)) return false; // Erneuter Neustart erforderlich
    } else {
        Serial.println("'switch:100' existiert bereits.");
    }
    esp_task_wdt_reset();

    // Schritt 3: Endgültige Überprüfung
    Serial.println("3. Endgültige Überprüfung...");
    String finalStatusResponse = sendShellyRpcCommand(shellyHomeIp, "{\"id\":5, \"method\":\"Shelly.GetStatus\"}", "/rpc");
    if (finalStatusResponse.indexOf("switch:100") != -1) {
        Serial.println("ERFOLG: 'switch:100' ist jetzt auf dem Gerät vorhanden.");
        pseudoDisplayMessage("Shelly Prov.", "Add-on OK!");
        return true;
    } else {
        Serial.println("FEHLER: 'switch:100' konnte nicht erstellt werden.");
        pseudoDisplayMessage("Shelly Prov.", "Add-on FEHLER!");
        return false;
    }
}

// ================================================================
// NEUE FUNKTION: Sendet den Status des Provisioning-Prozesses
// ================================================================
void sendProvisioningStatus(bool isBusy, const char* type, bool success) {
    // Diese Funktion kann aufgerufen werden, nachdem der Client wieder verbunden ist.
    if (!client.connected()) {
        Serial.printf("Kann Provisioning-Status (%s) nicht senden, MQTT nicht verbunden.\n", type);
        return;
    }

    DynamicJsonDocument statusDoc(512);
    buildBaseMqttJson(statusDoc); // Fügt Standard-Infos wie src, device_ip hinzu
    statusDoc["method"] = "provisioning_status";
    
    JsonObject params = statusDoc["params"];
    params["busy"] = isBusy;
    params["provisioning_type"] = type;

    // Nur bei der "fertig"-Nachricht den Erfolgsstatus hinzufügen
    if (!isBusy) {
        params["success"] = success;
        params["message"] = String("Provisioning for '") + type + (success ? "' has finished successfully." : "' has finished with errors.");
    } else {
        params["message"] = String("Provisioning for '") + type + "' has started.";
    }
    
    String output;
    serializeJson(statusDoc, output);

    char finalTopic[256];
    snprintf(finalTopic, sizeof(finalTopic), "%s", storedDST);

    if (client.publish(finalTopic, output.c_str())) {
        Serial.printf("Provisioning-Status gesendet: busy=%s, type=%s\n", isBusy ? "true" : "false", type);
        sendWsMqttMessage("outgoing", finalTopic, output);
    } else {
        Serial.println("FEHLER beim Senden des Provisioning-Status.");
    }
}
bool handleShellyProvisioning(JsonObject& shellyParams) {
    String p_shelly_ap_ssid = shellyParams["shelly_ap_ssid"] | "";
    String p_shelly_ap_password = shellyParams["shelly_ap_password"] | "";
    String p_shelly_ap_ip_fixed = shellyParams["shelly_ap_ip"] | "192.168.33.1";
    String p_target_wifi_ssid = shellyParams["target_wifi_ssid"] | "";
    String p_target_wifi_password = shellyParams["target_wifi_password"] | "";
    String p_mqtt_server = shellyParams["mqtt_server"] | "";
    String p_mqtt_port_str = shellyParams["mqtt_port"] | "";
    String p_mqtt_user = shellyParams["mqtt_user"] | "";
    String p_mqtt_password = shellyParams["mqtt_password"] | "";
    String p_mqtt_id_prefix = shellyParams["mqtt_id_prefix"] | "";
    String p_shelly_client_id = shellyParams["shelly_type_hint"] | "";

    char shellyHomeNetworkIp[16] = "";
    bool provisioning_success = false;

    if (p_shelly_ap_ssid.isEmpty() || p_target_wifi_ssid.isEmpty() || p_mqtt_server.isEmpty() || p_mqtt_port_str.isEmpty() || p_mqtt_id_prefix.isEmpty()) {
        Serial.println("FEHLER: Wichtige Parameter für Shelly Provisioning fehlen.");
        pseudoDisplayMessage("Shelly Prov.", "Param Fehler!", "Abbruch.");
        return false;
    }

    Serial.println("Starte Shelly Provisionierungssequenz...");
    pseudoDisplayMessage("Shelly Prov.", "Start...", p_shelly_ap_ssid.substring(0, 10));
    setLEDStatus(0, 0, 255);

    if (client.connected()) { // Nur senden, wenn eine Verbindung besteht
        sendProvisioningStatus(true, "Shelly");
    }

    if (client.connected()) { client.disconnect(); Serial.println("ESP32 MQTT getrennt."); }
    WiFi.disconnect(true);
    delay(1000);
    WiFi.mode(WIFI_STA);
    Serial.println("ESP32 WLAN getrennt.");
    esp_task_wdt_reset();

    do { // Using a do-while(false) loop to allow for easy exit with 'break'
        if (!connectToWiFi_ShellyProvisioner(p_shelly_ap_ssid.c_str(), p_shelly_ap_password.c_str(), 30)) {
            Serial.println("Konnte nicht mit Shelly AP verbinden. Breche Provisionierung ab.");
            pseudoDisplayMessage("Shelly Prov.", "Shelly AP Fail", "Reconnect Master");
            break;
        }
        esp_task_wdt_reset();

        if (!configureShellyWiFiAndGetIP(p_shelly_ap_ip_fixed.c_str(), p_target_wifi_ssid.c_str(), p_target_wifi_password.c_str(), shellyHomeNetworkIp, sizeof(shellyHomeNetworkIp), p_shelly_ap_ssid.c_str(), p_shelly_ap_password.c_str())) {
            Serial.println("FEHLER: Shelly WLAN-Konfiguration oder IP-Ermittlung fehlgeschlagen.");
            pseudoDisplayMessage("Shelly Prov.", "Shelly IP Fail", "Reconnect Master");
            break;
        }
        Serial.print("Shelly IP im Heimnetzwerk ermittelt: "); Serial.println(shellyHomeNetworkIp);
        esp_task_wdt_reset();

        Serial.println("Shelly Prov: Trenne ESP32 vom Shelly AP.");
        WiFi.disconnect(true);
        delay(1000);
        WiFi.mode(WIFI_STA);

        Serial.println("Shelly Prov: Verbinde ESP32 mit dem eigenen Heimnetzwerk...");
        pseudoDisplayMessage("Shelly Prov.", "Reconnect Master", "Zu Heim-WLAN...");
        setup_wifi();
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("FEHLER: ESP32 konnte sich nicht mit dem eigenen Heimnetzwerk verbinden.");
            pseudoDisplayMessage("Shelly Prov.", "Master WLAN Fail", "ENDE");
            break;
        }
        Serial.print("ESP32 erfolgreich mit eigenem Heimnetzwerk verbunden. IP: "); Serial.println(WiFi.localIP());
        esp_task_wdt_reset();
        
        Serial.println("Warte 15 Sekunden, bis Shelly im Heimnetzwerk erreichbar ist...");
        pseudoDisplayMessage("Shelly Prov.", "Warte auf Shelly", shellyHomeNetworkIp);
        for (int i = 0; i < 15; i++) { Serial.print("."); delay(1000); esp_task_wdt_reset(); }
        Serial.println();

        if (!configureShellyMqttOnHomeNetwork(shellyHomeNetworkIp, p_mqtt_server.c_str(), p_mqtt_port_str.c_str(), p_mqtt_user.c_str(), p_mqtt_password.c_str(), p_mqtt_id_prefix.c_str(), p_shelly_client_id.c_str())) {
            Serial.println("WARNUNG: Shelly MQTT-Konfiguration fehlgeschlagen.");
            pseudoDisplayMessage("Shelly Prov.", "Shelly MQTT Fail", "Trotzdem weiter...");
        }
        esp_task_wdt_reset();

        if (!deployMjsScriptToShellyOnHomeNetwork(shellyHomeNetworkIp)) {
            Serial.println("WARNUNG: Deployment des mJS-Skripts fehlgeschlagen.");
            pseudoDisplayMessage("Shelly Prov.", "Script Fail", "Trotzdem weiter...");
        }

        bool isPro3EM = false;
        Serial.println("\n--- Shelly Provisioning: Gerätemodell prüfen ---");
        String infoResponse = sendShellyRpcCommand(shellyHomeNetworkIp, "{\"id\":100, \"method\":\"Shelly.GetDeviceInfo\"}", "/rpc");
        DynamicJsonDocument infoResponseDoc(1024);
        if (deserializeJson(infoResponseDoc, infoResponse) == DeserializationError::Ok && infoResponseDoc.containsKey("result")) {
            const char* model = infoResponseDoc["result"]["model"] | "unknown";
            Serial.printf("Shelly meldet Modell: %s\n", model);
            if (strcmp(model, "SPS3EM-01") == 0 || strcmp(model, "SPEM-003CEBEU") == 0) {
                Serial.println("Gerät als Shelly Pro 3EM identifiziert. Starte Add-on Konfiguration.");
                isPro3EM = true;
                if (!configurePro3EMAddon(shellyHomeNetworkIp)) {
                    Serial.println("WARNUNG: Konfiguration des Pro 3EM Add-ons ist fehlgeschlagen.");
                }
            }
        } else {
            Serial.println("WARNUNG: Gerätemodell konnte nicht ermittelt werden.");
        }
        
        // Finales Deaktivieren von BT und Neustart nur für NICHT-Pro3EM-Geräte,
        // da die Pro3EM-Funktion ihre eigenen Neustarts durchführt.
        if (!isPro3EM) {
            Serial.println("\n--- Shelly Provisioning: Finale Schritte für Nicht-Pro3EM Gerät ---");
            if (!disableShellyBluetoothOnHomeNetwork(shellyHomeNetworkIp)) {
                Serial.println("WARNUNG: Deaktivieren von Bluetooth ist fehlgeschlagen.");
            }
            esp_task_wdt_reset();
            if (rebootShellyOnHomeNetwork(shellyHomeNetworkIp)) {
                 Serial.println("Shelly Neustart erfolgreich initiiert.");
            } else {
                 Serial.println("WARNUNG: Shelly Neustart möglicherweise fehlgeschlagen.");
            }
        }
        
        provisioning_success = true; // Wenn wir hier ankommen, war der Hauptprozess erfolgreich

    } while (false);
    // --- Wiederherstellung des Master-Status ---
    Serial.println("Shelly Provisionierungssequenz beendet. Stelle Status des Masters wieder her...");
    if (WiFi.status() != WL_CONNECTED) {
        setup_wifi();
    }
    if (WiFi.status() == WL_CONNECTED) {
        lastMQTTReconnectAttempt = 0;
        reconnect();
    } else {
        setLEDStatus(255, 0, 0);
        provisioning_success = false;
    }
    
    // Kurzes visuelles Feedback zum Gesamtergebnis
    if (provisioning_success) { setLEDStatus(0,255,0); delay(1500); } 
    else { setLEDStatus(255,0,0); delay(1500); }

    // Normalen LED-Status wiederherstellen
    if (client.connected()) {
        if (!knownOutputState) { setLEDStatus(255, 255, 255); }
        else { setLEDStatus(currentOutput ? 0 : 255, currentOutput ? 255 : 0, 0); }
    } else {
        setLEDStatus(255, 0, 0);
    }
    
    Serial.printf("Endergebnis der Provisionierung: %s\n", provisioning_success ? "ERFOLGREICH" : "FEHLGESCHLAGEN");
    sendProvisioningStatus(false, "Shelly", provisioning_success);
    return provisioning_success;
}

// ================================================================
// ENDE SHELLY PROVISIONING FUNKTIONEN
// ================================================================

// Ende des Codes