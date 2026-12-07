// Copy this file to arduino_secrets.h and fill in your values.
// arduino_secrets.h is listed in .gitignore so it is never committed.
#pragma once

#define SECRET_SSID          "your-wifi-name"
#define SECRET_PASS          "your-wifi-password"

#define SECRET_CH_ID         549856
#define SECRET_WRITE_APIKEY  "YOUR_WRITE_API_KEY"   // ThingSpeak > channel > API Keys > Write API Key

// MQTT broker. Leave SECRET_MQTT_HOST as "" to turn MQTT off.
#define SECRET_MQTT_HOST     ""                // e.g. "192.168.1.10" or "broker.example.com"
#define SECRET_MQTT_PORT     1883              // 1883 = plain, 8883 = TLS
#define SECRET_MQTT_USER     ""                // "" if the broker needs no login
#define SECRET_MQTT_PASS     ""
#define SECRET_MQTT_TOPIC    "weather/xiao"    // base topic
