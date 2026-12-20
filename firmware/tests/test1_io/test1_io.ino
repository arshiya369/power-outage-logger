const int PIN_MAINS = 27;
const int PIN_BUZZER = 25;
const int PIN_LED_OK = 26;
const int PIN_LED_ALERT = 14;
int lastLevel = -1;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_MAINS, INPUT);
  pinMode(PIN_LED_OK, OUTPUT);
  pinMode(PIN_LED_ALERT, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Serial.println("TEST1 outputs and switch");
  digitalWrite(PIN_LED_OK, HIGH);
  delay(700);
  digitalWrite(PIN_LED_OK, LOW);
  Serial.println("green LED blinked");
  digitalWrite(PIN_LED_ALERT, HIGH);
  delay(700);
  digitalWrite(PIN_LED_ALERT, LOW);
  Serial.println("red LED blinked");
  tone(PIN_BUZZER, 1000, 200);
  delay(400);
  tone(PIN_BUZZER, 2000, 200);
  delay(400);
  Serial.println("buzzer played two tones");
  Serial.println("now move the slide switch");
}

void loop() {
  int level = digitalRead(PIN_MAINS);
  if (level != lastLevel) {
    lastLevel = level;
    Serial.printf("switch pin 27 = %s\n", level == HIGH ? "HIGH" : "LOW");
    digitalWrite(PIN_LED_OK, level == HIGH);
    digitalWrite(PIN_LED_ALERT, level == LOW);
  }
  delay(20);
}
