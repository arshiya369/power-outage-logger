#include <Wire.h>
#include <RTClib.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

DHT dht(15, DHT22);
RTC_DS1307 rtc;
LiquidCrystal_I2C lcd(0x27, 16, 2);
uint32_t startUnix = 0;
uint32_t startMs = 0;

void showLine(int row, const char* text) {
  char b[17];
  snprintf(b, sizeof b, "%-16.16s", text);
  lcd.setCursor(0, row);
  lcd.print(b);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  dht.begin();
  bool found = rtc.begin();
  Serial.println(found ? "PASS rtc found" : "FAIL rtc not found");
  if (!rtc.isrunning()) {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    Serial.println("rtc was stopped and was set from compile time");
  }
  showLine(0, "TEST2 sensors");
  delay(1000);
  startUnix = rtc.now().unixtime();
  startMs = millis();
}

void loop() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  DateTime now = rtc.now();
  uint32_t elapsed = (millis() - startMs) / 1000;
  uint32_t rtcDelta = now.unixtime() - startUnix;
  bool dhtOk = !isnan(t) && !isnan(h) && t > -40 && t < 80 && h >= 0 && h <= 100;
  bool rtcOk = elapsed < 3 || (rtcDelta + 1 >= elapsed && rtcDelta <= elapsed + 1);
  char l0[40];
  char l1[40];
  snprintf(l0, sizeof l0, "T:%.1fC H:%.0f%%", t, h);
  snprintf(l1, sizeof l1, "RTC %02d:%02d:%02d", now.hour(), now.minute(), now.second());
  showLine(0, l0);
  showLine(1, l1);
  Serial.printf("%s DHT t=%.1f h=%.1f | %s RTC elapsed=%lus rtc_delta=%lus\n", dhtOk ? "PASS" : "FAIL", t, h, rtcOk ? "PASS" : "FAIL", (unsigned long)elapsed, (unsigned long)rtcDelta);
  delay(2500);
}
