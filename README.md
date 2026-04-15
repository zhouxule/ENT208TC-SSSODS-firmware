# Seat Occupancy Notifier — User Guide

Overview
This firmware runs on the M5StickC-Plus. It reads an ultrasonic sensor, displays local status on the device, and synchronizes with a remote management server. The main program is located at `src/main.cpp`.

Quick Start
- Power the device and ensure the ultrasonic unit is connected (SDA -> 32, SCL -> 33, 3.3V and GND common with M5StickC-Plus).
- If Wi‑Fi credentials are already configured, the device will attempt STA connection at boot; otherwise it starts an AP named `SeatStatus-Setup-<chip-hex>` (password `12345678`) where you can open the configuration page.

Hardware & Wiring
- M5StickC-Plus: use the standard M5Stick pins.
- Ultrasonic Unit (Unit_Sonic): connect SDA to GPIO32, SCL to GPIO33, 3.3V and GND.
- I2C address used: 0x57 (library `Unit_Sonic`).

Network & Configuration
- The device serves a web setup page where you can configure:
  - Wi‑Fi SSID and password
  - NTP server (default `pool.ntp.org`)
  - Base URL of the management server
  - Device ID
- Configuration is saved to SPIFFS at `/config.json`.
- Boot behavior:
  - Try STA using saved credentials.
  - If STA fails within the timeout, start AP mode and serve the configuration page at `http://192.168.4.1`.

Time and Logging
- NTP sync is performed using the configured NTP server; timezone is GMT+8.
- Screen time is updated every second. Log entries use human-readable time when NTP is available; otherwise logs use seconds since boot.

Sensor and Local Display
- Sensor: Unit_Sonic ultrasonic module (I2C). Readings are in millimeters; displayed in centimeters on the screen.
- Screen layout (top → bottom):
  1. Time
  2. Distance (cm)
  3. Occupancy status (`Occ:`)
  4. Reservation status (`Resv:`)
- The screen redraws frequently (default every 100 ms) and uses consistent font sizes to prevent overlap and jumping.

Occupancy Logic and Server Integration
- Periodic fetch: every 5 seconds the device GETs `{baseUrl}/api/device/seat-status` and updates `occupancyStatus` and `reservationStatus`.
- Sensor and button behavior:
  - Button A: when released it clears local occupancy and asynchronously POSTs `{ "occupancyStatus": "Free" }`.
  - Sensor: when measured distance < 50 cm, the device treats the seat as occupied and asynchronously POSTs `{ "occupancyStatus": "Occupied" }` (rate-limited).
  - When measured distance >= 50 cm, the device clears occupancy and asynchronously POSTs `{ "occupancyStatus": "Free" }` (rate-limited), matching the button behavior.
- All POST requests are executed in the background (FreeRTOS tasks) and are subject to a cooldown (default 5000 ms) to avoid repeated network traffic.

API Endpoints
- GET {baseUrl}/api/device/seat-status
  - Expected response example: `{ "occupancyStatus": "Free", "reservationStatus": "None" }`.
- POST {baseUrl}/api/device/occupancy
  - Body examples: `{ "occupancyStatus": "Occupied" }` or `{ "occupancyStatus": "Free" }`.

User Interface and Colors
- Background color priority (highest → lowest):
  1. Manual occupancy (button or sensor detected) → RED
  2. Server `occupancyStatus == "Occupied"` → RED
  3. `reservationStatus == "Reserved"` → YELLOW
  4. Otherwise (Free) → GREEN

Troubleshooting
- I2C errors such as `requestFrom(): i2cRead returned Error 263` usually indicate hardware connection or bus issues. Check:
  - Power and common ground between sensor and M5StickC-Plus.
  - Correct SDA/SCL wiring (SDA=32, SCL=33) and firm connections.
  - Presence of required pull‑up resistors on the I2C lines (4.7k–10k typical).
  - Correct I2C address (0x57) and sensor power state.
- If the sensor does not appear on the bus, request an I2C scan or enable serial logs for diagnostics.

Configuration Files & Storage
- Saved configuration: `/config.json` on SPIFFS.

![Screenshot 1](assets/img1.png)
![Screenshot 2](assets/img2.png)
![Screenshot 3](assets/img3.png)
![Screenshot 4](assets/img4.png)
![Screenshot 5](assets/img5.png)