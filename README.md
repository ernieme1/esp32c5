# esp32c5

Battery-powered weather sensor on a Seeed Studio XIAO ESP32-C5. It reads a
BMP280 (temperature, pressure, altitude) and an Si7021 (humidity, temperature),
sleeps between readings, uploads to a ThingSpeak channel and publishes the
readings to an MQTT broker.

## How it works

- Wakes every 15 minutes from deep sleep and takes one reading.
- Connects to WiFi, sets the clock by NTP, and uploads the reading to ThingSpeak
  over HTTPS (bulk update, with the reading's timestamp).
- Publishes the same reading to MQTT, then turns WiFi off and sleeps.
- If a ThingSpeak upload fails, readings are kept in RTC memory (up to 16) and
  sent with the next upload.
- The BMP280 runs in forced mode so it sleeps between measurements.

## ThingSpeak fields

| Field | Value |
|---|---|
| field1 | Temperature (°F, Si7021) |
| field2 | Humidity (%) |
| field3 | Pressure (mmHg, BMP280) |
| field4 | Approx. altitude (m, BMP280) |

## MQTT topics

Published as retained messages under the base topic (default `weather/xiao`):

| Topic | Value |
|---|---|
| `weather/xiao/tempF` | Temperature (°F) |
| `weather/xiao/humidity` | Humidity (%) |
| `weather/xiao/pressure_mmHg` | Pressure (mmHg) |
| `weather/xiao/altitude_m` | Approx. altitude (m) |
| `weather/xiao/state` | All of the above plus `time` (UTC), as JSON |

Port 1883 connects without TLS, port 8883 with TLS. MQTT is skipped if
`SECRET_MQTT_HOST` is empty.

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
   Adafruit BusIO, PubSubClient.
3. Copy `arduino_secrets.example.h` to `arduino_secrets.h` and fill in your
   WiFi name and password, ThingSpeak channel ID and Write API key, and the
   MQTT broker settings.
4. Build and upload, e.g.:

   ```
   arduino-cli compile --upload -p COM6 --fqbn esp32:esp32:XIAO_ESP32C5 .
   ```

The board is asleep most of the time, so to upload a new sketch hold **BOOT**,
tap **RESET**, release **BOOT**, then upload.
