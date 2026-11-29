# esp32c5

Battery-powered weather sensor on a Seeed Studio XIAO ESP32-C5. It reads a
BMP280 (temperature, pressure, altitude) and an Si7021 (humidity, temperature),
sleeps between readings, and uploads to a ThingSpeak channel.

## How it works

- Wakes every 15 minutes from deep sleep and takes one reading.
- Readings are kept in RTC memory, which survives deep sleep.
- On every 4th reading (about once an hour) it connects to WiFi and sends all
  saved readings in one ThingSpeak bulk update over HTTPS, with their original
  timestamps (clock set by NTP).
- On power-on or reset it uploads the first reading straight away.
- If an upload fails, readings are kept (up to 16) and retried on the next upload.
- The BMP280 runs in forced mode so it sleeps between measurements.

## ThingSpeak fields

| Field | Value |
|---|---|
| field1 | Temperature (°F, Si7021) |
| field2 | Humidity (%) |
| field3 | Pressure (mmHg, BMP280) |
| field4 | Approx. altitude (m, BMP280) |

## Wiring (I2C)

| Sensor | XIAO ESP32-C5 |
|---|---|
| SDA | D4 |
| SCL | D5 |
| VCC | 3V3 |
| GND | GND |

BMP280 address is 0x76, Si7021 is 0x40.

## Setup

1. Install the ESP32 board package (Espressif `esp32`, 3.x) and select
   **XIAO_ESP32C5**.
2. Install libraries: Adafruit BMP280, Adafruit Si7021, Adafruit Unified Sensor,
   Adafruit BusIO.
3. Copy `arduino_secrets.example.h` to `arduino_secrets.h` and fill in your
   WiFi name, password, channel ID and ThingSpeak Write API key.
4. Build and upload, e.g.:

   ```
   arduino-cli compile --upload -p COM6 --fqbn esp32:esp32:XIAO_ESP32C5 .
   ```

The board is asleep most of the time, so to upload a new sketch hold **BOOT**,
tap **RESET**, release **BOOT**, then upload.
