#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include "Adafruit_Si7021.h"
#include "esp_sleep.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <time.h>

#include "arduino_secrets.h"

// MQTT is skipped if the broker host is not set in arduino_secrets.h
#ifndef SECRET_MQTT_HOST
#define SECRET_MQTT_HOST  ""
#define SECRET_MQTT_PORT  1883
#define SECRET_MQTT_USER  ""
#define SECRET_MQTT_PASS  ""
#define SECRET_MQTT_TOPIC "weather/xiao"
#endif

#define SLEEP_MINUTES 15
const uint64_t SLEEP_US = (uint64_t)SLEEP_MINUTES * 60ULL * 1000000ULL;
const unsigned long WIFI_TIMEOUT_MS = 15000;
const unsigned long NTP_TIMEOUT_MS  = 10000;

#define MAX_SAVED    16    // readings kept for retry if ThingSpeak uploads keep failing

Adafruit_BMP280 bme; // I2C
Adafruit_Si7021 sensor = Adafruit_Si7021();

struct Readings {
  time_t ts;         // when the reading was taken (board clock)
  float tempF;       // Si7021 temperature
  float humidity;    // %
  float pressMmHg;   // BMP280 pressure
  float altitudeM;   // BMP280 approx altitude
};

// RTC memory survives deep sleep (cleared on power loss or reset)
RTC_DATA_ATTR int savedCount = 0;
RTC_DATA_ATTR Readings saved[MAX_SAVED];

float cToF(float c) { return c * 9.0 / 5.0 + 32.0; }

Readings readSensors()
{
  Readings r;
  r.ts = time(nullptr);

  Serial.println("BMP280 results");
  if (!bme.takeForcedMeasurement()) {
    Serial.println("BMP280 forced measurement failed");
  }
  float bmpC = bme.readTemperature();
  float pressPa = bme.readPressure();
  Serial.print("Temperature = ");
  Serial.print(bmpC);
  Serial.print(" *C / ");
  Serial.print(cToF(bmpC));
  Serial.println(" *F");
  Serial.print("Pressure = ");
  Serial.print(pressPa);
  Serial.println(" Pa");
  r.altitudeM = bme.readAltitude(1013.25); // this should be adjusted to your local forcase
  Serial.print("Approx altitude = ");
  Serial.print(r.altitudeM);
  Serial.println(" m");
  Serial.println();
  r.pressMmHg = pressPa / 133.322;

  Serial.println("SI7021 results");
  r.humidity = sensor.readHumidity();
  Serial.print("Humidity: "); 
  Serial.println(r.humidity, 2);
  float siC = sensor.readTemperature();
  r.tempF = cToF(siC);
  Serial.print("Temperature: "); 
  Serial.print(siC, 2);
  Serial.print(" *C / ");
  Serial.print(r.tempF, 2);
  Serial.println(" *F");
  Serial.println();

  return r;
}

void saveReading(const Readings &r)
{
  if (savedCount == MAX_SAVED) {   // full: drop the oldest
    memmove(&saved[0], &saved[1], sizeof(Readings) * (MAX_SAVED - 1));
    savedCount--;
  }
  saved[savedCount++] = r;
}

bool connectWiFi()
{
  Serial.print("Connecting to WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(SECRET_SSID, SECRET_PASS);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connect failed");
    return false;
  }
  Serial.print("Connected, IP ");
  Serial.println(WiFi.localIP());
  return true;
}

void wifiOff()
{
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

// Sets the clock from NTP and corrects the timestamps of saved readings
// that were taken before the clock was set.
bool syncClock()
{
  const time_t VALID_TIME = 1700000000;   // Nov 2023; anything earlier means not set
  time_t before = time(nullptr);
  unsigned long m0 = millis();

  configTime(0, 0, "pool.ntp.org", "time.nist.gov");   // UTC
  while (time(nullptr) < VALID_TIME && millis() - m0 < NTP_TIMEOUT_MS) {
    delay(200);
  }
  time_t now = time(nullptr);
  if (now < VALID_TIME) {
    Serial.println("NTP time sync failed");
    return false;
  }

  time_t offset = now - (before + (time_t)((millis() - m0) / 1000));
  if (offset > 60 || offset < -60) {
    for (int i = 0; i < savedCount; i++) saved[i].ts += offset;
  }
  return true;
}

void isoTime(time_t ts, char *out, size_t len)
{
  struct tm t;
  gmtime_r(&ts, &t);
  strftime(out, len, "%Y-%m-%dT%H:%M:%SZ", &t);
}

// Sends all saved readings in one ThingSpeak bulk update (WiFi must be up)
bool uploadThingSpeak()
{
  String body = "{\"write_api_key\":\"" SECRET_WRITE_APIKEY "\",\"updates\":[";
  char buf[200];
  for (int i = 0; i < savedCount; i++) {
    const Readings &r = saved[i];
    char when[25];
    isoTime(r.ts, when, sizeof(when));
    // Field layout matches channel 549856: Temp, Hum, Press, Alt
    snprintf(buf, sizeof(buf),
             "%s{\"created_at\":\"%s\",\"field1\":%.2f,\"field2\":%.2f,\"field3\":%.2f,\"field4\":%.2f}",
             i ? "," : "", when, r.tempF, r.humidity, r.pressMmHg, r.altitudeM);
    body += buf;
  }
  body += "]}";

  WiFiClientSecure client;
  client.setInsecure();   // encrypted, but the server certificate is not verified
  HTTPClient http;
  String url = "https://api.thingspeak.com/channels/" + String(SECRET_CH_ID) + "/bulk_update.json";
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  bool ok = (code == 200 || code == 202);
  if (ok) {
    Serial.print("ThingSpeak update OK, ");
    Serial.print(savedCount);
    Serial.println(" reading(s)");
  } else {
    Serial.print("ThingSpeak update failed, HTTP code ");
    Serial.println(code);
    if (code > 0) Serial.println(http.getString());
  }
  http.end();
  return ok;
}

// Publishes the latest reading to the MQTT broker (WiFi must be up).
// Topics: <base>/tempF, <base>/humidity, <base>/pressure_mmHg,
//         <base>/altitude_m, and <base>/state with all fields as JSON.
// Messages are retained so subscribers see the last value while the board sleeps.
bool publishMqtt(const Readings &r, bool clockOk)
{
  if (strlen(SECRET_MQTT_HOST) == 0) {
    Serial.println("MQTT not configured, skipping");
    return false;
  }

  WiFiClient plain;
  WiFiClientSecure secure;
  bool useTls = (SECRET_MQTT_PORT == 8883);
  if (useTls) secure.setInsecure();   // encrypted, but the broker certificate is not verified

  PubSubClient mqtt(useTls ? (Client &)secure : (Client &)plain);
  mqtt.setServer(SECRET_MQTT_HOST, SECRET_MQTT_PORT);

  String clientId = "xiao-c5-" + WiFi.macAddress();
  clientId.replace(":", "");
  bool connected = (strlen(SECRET_MQTT_USER) > 0)
      ? mqtt.connect(clientId.c_str(), SECRET_MQTT_USER, SECRET_MQTT_PASS)
      : mqtt.connect(clientId.c_str());
  if (!connected) {
    Serial.print("MQTT connect failed, state ");
    Serial.println(mqtt.state());
    return false;
  }

  const String base = SECRET_MQTT_TOPIC;
  char val[16];
  bool ok = true;

  snprintf(val, sizeof(val), "%.2f", r.tempF);
  ok &= mqtt.publish((base + "/tempF").c_str(), val, true);
  snprintf(val, sizeof(val), "%.2f", r.humidity);
  ok &= mqtt.publish((base + "/humidity").c_str(), val, true);
  snprintf(val, sizeof(val), "%.2f", r.pressMmHg);
  ok &= mqtt.publish((base + "/pressure_mmHg").c_str(), val, true);
  snprintf(val, sizeof(val), "%.2f", r.altitudeM);
  ok &= mqtt.publish((base + "/altitude_m").c_str(), val, true);

  char when[25] = "";
  if (clockOk) isoTime(r.ts, when, sizeof(when));
  char json[200];
  snprintf(json, sizeof(json),
           "{\"time\":\"%s\",\"tempF\":%.2f,\"humidity\":%.2f,\"pressure_mmHg\":%.2f,\"altitude_m\":%.2f}",
           when, r.tempF, r.humidity, r.pressMmHg, r.altitudeM);
  ok &= mqtt.publish((base + "/state").c_str(), json, true);

  mqtt.loop();
  delay(100);          // let the last packet go out before disconnecting
  mqtt.disconnect();

  Serial.println(ok ? "MQTT publish OK" : "MQTT publish failed");
  return ok;
}

void goToSleep()
{
  Serial.print("Sleeping for ");
  Serial.print(SLEEP_MINUTES);
  Serial.println(" minutes");
  Serial.flush();
  esp_sleep_enable_timer_wakeup(SLEEP_US);
  esp_deep_sleep_start();   // does not return; board restarts in setup() on wake
}

void setup() 
{
  Serial.begin(9600);
  delay(1000);         // give USB serial time to reconnect after wake
  Wire.begin(D4, D5);  // XIAO ESP32-C5: SDA = D4, SCL = D5
  Serial.println("BMP280 and SI7021 (GY-21p) test");

  bool ok = true;
  if (!bme.begin(0x76)) 
  { 
    Serial.println("Could not find a valid BMP280 sensor, check wiring!");
    ok = false;
  }
  else
  {
    // Forced mode: measure only when asked, then sleep (saves ~0.7 mA)
    bme.setSampling(Adafruit_BMP280::MODE_FORCED,
                    Adafruit_BMP280::SAMPLING_X16,   // temperature
                    Adafruit_BMP280::SAMPLING_X16,   // pressure
                    Adafruit_BMP280::FILTER_OFF,
                    Adafruit_BMP280::STANDBY_MS_1);
  }

  if (!sensor.begin()) 
  {
    Serial.println("Did not find Si7021 sensor!");
    ok = false;
  }

  if (ok) {
    saveReading(readSensors());
    if (connectWiFi()) {
      bool clockOk = syncClock();                 // also fixes saved timestamps
      Readings latest = saved[savedCount - 1];
      bool tsOk = clockOk && uploadThingSpeak();  // ThingSpeak needs real timestamps
      publishMqtt(latest, clockOk);
      if (tsOk) savedCount = 0;
      // on ThingSpeak failure the readings stay saved and are sent next time
      wifiOff();
    }
  }
  goToSleep();
}

void loop() 
{
  // never reached: the board deep-sleeps at the end of setup()
}
