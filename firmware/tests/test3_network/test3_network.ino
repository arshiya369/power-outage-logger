#include <WiFi.h>
#include <PubSubClient.h>
#include <time.h>

WiFiClient net;
PubSubClient mqtt(net);
char topic[64];
char clientId[48];
volatile bool gotReply = false;
uint32_t sentAt = 0;
uint32_t rtt = 0;
int passCount = 0;
int failCount = 0;
int connectCount = 0;

void onMessage(char* t, byte* payload, unsigned int length) {
  gotReply = true;
  rtt = millis() - sentAt;
}

void setup() {
  Serial.begin(115200);
  snprintf(clientId, sizeof clientId, "t3-%08lx", (unsigned long)esp_random());
  snprintf(topic, sizeof topic, "iot-test/%s", clientId);
  WiFi.begin("Wokwi-GUEST", "", 6);
  uint32_t s = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - s < 20000) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("PASS wifi connected rssi=%d\n", WiFi.RSSI());
  } else {
    Serial.println("FAIL wifi not connected");
  }
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  s = millis();
  while (time(nullptr) < 1700000000 && millis() - s < 8000) delay(250);
  if (time(nullptr) >= 1700000000) {
    Serial.printf("PASS ntp unix=%lu\n", (unsigned long)time(nullptr));
  } else {
    Serial.println("FAIL ntp no time");
  }
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setCallback(onMessage);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(10);
  mqtt.setBufferSize(256);
}

void loop() {
  if (!mqtt.connected()) {
    if (mqtt.connect(clientId)) {
      connectCount++;
      mqtt.subscribe(topic);
      Serial.printf("PASS mqtt connected (connect #%d)\n", connectCount);
    } else {
      Serial.printf("FAIL mqtt connect state=%d\n", mqtt.state());
      delay(3000);
      return;
    }
  }
  gotReply = false;
  sentAt = millis();
  mqtt.publish(topic, "ping");
  uint32_t w = millis();
  while (!gotReply && millis() - w < 5000) {
    mqtt.loop();
    delay(10);
  }
  if (gotReply) {
    passCount++;
    Serial.printf("PASS loopback rtt=%lu ms (pass=%d fail=%d connects=%d)\n", (unsigned long)rtt, passCount, failCount, connectCount);
  } else {
    failCount++;
    Serial.printf("FAIL no loopback within 5 s (pass=%d fail=%d connects=%d)\n", passCount, failCount, connectCount);
  }
  delay(5000);
}
