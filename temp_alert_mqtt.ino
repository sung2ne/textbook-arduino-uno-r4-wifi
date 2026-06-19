#include <WiFiS3.h>
#include <PubSubClient.h>
#include "Arduino_LED_Matrix.h"
#include "arduino_secrets.h"

char ssid[] = SECRET_SSID;
char pass[] = SECRET_PASS;
const char* broker   = "broker.hivemq.com";
const char* clientId = "r4wifi-temp-001";

const char* TOPIC_TEMP  = "home/sensor/temperature";
const char* TOPIC_ALERT = "home/alert/temp";
const char* TOPIC_ACK   = "home/alert/ack";

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
ArduinoLEDMatrix matrix;

// 웃는 얼굴 (NORMAL)
byte normalFrame[8][12] = {
  {0,0,0,1,1,1,1,0,0,0,0,0},
  {0,0,1,0,0,0,0,1,0,0,0,0},
  {0,1,0,1,0,0,1,0,1,0,0,0},
  {0,1,0,0,0,0,0,0,1,0,0,0},
  {0,1,0,1,0,0,1,0,1,0,0,0},
  {0,1,0,0,1,1,0,0,1,0,0,0},
  {0,0,1,0,0,0,0,1,0,0,0,0},
  {0,0,0,1,1,1,1,0,0,0,0,0}
};

// 더운 표정 (HOT)
byte hotFrame[8][12] = {
  {0,1,1,0,0,0,0,1,1,0,0,0},
  {1,1,1,1,0,0,1,1,1,1,0,0},
  {1,1,1,1,0,0,1,1,1,1,0,0},
  {0,1,1,0,0,0,0,1,1,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,1,0,0,0,0,0,0,1,0,0,0},
  {0,0,1,1,1,1,1,1,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0}
};

// 추운 표정 (COLD)
byte coldFrame[8][12] = {
  {1,0,0,0,0,0,0,0,0,0,0,1},
  {0,1,0,0,0,0,0,0,0,0,1,0},
  {0,0,1,0,0,0,0,0,0,1,0,0},
  {0,0,0,1,0,0,0,0,1,0,0,0},
  {0,0,0,0,1,0,0,1,0,0,0,0},
  {0,0,0,0,0,1,1,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,1,0,0,0,0,0,0,0,0,1,0}
};

float readTemperature() {
  // LM35: 10mV/°C, 5V 기준 전압
  float voltage = analogRead(A0) * (5.0 / 1023.0);
  return voltage * 100.0;
}

void onMessage(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  Serial.print("ACK 수신: ");
  Serial.println(msg);
}

void reconnect() {
  while (!mqtt.connected()) {
    Serial.print("MQTT 연결 시도...");
    if (mqtt.connect(clientId)) {
      Serial.println("완료");
      mqtt.subscribe(TOPIC_ACK);
    } else {
      Serial.print("실패, rc=");
      Serial.print(mqtt.state());
      Serial.println(" 3초 후 재시도");
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(9600);
  matrix.begin();
  matrix.loadFrame(normalFrame);

  Serial.print("WiFi 연결 중...");
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" 완료");

  mqtt.setServer(broker, 1883);
  mqtt.setCallback(onMessage);
  reconnect();
}

void loop() {
  if (!mqtt.connected()) reconnect();
  mqtt.loop();

  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 10000) {
    lastCheck = millis();

    float temp = readTemperature();
    String payload = String(temp, 1);

    // 온도 수치 발행 (retain=true)
    mqtt.publish(TOPIC_TEMP, payload.c_str(), true);
    Serial.print("온도: ");
    Serial.print(payload);
    Serial.println("°C");

    // 상태 판단 및 알림 발행
    if (temp > 30.0) {
      matrix.loadFrame(hotFrame);
      mqtt.publish(TOPIC_ALERT, "HIGH", true);
      Serial.println("상태: HIGH");
    } else if (temp < 15.0) {
      matrix.loadFrame(coldFrame);
      mqtt.publish(TOPIC_ALERT, "LOW", true);
      Serial.println("상태: LOW");
    } else {
      matrix.loadFrame(normalFrame);
      mqtt.publish(TOPIC_ALERT, "NORMAL", true);
      Serial.println("상태: NORMAL");
    }
  }
}
