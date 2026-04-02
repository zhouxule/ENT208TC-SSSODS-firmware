# Seat Reservation Notifier

## 传感器未到，暂用按键代替，按下代表当前位置有人

![Screenshot 1](assets/img1.png)
![Screenshot 2](assets/img2.png)

This repository includes a "seat reservation notifier" application implemented in `src/main.cpp` for the M5StickC-Plus. Key features:

- Configuration & networking: the device exposes a web setup page to configure WiFi (SSID/password), NTP server, management platform base URL, and device ID. Configuration is saved to SPIFFS (`/config.json`).
- Boot flow: on startup the device attempts to connect to saved WiFi (STA). If connection fails it starts an AP (SSID: `SeatStatus-Setup-<chip-hex>`, password: `12345678`) and serves the setup page at `http://192.168.4.1`. If STA connects, the setup page is available at the device's LAN IP on port 80.
- Time: the device syncs time via NTP (default `pool.ntp.org`) and uses GMT+8 by default. The screen time is updated every second. Log timestamps use local date-time if NTP is synced; otherwise they show seconds since boot.
- Server interaction: periodically (default every 5s) GETs `{baseUrl}/api/seat-status` and parses `occupancyStatus` and `reservationStatus`. On button or sensor events the device POSTs `{baseUrl}/api/device/occupancy` with `{"occupancyStatus":"Occupied"}`.
- Display & background color: the screen shows time, `occupancyStatus`, and `reservationStatus`. Background color priority (high → low):
  - Manual occupied (button/sensor) → red
  - Server `occupancyStatus == "Occupied"` → red
  - `reservationStatus == "Reserved"` → yellow
  - Otherwise (Free) → green
- Web UI: `/` serves a form with five fields (SSID, Password, NTP Server, Base URL, Device ID) and a live log area; `/api/save` saves configuration to SPIFFS and restarts; `/api/log` returns device logs for the web UI.

---

# 🚫 Deprecated — Use M5GFX & M5Unified

- **M5GFX**  
  High-performance, lightweight graphics and display driver library for M5 devices.  
  <https://github.com/m5stack/M5GFX>

- **M5Unified**  
  Unified base library for M5 devices (IO/peripherals, power management, audio, etc.).  
  <https://github.com/m5stack/M5Unified>


# M5StickC-Plus Library

[![Arduino Compile](https://github.com/m5stack/M5StickC-Plus/actions/workflows/arduino-action-compile.yml/badge.svg)](https://github.com/m5stack/M5StickC-Plus/actions/workflows/arduino-action-compile.yml)
[![Arduino Lint](https://github.com/m5stack/M5StickC-Plus/actions/workflows/Arduino-Lint-Check.yml/badge.svg)](https://github.com/m5stack/M5StickC-Plus/actions/workflows/Arduino-Lint-Check.yml)
[![Clang Format](https://github.com/m5stack/M5StickC-Plus/actions/workflows/clang-format-check.yml/badge.svg)](https://github.com/m5stack/M5StickC-Plus/actions/workflows/clang-format-check.yml)

English | [中文](README_cn.md)

<img src="https://static-cdn.m5stack.com/resource/docs/static/assets/img/product_pics/core/minicore/m5stickc_plus/m5stickc_plus_01.webp" alt="M5StickC_01" width="350">

* **For the Detailed documentation of M5StickC Plus, please [Click here](https://docs.m5stack.com/#/en/core/m5stickc_plus)**

* **In order to buy M5StickC Plus，please [Click here](https://shop.m5stack.com/collections/m5-controllers/products/m5stickc-plus-esp32-pico-mini-iot-development-kit)**

## Description

**M5StickC PLUS** is powered by **ESP32-PICO-D4** with **Bluetooth 4.2** and **WiFi**.It's an upgrade big screen product of M5StickC.It is a portable, easy-to-use, open source, IoT development board. What it can do? This tiny block is able to realize your idea, enlighten your creativity, and help with your IoT prototying in a very short time. It will take away a lot of pains from the development process. M5stickC Plus is one of the core devices in M5Stack product series. The compact body is integrated with rich hardware resources, such as infrared, **RTC**, **Microphone**, **LED**, **IMU**, **Buttons**, **PMU**,etc. Compared with StickC, a buzzer is added and the big screen is upgraded to a 1.14-inch, **135 * 240** resolution LCD Screen.Compared with the previous display area, the display area is increased by 18.7%, and the battery capacity is **120mAh**.It also supports HAT and Unit family products.

**Power switch operation：**

* Power on ：Long press power button for 2 seconds

* Power off ：Long press power button for 6 seconds

**Notice:**

* Baud rate supported by M5StickC Plus: 1200 ~115200, 250K, 500K, 750K, 1500K

* G36/G25 share the same port, when one of the pins is used, the other pin should be set as a floating input
* For example, to use the G36 pin as the ADC input, Configuration the G25 pin as FLOATING

## More Information

**UIFlow Quick Start**: [Click Here](https://docs.m5stack.com/en/quick_start/m5stickc_plus/uiflow)

**MicroPython API**: [Click Here](https://docs.m5stack.com/en/mpy/display/m5stack_lvgl)

**Arduino IDE Development**: [Click Here](https://docs.m5stack.com/en/quick_start/m5stickc_plus/arduino)

**M5StickC Arduino API**: [Click Here](https://docs.m5stack.com/en/api/stickc/system_m5stickc)

**PinMap**: [Click Here](https://docs.m5stack.com/en/core/m5stickc_plus)
