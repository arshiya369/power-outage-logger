#include <Wire.h>
#include <RTClib.h>

RTC_DS1307 rtc;
volatile uint32_t edgeMs = 0;
volatile int edgeLevel = -1;
volatile bool edgeFlag = false;

void IRAM_ATTR onEdge() {
  edgeMs = millis();
  edgeLevel = digitalRead(27);
  edgeFlag = true;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  rtc.begin();
  if (!rtc.isrunning()) rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  pinMode(27, INPUT);
  attachInterrupt(digitalPinToInterrupt(27), onEdge, CHANGE);
  Serial.println("TEST4 edge timestamps");
  Serial.println("toggle the slide switch: the sketch then blocks for 3 s on purpose");
}

void loop() {
  if (edgeFlag) {
    edgeFlag = false;
    uint32_t seenAt = rtc.now().unixtime();
    delay(3000);
    uint32_t afterBlock = rtc.now().unixtime();
    uint32_t age = (millis() - edgeMs) / 1000;
    uint32_t backdated = afterBlock - age;
    Serial.printf("edge level=%d | unix right after edge=%lu | after 3 s block=%lu | back-dated=%lu | %s\n", edgeLevel, (unsigned long)seenAt, (unsigned long)afterBlock, (unsigned long)backdated, (backdated == seenAt || backdated + 1 == seenAt || backdated == seenAt + 1) ? "PASS" : "FAIL");
  }
  delay(10);
}
