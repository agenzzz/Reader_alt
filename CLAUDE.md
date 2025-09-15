# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build and Development Commands

This project uses PlatformIO with the pioarduino platform for ESP32-C6 support:

```bash
# Build the project
py -m platformio run

# Upload firmware to ESP32-C6 (COM9)
py -m platformio run --target upload

# Monitor serial output (auto-detects port)
py -m platformio device monitor --baud 115200

# Alternative: Manual port specification if needed
# Windows: py -m platformio device monitor --port COM9 --baud 115200
# macOS:   py -m platformio device monitor --port /dev/cu.usbmodem101 --baud 115200
# Linux:   py -m platformio device monitor --port /dev/ttyUSB0 --baud 115200

# Upload and immediately start monitoring
py -m platformio run --target upload --target monitor

# Clean build artifacts
py -m platformio run --target clean
```

## Development Environment Setup

### Prerequisites for New Development Machine

## **Understanding the Development Stack**

This project uses a **3-layer architecture** for ESP32-C6 development:

```
┌─────────────────────────────────────┐
│     pioarduino IDE Extension        │  ← VS Code Interface Layer
├─────────────────────────────────────┤
│     pioarduino Platform             │  ← Custom ESP32-C6 Platform Layer
├─────────────────────────────────────┤
│     PlatformIO Core                 │  ← Build Engine Layer
└─────────────────────────────────────┘
```

### **Layer 1: PlatformIO Core (Build Engine)**
- **What:** Universal build system for embedded development
- **Role:** Compiles code, manages libraries, uploads firmware
- **Why needed:** Foundation that everything else runs on

### **Layer 2: pioarduino Platform (ESP32-C6 Optimization)**
- **What:** **P**eople **I**nitiated **O**ptimized **Arduino** Platform
- **Role:** Replaces standard ESP32 platform with enhanced version
- **Key Features:**
  - Optimized toolchains for ESP32-C6
  - Extended Arduino Framework (3.3.0) + ESP-IDF (5.4.1)
  - 200+ ESP32 board variants
  - "Hybrid Compile" capabilities
  - Community-driven enhancements
- **How it works:** Downloaded automatically via platformio.ini URL

### **Layer 3: pioarduino IDE Extension (Development Interface)**
- **What:** VS Code extension specifically for pioarduino platform
- **Role:** Provides IDE integration, IntelliSense, debugging tools
- **Why not standard PlatformIO IDE:** Enhanced features for pioarduino platform

## **Installation Requirements**

**1. Python Installation**
- Install Python 3.10+ from [python.org](https://python.org) (pioarduino requirement)
- Ensure pip is included (automatic with Python installer)
- Verify installation: `python --version` and `pip --version`

**2. PlatformIO Core Installation**
```bash
# Install PlatformIO Core via pip
pip install platformio

# Verify installation
pio --version
```

**3. VS Code Setup (Required IDE)**
- Install [Visual Studio Code](https://code.visualstudio.com/)
- Install extensions:
  - **pioarduino IDE** (essential - provides platform-specific features)
  - **C/C++** by Microsoft (for IntelliSense)
  - **Serial Monitor** (optional, for debugging)

**Important:** Do NOT install standard "PlatformIO IDE" extension - use "pioarduino IDE" instead for full ESP32-C6 support.

**4. Automatic Platform Download**
- pioarduino platform downloads automatically on first build
- Configured via `platform = https://github.com/pioarduino/platform-espressif32/releases/download/54.03.20/platform-espressif32.zip`
- No manual installation needed

**5. Hardware Requirements**
- ESP32-C6 DevKit Board with integrated USB-Serial/JTAG interface
- Standard USB-A to USB-C cable
- **No additional drivers required** - ESP32-C6 uses native USB-Serial/JTAG

**5. Project Setup**
```bash
# Clone repository
git clone <repository-url>
cd NFC_Reader

# First build (automatically installs dependencies)
py -m platformio run

# Check connected devices
py -m platformio device list

# Note: Ports are auto-detected cross-platform
# Windows: COMx, macOS: /dev/cu.usbmodem*, Linux: /dev/ttyUSB*
# No manual port configuration needed in platformio.ini
```

**6. First Build & Upload Test**
```bash
# Build project
py -m platformio run

# Upload to ESP32-C6 (ensure device is connected)
py -m platformio run --target upload

# Monitor serial output (auto-detects port)
py -m platformio device monitor --baud 115200

# Alternative: Manual port specification if needed
# Windows: py -m platformio device monitor --port COM9 --baud 115200
# macOS:   py -m platformio device monitor --port /dev/cu.usbmodem101 --baud 115200
# Linux:   py -m platformio device monitor --port /dev/ttyUSB0 --baud 115200
```

**7. Cross-Platform Port Handling**

PlatformIO automatically detects connected ESP32-C6 devices across all platforms:
- **Windows:** COMx (e.g., COM9, COM3)
- **macOS:** /dev/cu.usbmodem* (e.g., /dev/cu.usbmodem101)
- **Linux:** /dev/ttyUSB* or /dev/ttyACM* (e.g., /dev/ttyUSB0)

**Manual Port Override (if needed):**
Create `platformio_override.ini` (ignored by Git):
```ini
[env:esp32-c6-devkitc-1]
upload_port = COM9        ; Windows
; upload_port = /dev/cu.usbmodem101  ; macOS
; upload_port = /dev/ttyUSB0         ; Linux
monitor_port = ${this.upload_port}
```

**8. Troubleshooting**
- If port not detected: Run `py -m platformio device list` to see available devices
- If upload fails: Press BOOT button on ESP32-C6 during upload if needed
- If build fails: Ensure Python and PlatformIO are in PATH
- Multiple devices: Use `--upload-port` flag to specify exact port

## Architecture Overview

This is an ESP32-C6 based NFC reader with integrated WiFi captive portal and E-Paper display. The system operates as a standalone NFC tag reader with visual feedback.

### Core Components

**NFC Communication**
- UART-based NFC module communication on pins 2 (RX) and 22 (TX) at 115200 baud
- Automatic NFC module reset via ESP timer with configurable timing
- ISO14443A UID extraction from NFC responses
- Minimum 500ms gap between UID reads to prevent spam

**WiFi Access Point & Web Interface**
- Creates AP named "Magister_Test_XXXX" (XXXX = last 4 digits of MAC)
- Captive portal on 192.168.4.1 redirecting all DNS queries
- Web interface shows current counter, allows ping testing, and displays device info
- Counter increment via UP button (pin 18) with debouncing

**Visual Feedback System**
- 2x WS2812 LEDs on pin 5:
  - LED[0] = RIGHT LED: NFC status (green/red), flashes purple on button press
  - LED[1] = LEFT LED: HTTP ping status (blue), normally off
- E-Paper display (213" KS) on SPI with 13-step animation cycle
- Display shows current counter value and animates continuously
- Buzzer on pin 8 for audio feedback

**Hardware Configuration**
```
NFC: RX=2, TX=22, RESET=20
LEDs: WS2812 on pin 5 (2 LEDs)
Buttons: UP=18, DOWN=23
E-Paper SPI: SCK=21, MOSI=19, CS=6, DC=10, RESET=7, BUSY=11
Buzzer: pin 8
```

### Platform Requirements

Uses pioarduino platform (ESP32-C6 Arduino 3.3.0 + ESP-IDF 5.4.1):
- Custom platform URL in platformio.ini
- Network library include path fix required for WiFi compilation
- USB-Serial/JTAG mode enabled for programming and debugging

### 8MB Flash Configuration (Custom Board)

**Hardware:** ESP32-C6-WROOM-1 with 8MB Flash on custom PCB
**Board Definition:** Uses `esp32-c6-devkitc-1` (pin-compatible)
**Partition Table:** `default_8MB.csv` for full 8MB utilization

**Flash Memory Layout (8MB):**
```
┌─────────────────────────────────────────────────┐
│ Bootloader      │   32 KB   │ 0x000000          │
│ Partition Table │    4 KB   │ 0x008000          │
│ NVS (Settings)  │   20 KB   │ 0x009000          │
│ OTA Data        │    8 KB   │ 0x00E000          │
├─────────────────────────────────────────────────┤
│ App0 (Primary)  │  3.19 MB  │ 0x010000  ← CODE  │
│ App1 (OTA)      │  3.19 MB  │ 0x340000          │
├─────────────────────────────────────────────────┤
│ SPIFFS (Files)  │  1.50 MB  │ 0x670000          │
│ CoreDump        │   64 KB   │ 0x7F0000          │
└─────────────────────────────────────────────────┘
Total: 8.00 MB
```

**Partition Functions:**
- **App0/App1:** Dual app partitions enable OTA (Over-The-Air) firmware updates
- **SPIFFS:** File storage for web interface assets, configuration files, logs
- **NVS:** Non-volatile storage for WiFi credentials and persistent settings
- **OTA Data:** Manages which app partition is currently active
- **CoreDump:** Crash dumps for debugging system failures

**Alternative Partition Schemes:**
- `max_app_8MB.csv` - Single 7.87 MB app (no OTA, no SPIFFS)
- `large_spiffs_8MB.csv` - Smaller apps (1.94 MB each), large SPIFFS (5.4 MB)
- `tinyuf2-partitions-8MB.csv` - UF2 bootloader support for drag-and-drop flashing

**Partition Configuration:**
```ini
[env]
board_build.partitions = default_8MB.csv
```

### Flash Memory Usage Analysis

**Reliable Flash Usage Check:**
```bash
# Check actual firmware size (what gets uploaded to ESP32)
ls -lh .pio/build/emv_test/firmware.bin
ls -lh .pio/build/main/firmware.bin
ls -lh .pio/build/display_test/firmware.bin

# Shows exact binary size uploaded to flash
```

**Flash Capacity Overview:**
- **Total Available:** 3.19 MB (from 8MB flash with default_8MB.csv)
- **Typical Usage:** 1-2 MB for complex projects with WiFi/Display
- **Free Space:** Usually 1-2 MB remaining for additional features

**Example Flash Usage:**
```
Environment     Binary Size    Flash Usage    Free Space
emv_test        1.1 MB        34.5%          65.5% (2.1 MB)
main            ~300 KB       9%             91% (2.9 MB)
display_test    ~350 KB       11%            89% (2.8 MB)
```

**Memory Usage Guidelines:**
- **WiFi + WebServer:** ~400-500 KB (unavoidable for network features)
- **Display Libraries:** ~50-100 KB
- **FastLED:** ~50-100 KB
- **Your Code:** Typically 50-200 KB
- **ESP32 Framework:** ~500-800 KB base system

**When to Worry:**
- Above 80% (2.5 MB) - Consider optimization
- Above 90% (2.9 MB) - Serious optimization needed
- Below 50% (1.6 MB) - Plenty of room for features

### Key Libraries

- **FastLED**: WS2812 LED control
- **WiFi/WebServer**: Access point and HTTP server
- **DNSServer**: Captive portal DNS redirection
- **Pervasive_Wide_Small**: E-Paper display driver
- **Adafruit GFX**: Graphics primitives for display

The main loop handles NFC reading, button input, LED updates, web server requests, and display animation in a non-blocking manner.

## Multi-Environment Development Setup

This project uses **multiple PlatformIO environments** for different testing scenarios. This allows quick switching between test codes without manual file management.

### Environment Structure

The project contains **3 separate test environments**:

```
src/
├── main.cpp        # Hardware-Test (LED Blink, Button Test)
├── emv_test.cpp    # Vollständiger NFC/Display/WiFi Code
└── display_test.cpp # Isolierter Display-Test
```

### Environment Configuration (platformio.ini)

The `platformio.ini` uses a **shared configuration** approach:

```ini
[env]  # ← Gemeinsame Einstellungen für alle Environments
platform = https://github.com/pioarduino/platform-espressif32/...
board = esp32-c6-devkitc-1
framework = arduino
# ... weitere gemeinsame Einstellungen

[env:main]                # Hardware-Test Environment
build_src_filter = +<*> -<emv_test.cpp> -<display_test.cpp>

[env:emv_test]           # Vollständiger Code Environment
build_src_filter = +<*> -<main.cpp> -<display_test.cpp>

[env:display_test]       # Display-Test Environment
build_src_filter = +<*> -<main.cpp> -<emv_test.cpp>
```

**Wichtig:** `build_src_filter` bestimmt welche .cpp Dateien kompiliert werden:
- `+<*>` = Alle Dateien einschließen
- `-<datei.cpp>` = Spezifische Datei ausschließen

### Environment Usage

**Build & Upload Commands:**

```bash
# Hardware-Test (LEDs, Buttons, Buzzer)
python3 -m platformio run -e main --target upload

# Vollständiger EMV-Test (NFC + Display + WiFi)
python3 -m platformio run -e emv_test --target upload

# Display-Test (nur E-Paper Display + Animation)
python3 -m platformio run -e display_test --target upload

# Mit Serial Monitor kombinieren
python3 -m platformio run -e main --target upload --target monitor
```

**Build ohne Upload (nur kompilieren):**

```bash
python3 -m platformio run -e main
python3 -m platformio run -e emv_test
python3 -m platformio run -e display_test
```

### Environment Details

| Environment | Beschreibung | RAM | Flash | Funktionen |
|-------------|-------------|-----|-------|------------|
| `main` | Hardware-Test | 4.5% | 21.8% | LED Blink, Button Test, Buzzer |
| `emv_test` | Vollversion | 15.0% | 83.2% | NFC + Display + WiFi + Captive Portal |
| `display_test` | Display Only | 5.9% | 25.6% | E-Paper Display + Animation + Buttons |

### Adding New Test Environments

**Schritt 1: Neue .cpp Datei erstellen**
```bash
# Beispiel: NFC-only Test
src/nfc_test.cpp
```

**Schritt 2: Environment in platformio.ini hinzufügen**
```ini
[env:nfc_test]
; NFC-only Test ohne Display/WiFi
build_src_filter = +<*> -<main.cpp> -<emv_test.cpp> -<display_test.cpp>
```

**Schritt 3: Andere Environments aktualisieren**
```ini
[env:main]
build_src_filter = +<*> -<emv_test.cpp> -<display_test.cpp> -<nfc_test.cpp>

[env:emv_test]
build_src_filter = +<*> -<main.cpp> -<display_test.cpp> -<nfc_test.cpp>

[env:display_test]
build_src_filter = +<*> -<main.cpp> -<emv_test.cpp> -<nfc_test.cpp>
```

**Schritt 4: Neues Environment testen**
```bash
python3 -m platformio run -e nfc_test --target upload
```

### Environment Management Best Practices

1. **Eindeutige Namen**: Verwende beschreibende Environment-Namen (`nfc_test`, `wifi_test`, etc.)
2. **Gemeinsame Konfiguration**: Nutze `[env]` Sektion für geteilte Einstellungen
3. **Build Filter**: Jedes Environment schließt alle anderen .cpp Dateien aus
4. **Dokumentation**: Kommentiere jeden Environment-Zweck in platformio.ini
5. **Testing**: Teste jedes neue Environment einzeln bevor es verwendet wird

### Troubleshooting Multi-Environment

**Problem: Build Filter funktioniert nicht**
- Lösung: Stelle sicher, dass alle anderen .cpp Dateien in `build_src_filter` ausgeschlossen sind

**Problem: Falscher Code wird hochgeladen**
- Lösung: Verwende immer `-e <environment_name>` Parameter beim Upload

**Problem: Libraries fehlen**
- Lösung: Prüfe ob alle benötigten Libraries in der `[env]` Sektion definiert sind

**Problem: Environment wird nicht erkannt**
- Lösung: Syntax in platformio.ini prüfen, Environment-Name darf keine Leerzeichen enthalten

### Monitoring & Debugging

**Serial Monitor für spezifisches Environment:**
```bash
# Monitor nach Upload
python3 -m platformio run -e main --target upload --target monitor

# Nur Monitor (ohne Upload)
python3 -m platformio device monitor --baud 115200
```

**Environment-spezifische Build-Ordner:**
```
.pio/build/
├── main/           # Build-Dateien für main environment
├── emv_test/       # Build-Dateien für emv_test environment
└── display_test/   # Build-Dateien für display_test environment
```

### Important Notes

- **DU musst immer die gesamte entsprechende .cpp Datei lesen** - nicht nur Zeilen, sondern die komplette Datei für das jeweilige Environment
- **Jedes Environment** hat seine eigene .cpp Datei mit spezifischen Funktionen
- **Environment-Switch** erfordert nur den `-e` Parameter - keine manuellen Datei-Änderungen
- **Code-Struktur** bleibt modular und testbar durch klare Trennung der Funktionalitäten