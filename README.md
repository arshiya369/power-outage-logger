# Power Outage & Room Temperature Logger

**[Live 3D demo](https://arshiya369.github.io/power-outage-logger/)**

An ESP32-based IoT system that detects mains power outages in real time, measures how long each one lasts, tracks room temperature and humidity, and streams everything over MQTT to a Python logger (SQLite + Telegram alerts) and an interactive 3D digital-twin dashboard.

Built as a university IoT course project. It runs entirely in the [Wokwi](https://wokwi.com) simulator, so no hardware is required.

## Features

- **Outage detection with debounce**: a small state machine (`OutageTracker`) filters noisy edges and reports clean `outage_start` / `outage_end` events.
- **Statistics**: outage count, total downtime and longest outage, kept on the device.
- **Environment sensing**: DHT22 temperature and humidity.
- **Reliable timekeeping**: DS1307 RTC, synced from NTP when Wi-Fi is available.
- **Local feedback**: 16x2 I2C LCD, status LEDs and a buzzer.
- **Event queue**: events are buffered and flushed when MQTT is reachable, so a Wi-Fi drop does not lose data.
- **Server logger**: subscribes over MQTT, stores events and telemetry in SQLite, and sends Telegram reports.
- **3D digital twin**: a single-file Three.js dashboard with *Demo replay*, *Manual* and *Live MQTT* modes.

## Architecture

```
 ESP32 (DHT22, DS1307, LCD, mains-sense input)
        |  MQTT: iot/<DEVICE_ID>/{event,telemetry,status}
        v
   MQTT broker (HiveMQ public by default)
        |                         |
        v                         v
 server/logger_bot.py      docs/index.html
 SQLite + Telegram         3D digital twin (MQTT over WebSocket)
```

### MQTT topics and payloads

| Topic | Content |
|---|---|
| `iot/<DEVICE_ID>/event` | Outage start/end with timestamp, duration and temperature |
| `iot/<DEVICE_ID>/telemetry` | Every 10 s: `device, ts, temp, hum, mains, outages, down_s, longest_s, rssi` |
| `iot/<DEVICE_ID>/status` | `online` / `offline` (retained, with last-will) |

## Repository layout

```
firmware/
  power_logger/      Main ESP32 sketch, Wokwi diagram, library list
  tests/             Four staged tests: I/O, sensors, network/MQTT, edge cases
server/              Python MQTT logger and Telegram bot
docs/                3D digital twin (index.html, served via GitHub Pages) and the full project guide (Persian)
```

## Quick start

### 1. Try the dashboard (no setup)

Open the [live demo](https://arshiya369.github.io/power-outage-logger/), or open `docs/index.html` locally in a modern browser. *Demo replay* starts automatically; switch to *Manual* to cut and restore mains yourself.

### 2. Run the firmware in Wokwi

1. Create a new ESP32 project on [wokwi.com](https://wokwi.com).
2. Copy `firmware/power_logger/power_logger.ino`, `diagram.json` and `libraries.txt` into the matching tabs.
3. Start the simulation and toggle the slide switch to simulate a power cut.

For real hardware, use the Arduino IDE with the **ESP32 Dev Module** board, install the libraries listed in `libraries.txt`, and set your Wi-Fi credentials in the sketch.

Pin map: DHT22 on GPIO 15, mains sense on GPIO 27, buzzer on GPIO 25, green LED on GPIO 26, red LED on GPIO 14, I2C on GPIO 21/22.

### 3. Run the server logger

```bash
cd server
pip install -r requirements.txt

export DEVICE_ID=pwrlog-x7k2m9
export TELEGRAM_TOKEN=your-bot-token       # optional; without it, messages print to the console
export TELEGRAM_CHAT_ID=your-chat-id
python logger_bot.py
```

See `server/.env.example` for all settings.

### 4. Connect the dashboard live

Open the dashboard, choose the **Live MQTT** tab, enter your device ID and the broker WebSocket URL (default `wss://broker.hivemq.com:8884/mqtt`), then click **Connect**.

## Security note

The default broker is a **public** one, and topics are not authenticated. Anyone who knows your `DEVICE_ID` can read (or publish to) your topics. Before real use, change `DEVICE_ID` to a long random string or use a private broker with credentials. Never commit your Telegram bot token.

## Tech stack

ESP32 / Arduino (C++), PubSubClient, RTClib, DHT, LiquidCrystal I2C, Python 3, paho-mqtt, SQLite, Telegram Bot API, Three.js.

## Third-party software

`docs/index.html` embeds [Three.js](https://threejs.org) (MIT License, Copyright 2010-2021 Three.js Authors); its license notice is preserved inside the file.

## License

[MIT](LICENSE) © 2026 Arshiya Salehjalaly

---

## خلاصه فارسی

سامانه‌ای مبتنی بر ESP32 برای تشخیص لحظه‌ای قطعی برق، محاسبه مدت هر قطعی، ثبت دما و رطوبت محیط و ارسال داده‌ها از طریق MQTT به یک لاگر پایتونی (SQLite و اعلان تلگرام) و یک داشبورد دوقلوی دیجیتال سه‌بعدی. راهنمای کامل پروژه به فارسی در پوشه `docs/` قرار دارد.
