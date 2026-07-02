# Smart Entrance

A smart entrance/hallway system based on the **ESP32-S3** microcontroller, featuring video surveillance, environmental monitoring, and automatic lighting control. The project includes cross-platform mobile apps for **iOS** and **Android**.

This project was developed as a graduation thesis for the "Computer Systems and Complexes" program.

## Features

 **Video surveillance** — real-time streaming from an OV2640 camera (MJPEG stream)
 **Environmental monitoring** — temperature and humidity (DHT22), air quality (MQ-135)
 **Smart lighting** — WS2811B addressable LED strip with motion-activated control
 **Motion detection** — PIR HC-SR501 sensor with configurable timeout (30 sec – 10 min)
 **Mobile apps** — native clients for iOS (SwiftUI) and Android (Java)
 **Flexible Wi-Fi setup** — access point mode or connection to a home network

## Hardware

| Component | Model |
|-----------|-------|
| Microcontroller | Freenove ESP32-S3-WROOM CAM (N16R8, 16 MB Flash, 8 MB PSRAM) |
| Camera | OV2640 |
| Temperature/Humidity sensor | DHT22 |
| Motion sensor | HC-SR501 (PIR) |
| Air quality sensor | MQ-135 |
| LED strip | WS2811B (30 LEDs) |
| Power | 5 V via USB-C |

### Pinout

| ESP32-S3 pin | Function |
|--------------|----------|
| GPIO 2 | WS2811B strip data |
| GPIO 47 | DHT22 |
| GPIO 14 | HC-SR501 (motion output) |
| GPIO 1 | MQ-135 (analog output, ADC1) |

> Camera pins (GPIO 4–13, 15–18) are fixed by the Freenove module layout.

## Repository Structure

```
├── esp32/      — microcontroller firmware (Arduino / C++)
├── ios/        — iOS app (Swift + SwiftUI)
├── android/    — Android app (Java)
├── docs/       — schematics, drawings, photos
└── 3D_models/  - all 3d models
```

## Quick Start

### Flashing the ESP32

1. Install [Arduino IDE](https://www.arduino.cc/en/software) and add ESP32 board support (Boards Manager → esp32 by Espressif)
2. Install the libraries: **FastLED**, **DHT sensor library** (Adafruit)
3. Select the **ESP32S3 Dev Module** board and enable **PSRAM: OPI PSRAM**
4. Open `esp32/smart_entrance_s3.ino` and upload it to the device

### First Connection

1. After flashing, the device creates a Wi-Fi access point named **SmartEntrance** (password: `12345678`)
2. Connect to it from your phone
3. Open the app and connect to `192.168.4.1`
4. Optionally, enter your home Wi-Fi credentials in the settings — the device will switch to station (client) mode

### Mobile Apps

- **iOS** — open the project from the `ios/` folder in Xcode (requires iOS 17.0+)
- **Android** — open the project from the `android/` folder in Android Studio and run Gradle Sync

## Device API

The device exposes a REST API over HTTP. Main endpoints (port 80):

| Endpoint | Description |
|----------|-------------|
| `GET /capture` | Camera snapshot (JPEG) |
| `GET /temperature` | Temperature and humidity (JSON) |
| `GET /air` | Air quality (JSON) |
| `GET /motion` | Motion sensor state (JSON) |
| `GET /led?state=on&brightness=200&mode=cold` | Lighting control |
| `GET /led?auto=on&timeout=60` | Automatic lighting mode |
| `GET /wifi/scan` | Scan for Wi-Fi networks |
| `GET /wifi/config?ssid=...&pass=...` | Wi-Fi configuration |

The MJPEG video stream is served separately on port 81: `http://<IP>:81/stream`

## Technical Highlights

- Two independent HTTP servers (API and video stream) for concurrent operation without blocking
- Asynchronous Wi-Fi scanning to prevent watchdog resets
- Automatic calibration of the air quality sensor
- Software debouncing to filter out false motion-sensor triggers
- Smooth lighting fade-in and current limiting for power stability

## License

This project is distributed under the MIT License — you are free to use, modify, and distribute the code.

## Roadmap

- MQTT integration for smart-home systems
- Video recording to a microSD card with motion detection
- Two-way audio communication (intercom mode)
- Face recognition for access control
- Web-based control interface (browser)
