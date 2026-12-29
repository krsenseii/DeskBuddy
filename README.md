# SRAND (Desk Buddy)

SRAND is a small desk companion with expressive eyes, built on an ESP32-C3. It is controlled from an Android app over the local WiFi network.

## Contents

| Folder | What it contains |
|---|---|
| `firmware/` | ESP-IDF 6.1 firmware in C |
| `firmware/sim/` | PC simulator that renders the eyes and the screens to images, for checking the design without hardware |
| `firmware/tools/mock_robot.py` | Fake robot that implements the API, for testing the app |
| `app/` | Android app in Kotlin + Jetpack Compose |
| `docs/API.md` | The robot's HTTP API |
| `docs/Guia_rapida.md` | Guide for the person receiving the robot |
| `CLAUDE.md` | Project context and rules for Claude Code sessions |

## Hardware

- ESP32-C3 Super Mini
- 1.3" SH1106 128×64 OLED display, SPI
- TTP223 touch sensor

| OLED / sensor | ESP32-C3 |
|---|---|
| SCK / CLK | GPIO 4 |
| SDA / MOSI / DIN | GPIO 6 |
| CS | GPIO 7 |
| DC / A0 | GPIO 3 |
| RES / RST | GPIO 1 |
| TTP223 OUT | GPIO 10 |
| VCC | 3V3 |
| GND | GND |

The pins are defined in `firmware/main/board.h`. The touch sensor's polarity is configured there as well.

## Architecture

- **Display**
  - Framebuffer with dirty-page flushing.
  - The eyes are procedural: blinking, glances, 12 expressions and "liveliness".
  - Screens: eyes, cards (clock / weather / countdowns / today / info), pomodoro, tasks, notification, message, PIN, setup with QR.
- **WiFi**
  - First boot: SoftAP `DeskBuddy-XXXX` with a captive portal at 192.168.4.1. A QR code on the display connects the phone to it.
  - The credentials are stored in NVS.
  - If it cannot connect, it keeps retrying with backoff.
  - On the info card, holding a finger down while there is no WiFi reopens the portal.
- **Time**
  - SNTP plus a POSIX time zone, so DST changes happen on their own.
  - The app also sends the time and time zone every time it connects.
  - Without internet, the clock keeps running from the last synchronisation.
- **Weather**: Open-Meteo, no API key needed.
- **Tasks and pomodoro**
  - Stored in NVS.
  - Notifications stay up until they are dismissed.
  - Statistics for the last 7 days.
- **App ↔ robot**
  - REST API on port 80.
  - mDNS discovery (`_deskbuddy._tcp`).
  - Pairing with a 6-digit PIN that the robot shows on its display.
  - See `docs/API.md`.

## Building the firmware

These steps use ESP-IDF 6.1.1, installed at `D:\Espressif`.

```powershell
D:\Espressif\frameworks\esp-idf-v6.1.1\export.ps1
cd D:\DeskbuddyCompleto\firmware
idf.py build
idf.py -p COM5 flash monitor     # COM5 = the board's port
```

The first time, if the board does not respond, hold **BOOT** while you plug in the USB.

To erase everything, including WiFi, pairing and tasks:

```
idf.py -p COM5 erase-flash flash
```

## Building the app

You need JDK 17+ and the Android SDK, with platform 37.2 installed.

```bash
cd app
./gradlew assembleDebug
# APK: app/app/build/outputs/apk/debug/app-debug.apk
```

The release build is signed with the debug key so it can be installed directly. To publish it on Google Play you would need your own key.

## Testing without the robot

```bash
python firmware/tools/mock_robot.py 8080
```

In the app, under "¿No aparece?", type `PC_IP:8080`. From the emulator, use `10.0.2.2:8080`. The pairing PIN is printed in the console.

## PC simulator

```bash
cd firmware/sim
gcc -O1 -Wall -o sim_screens.exe sim_screens.c ../main/screens.c ../main/gfx.c ../main/eyes.c ../main/font5x7.c ../main/weather_icons.c -lm
./sim_screens.exe && python to_png.py out scr_ out/screens.png
```

## Status

Verified on real hardware (December 2026):

- The SPI OLED works (SH1106, column offset 2, SPI at 1 MHz).
- The TTP223 works, but not through the printed 2 mm PLA wall. The touch point is a metal pin through the wall, wired to the sensor pad.
- The WiFi setup portal comes up about 0.5 s after boot.

Still to check: the full flow with the real phone (portal, pairing, tasks, pomodoro, messages).

The app APK is not committed. Build it with `./gradlew assembleDebug` in `app/`.
