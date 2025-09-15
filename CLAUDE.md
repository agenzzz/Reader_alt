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

### Key Libraries

- **FastLED**: WS2812 LED control
- **WiFi/WebServer**: Access point and HTTP server
- **DNSServer**: Captive portal DNS redirection
- **Pervasive_Wide_Small**: E-Paper display driver
- **Adafruit GFX**: Graphics primitives for display

The main loop handles NFC reading, button input, LED updates, web server requests, and display animation in a non-blocking manner.
- DU musst immer die gesammte main.cpp lesen nicht nur zeilen immer die ganze Datei wir habe für das projekt nur die eine Datei code neben den bibliotheken also die ist essenziel!