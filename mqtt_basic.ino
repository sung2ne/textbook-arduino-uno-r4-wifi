#include <WiFiS3.h>
#include <PubSubClient.h>
#include "arduino_secrets.h"

char ssid[] = SECRET_SSID;
char pass[] = SECRET_PASS;
const char* mqttBroker = "broker.hivemq.com";
const int mqttPort = 1883;
const char* clientId = "r4wifi-001";  // 고유해야 함!

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

void onMessage(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  Serial.print("수신 [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(msg);
}

void reconnectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("MQTT 연결 시도...");
    if (mqttClient.connect(clientId)) {
      Serial.println("완료");
      mqttClient.subscribe("home/led/cmd");  // 명령 구독
    } else {
      Serial.print("실패, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" 5초 후 재시도");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(9600);
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) delay(500);
  Serial.println("WiFi 연결 완료");

  mqttClient.setServer(mqttBroker, mqttPort);
  mqttClient.setCallback(onMessage);

  reconnectMQTT();
}

void loop() {
  if (!mqttClient.connected()) reconnectMQTT();
  mqttClient.loop();  // 필수: 매 loop마다 호출

  // 5초마다 온도 발행
  static unsigned long lastPublish = 0;
  if (millis() - lastPublish > 5000) {
    lastPublish = millis();
    String temp = String(analogRead(A0) * 0.1);  // 예시 값
    mqttClient.publish("home/sensor/temp", temp.c_str());
    Serial.print("발행: ");
    Serial.println(temp);
  }
}
