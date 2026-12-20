#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <RTClib.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

enum PowerEvent { EV_NONE = 0, EV_OUTAGE_START = 1, EV_OUTAGE_END = 2 };

struct OutageStats {
  uint32_t count = 0;
  uint32_t total_down_s = 0;
  uint32_t longest_s = 0;
  uint32_t last_s = 0;
};

class OutageTracker {
 public:
  explicit OutageTracker(uint32_t debounce_ms = 1000) : debounce_(debounce_ms) {}

  PowerEvent update(bool raw_present, uint32_t now_ms, uint32_t now_unix) {
    if (!init_) {
      init_ = true;
      stable_ = candidate_ = raw_present;
      cand_ms_ = now_ms;
      cand_unix_ = now_unix;
      if (!stable_) {
        startOutage(now_unix);
        return EV_OUTAGE_START;
      }
      return EV_NONE;
    }
    if (raw_present != candidate_) {
      candidate_ = raw_present;
      cand_ms_ = now_ms;
      cand_unix_ = now_unix;
    }
    if (candidate_ != stable_ && (uint32_t)(now_ms - cand_ms_) >= debounce_) {
      stable_ = candidate_;
      if (!stable_) {
        startOutage(cand_unix_);
        return EV_OUTAGE_START;
      }
      endOutage(cand_unix_);
      return EV_OUTAGE_END;
    }
    return EV_NONE;
  }

  bool present() const { return stable_; }
  bool inOutage() const { return init_ && !stable_; }
  uint32_t outageStartUnix() const { return start_unix_; }
  uint32_t lastEventUnix() const { return event_unix_; }
  uint32_t lastOutageSeconds() const { return stats_.last_s; }
  uint32_t currentOutageSeconds(uint32_t now_unix) const {
    return (inOutage() && now_unix >= start_unix_) ? now_unix - start_unix_ : 0;
  }
  const OutageStats& stats() const { return stats_; }

 private:
  void startOutage(uint32_t t) {
    start_unix_ = t;
    event_unix_ = t;
    stats_.count++;
  }
  void endOutage(uint32_t t) {
    event_unix_ = t;
    uint32_t d = (t >= start_unix_) ? t - start_unix_ : 0;
    stats_.last_s = d;
    stats_.total_down_s += d;
    if (d > stats_.longest_s) stats_.longest_s = d;
  }
  uint32_t debounce_;
  bool init_ = false;
  bool stable_ = true;
  bool candidate_ = true;
  uint32_t cand_ms_ = 0;
  uint32_t cand_unix_ = 0;
  uint32_t start_unix_ = 0;
  uint32_t event_unix_ = 0;
  OutageStats stats_;
};

#define TEMP_UNKNOWN (-32768)
struct LoggedEvent {
  uint8_t type;
  uint32_t ts;
  uint32_t duration_s;
  int16_t temp_c10;
};

template <int N>
class EventQueue {
 public:
  void push(const LoggedEvent& e) {
    if (size_ == N) {
      head_ = (head_ + 1) % N;
      size_--;
      dropped_++;
    }
    buf_[(head_ + size_) % N] = e;
    size_++;
  }
  bool peek(LoggedEvent& out) const {
    if (!size_) return false;
    out = buf_[head_];
    return true;
  }
  bool pop() {
    if (!size_) return false;
    head_ = (head_ + 1) % N;
    size_--;
    return true;
  }
  int size() const { return size_; }
  uint32_t dropped() const { return dropped_; }
 private:
  LoggedEvent buf_[N];
  int head_ = 0;
  int size_ = 0;
  uint32_t dropped_ = 0;
};

inline int format_event_json(char* out, size_t n, const char* dev, const LoggedEvent& e) {
  char temp[16];
  if (e.temp_c10 == TEMP_UNKNOWN) {
    snprintf(temp, sizeof temp, "null");
  } else {
    snprintf(temp, sizeof temp, "%.1f", e.temp_c10 / 10.0);
  }
  if (e.type == EV_OUTAGE_START) {
    return snprintf(out, n, "{\"device\":\"%s\",\"event\":\"outage_start\",\"ts\":%lu,\"temp\":%s}", dev, (unsigned long)e.ts, temp);
  }
  return snprintf(out, n, "{\"device\":\"%s\",\"event\":\"outage_end\",\"ts\":%lu,\"duration_s\":%lu,\"temp\":%s}", dev, (unsigned long)e.ts, (unsigned long)e.duration_s, temp);
}

inline int format_telemetry_json(char* out, size_t n, const char* dev, uint32_t ts, float temp, float hum, bool mains, const OutageStats& s, int rssi) {
  char t[16];
  char h[16];
  if (isnan(temp)) snprintf(t, sizeof t, "null"); else snprintf(t, sizeof t, "%.1f", temp);
  if (isnan(hum)) snprintf(h, sizeof h, "null"); else snprintf(h, sizeof h, "%.1f", hum);
  return snprintf(out, n,
    "{\"device\":\"%s\",\"ts\":%lu,\"temp\":%s,\"hum\":%s,\"mains\":%d,\"outages\":%lu,\"down_s\":%lu,\"longest_s\":%lu,\"rssi\":%d}",
    dev, (unsigned long)ts, t, h, mains ? 1 : 0, (unsigned long)s.count, (unsigned long)s.total_down_s, (unsigned long)s.longest_s, rssi);
}

const char* DEVICE_ID = "pwrlog-x7k2m9";
const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const char* MQTT_HOST = "broker.hivemq.com";
const uint16_t MQTT_PORT = 1883;

#define PIN_DHT 15
#define PIN_MAINS 27
#define PIN_BUZZER 25
#define PIN_LED_OK 26
#define PIN_LED_ALERT 14

const bool MAINS_PRESENT_LEVEL = HIGH;
const uint32_t DEBOUNCE_MS = 1000;
const uint32_t TELEMETRY_MS = 10000;
const uint32_t DHT_PERIOD_MS = 2500;
const int32_t TZ_OFFSET_S = 12600;

DHT dht(PIN_DHT, DHT22);
RTC_DS1307 rtc;
LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiClient netClient;
PubSubClient mqtt(netClient);
OutageTracker tracker(DEBOUNCE_MS);
EventQueue<16> queue;

float lastTemp = NAN;
float lastHum = NAN;
bool ntpDone = false;
int beepsLeft = 0;
uint32_t nextBeepMs = 0;
uint32_t lastReminderMs = 0;
String topicEvent;
String topicTelemetry;
String topicStatus;
char mqttClientId[48];
volatile uint32_t g_edgeMs = 0;

void IRAM_ATTR onMainsEdge() {
  g_edgeMs = millis();
}

uint32_t nowUnix() {
  return rtc.now().unixtime();
}

void startBeeps(int n) {
  beepsLeft = n;
  nextBeepMs = 0;
}

void syncRtcFromNtp() {
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  for (int i = 0; i < 20; i++) {
    time_t t = time(nullptr);
    if (t > 1700000000) {
      rtc.adjust(DateTime((uint32_t)t));
      Serial.println("RTC synced from NTP");
      ntpDone = true;
      return;
    }
    delay(250);
  }
  Serial.println("NTP not available, keeping RTC time");
  ntpDone = true;
}

void maintainNetwork(uint32_t ms) {
  static uint32_t lastWifi = 0;
  static uint32_t lastMqtt = 0;
  static bool wifiStarted = false;
  if (WiFi.status() != WL_CONNECTED) {
    if (!wifiStarted || ms - lastWifi > 10000) {
      wifiStarted = true;
      lastWifi = ms;
      WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
      Serial.println("WiFi connecting...");
    }
    return;
  }
  if (!ntpDone) syncRtcFromNtp();
  static bool wasConnected = false;
  if (wasConnected && !mqtt.connected()) {
    Serial.printf("MQTT connection LOST, state=%d, wifi=%d\n", mqtt.state(), (int)WiFi.status());
  }
  wasConnected = mqtt.connected();
  if (!mqtt.connected()) {
    if (lastMqtt == 0 || ms - lastMqtt > 5000) {
      lastMqtt = ms;
      if (mqtt.connect(mqttClientId, nullptr, nullptr, topicStatus.c_str(), 0, true, "offline")) {
        mqtt.publish(topicStatus.c_str(), "online", true);
        Serial.println("MQTT connected");
      } else {
        Serial.printf("MQTT failed, rc=%d\n", mqtt.state());
      }
    }
  } else {
    mqtt.loop();
  }
}

void flushQueue() {
  LoggedEvent e;
  char buf[256];
  int sent = 0;
  while (sent < 3 && mqtt.connected() && queue.peek(e)) {
    format_event_json(buf, sizeof buf, DEVICE_ID, e);
    if (!mqtt.publish(topicEvent.c_str(), buf)) break;
    Serial.print("MQTT event -> ");
    Serial.println(buf);
    queue.pop();
    sent++;
  }
}

void handleEvent(PowerEvent ev, uint32_t now) {
  LoggedEvent e{};
  e.temp_c10 = isnan(lastTemp) ? TEMP_UNKNOWN : (int16_t)(lastTemp * 10);
  if (ev == EV_OUTAGE_START) {
    e.type = EV_OUTAGE_START;
    e.ts = tracker.lastEventUnix();
    e.duration_s = 0;
    Serial.printf("[%lu] MAINS LOST\n", (unsigned long)e.ts);
    startBeeps(3);
    lastReminderMs = millis();
  } else {
    e.type = EV_OUTAGE_END;
    e.ts = tracker.lastEventUnix();
    e.duration_s = tracker.lastOutageSeconds();
    Serial.printf("[%lu] MAINS BACK after %lu s\n", (unsigned long)e.ts, (unsigned long)e.duration_s);
    startBeeps(1);
  }
  queue.push(e);
}

void lcdLine(int row, const char* text) {
  char b[17];
  snprintf(b, sizeof b, "%-16.16s", text);
  lcd.setCursor(0, row);
  lcd.print(b);
}

void updateLcd(uint32_t unixNow) {
  char l0[40];
  char l1[48];
  if (isnan(lastTemp)) {
    snprintf(l0, sizeof l0, "T:--.-C H:--%%");
  } else {
    snprintf(l0, sizeof l0, "T:%.1fC H:%d%%", lastTemp, (int)lastHum);
  }
  if (tracker.inOutage()) {
    uint32_t d = tracker.currentOutageSeconds(unixNow);
    snprintf(l1, sizeof l1, "OUT %02lu:%02lu:%02lu #%lu", (unsigned long)(d / 3600), (unsigned long)((d / 60) % 60), (unsigned long)(d % 60), (unsigned long)tracker.stats().count);
  } else {
    time_t local = (time_t)unixNow + TZ_OFFSET_S;
    struct tm tmv;
    gmtime_r(&local, &tmv);
    snprintf(l1, sizeof l1, "MAINS OK  %02d:%02d", tmv.tm_hour % 24, tmv.tm_min % 60);
  }
  lcdLine(0, l0);
  lcdLine(1, l1);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_MAINS, INPUT);
  pinMode(PIN_LED_OK, OUTPUT);
  pinMode(PIN_LED_ALERT, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Power logger");
  dht.begin();
  if (!rtc.begin()) Serial.println("RTC not found");
  if (!rtc.isrunning()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  topicEvent = String("iot/") + DEVICE_ID + "/event";
  topicTelemetry = String("iot/") + DEVICE_ID + "/telemetry";
  topicStatus = String("iot/") + DEVICE_ID + "/status";
  snprintf(mqttClientId, sizeof mqttClientId, "%s-%08lx", DEVICE_ID, (unsigned long)esp_random());
  attachInterrupt(digitalPinToInterrupt(PIN_MAINS), onMainsEdge, CHANGE);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(10);
  Serial.printf("MQTT client id %s\n", mqttClientId);
  Serial.printf("Device %s ready. Topics: iot/%s/{event,telemetry,status}\n", DEVICE_ID, DEVICE_ID);
}

void loop() {
  uint32_t ms = millis();
  static uint32_t lastDht = 0;
  static uint32_t lastTele = 0;
  static uint32_t lastLcd = 0;
  static uint32_t lastSense = 0;

  if (ms - lastSense >= 100) {
    lastSense = ms;
    uint32_t u = nowUnix();
    bool raw = (digitalRead(PIN_MAINS) == MAINS_PRESENT_LEVEL);
    static bool prevRaw = true;
    static bool havePrev = false;
    if (havePrev && raw != prevRaw) {
      uint32_t age = (ms - g_edgeMs) / 1000;
      if (age < 3600) u -= age;
    }
    prevRaw = raw;
    havePrev = true;
    PowerEvent ev = tracker.update(raw, ms, u);
    if (ev != EV_NONE) handleEvent(ev, u);
    digitalWrite(PIN_LED_OK, tracker.present());
    digitalWrite(PIN_LED_ALERT, !tracker.present());
  }
  if (ms - lastDht >= DHT_PERIOD_MS) {
    lastDht = ms;
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      lastTemp = t;
      lastHum = h;
    }
  }
  if (beepsLeft > 0 && ms >= nextBeepMs) {
    tone(PIN_BUZZER, 2000, 150);
    beepsLeft--;
    nextBeepMs = ms + 300;
  }
  if (tracker.inOutage() && ms - lastReminderMs > 30000) {
    lastReminderMs = ms;
    startBeeps(2);
  }

  maintainNetwork(ms);
  if (mqtt.connected()) {
    flushQueue();
    if (ms - lastTele >= TELEMETRY_MS) {
      lastTele = ms;
      char buf[256];
      format_telemetry_json(buf, sizeof buf, DEVICE_ID, nowUnix(), lastTemp, lastHum, tracker.present(), tracker.stats(), WiFi.RSSI());
      mqtt.publish(topicTelemetry.c_str(), buf);
      Serial.print("MQTT telemetry -> ");
      Serial.println(buf);
    }
  }
  if (ms - lastLcd >= 1000) {
    lastLcd = ms;
    updateLcd(nowUnix());
  }
}
