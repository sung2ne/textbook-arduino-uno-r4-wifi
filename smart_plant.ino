#include <WiFiS3.h>
#include <PubSubClient.h>
#include <DHT.h>
#include "Arduino_LED_Matrix.h"
#include "arduino_secrets.h"

// --- 핀 정의 ---
#define SOIL_PIN   A0
#define DHT_PIN    2
#define PUMP_PIN   7
#define DHT_TYPE   DHT11

// --- 보정값 (센서마다 다를 수 있음) ---
const int SOIL_DRY = 900;
const int SOIL_WET = 300;

// --- MQTT 설정 ---
const char* BROKER      = "broker.hivemq.com";
const char* CLIENT_ID   = "r4wifi-plant-001";
const char* T_SOIL      = "plant/soil";
const char* T_TEMP      = "plant/temp";
const char* T_HUMI      = "plant/humi";
const char* T_PUMP_CMD  = "plant/pump/cmd";

const unsigned long PUBLISH_INTERVAL = 30000UL;
const unsigned long PUMP_MAX_ON      = 5000UL;  // 최대 5초 작동

// --- 프레임 정의 ---
byte flowerFrame[8][12] = {
  {0,0,0,0,1,1,0,0,0,0,0,0},
  {0,0,0,1,0,0,1,0,0,0,0,0},
  {0,0,1,0,0,0,0,1,0,0,0,0},
  {0,1,0,0,1,1,0,0,1,0,0,0},
  {0,1,0,0,1,1,0,0,1,0,0,0},
  {0,0,1,0,0,0,0,1,0,0,0,0},
  {0,0,0,1,0,0,1,0,0,0,0,0},
  {0,0,0,0,1,1,0,0,0,0,0,0}
};
byte dropFrame[8][12] = {
  {0,0,0,0,1,0,0,0,0,0,0,0},
  {0,0,0,1,1,1,0,0,0,0,0,0},
  {0,0,1,0,0,0,1,0,0,0,0,0},
  {0,1,0,0,0,0,0,1,0,0,0,0},
  {0,1,0,0,0,0,0,1,0,0,0,0},
  {0,1,0,0,0,0,0,1,0,0,0,0},
  {0,0,1,0,0,0,1,0,0,0,0,0},
  {0,0,0,1,1,1,0,0,0,0,0,0}
};
byte skullFrame[8][12] = {
  {0,0,1,1,1,1,0,0,0,0,0,0},
  {0,1,0,0,0,0,1,0,0,0,0,0},
  {0,1,1,0,0,1,1,0,0,0,0,0},
  {0,1,0,0,0,0,1,0,0,0,0,0},
  {0,1,1,1,1,1,1,0,0,0,0,0},
  {0,0,1,0,1,0,1,0,0,0,0,0},
  {0,0,1,1,1,1,1,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0}
};

// --- 전역 객체 ---
WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);
DHT          dht(DHT_PIN, DHT_TYPE);
ArduinoLEDMatrix matrix;

unsigned long lastPublish  = 0;
unsigned long pumpOnTime   = 0;
bool          pumpRunning  = false;

// --- 토양 수분 퍼센트 변환 ---
int soilPercent(int raw) {
  return constrain(map(raw, SOIL_DRY, SOIL_WET, 0, 100), 0, 100);
}

// --- LED 상태 갱신 ---
void updateMatrix(int pct) {
  if (pct >= 60) {
    matrix.loadFrame(flowerFrame);
  } else if (pct >= 30) {
    matrix.loadFrame(dropFrame);
  } else {
    matrix.loadFrame(skullFrame);
  }
}

// --- MQTT 명령 수신 콜백 ---
void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];

  if (String(topic) == T_PUMP_CMD) {
    if (msg == "ON" && !pumpRunning) {
      digitalWrite(PUMP_PIN, HIGH);
      pumpOnTime  = millis();
      pumpRunning = true;
      Serial.println("펌프 ON");
    } else if (msg == "OFF") {
      digitalWrite(PUMP_PIN, LOW);
      pumpRunning = false;
      Serial.println("펌프 OFF");
    }
  }
}

// --- MQTT 재연결 ---
void reconnect() {
  while (!mqtt.connected()) {
    Serial.print("MQTT 연결 중...");
    if (mqtt.connect(CLIENT_ID)) {
      Serial.println("완료");
      mqtt.subscribe(T_PUMP_CMD);
    } else {
      Serial.print("실패(rc=");
      Serial.print(mqtt.state());
      Serial.println(") 5초 후 재시도");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(9600);
  pinMode(PUMP_PIN, OUTPUT);
  digitalWrite(PUMP_PIN, LOW);

  matrix.begin();
  matrix.loadFrame(dropFrame); // 초기 아이콘

  dht.begin();

  Serial.print("WiFi 연결 중...");
  WiFi.begin(SECRET_SSID, SECRET_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" 완료");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  mqtt.setServer(BROKER, 1883);
  mqtt.setCallback(onMqttMessage);
  reconnect();

  // 즉시 첫 발행
  lastPublish = millis() - PUBLISH_INTERVAL;
}

void loop() {
  // 1. MQTT 유지
  if (!mqtt.connected()) reconnect();
  mqtt.loop();

  // 2. 펌프 최대 시간 초과 시 자동 차단
  if (pumpRunning && (millis() - pumpOnTime > PUMP_MAX_ON)) {
    digitalWrite(PUMP_PIN, LOW);
    pumpRunning = false;
    Serial.println("펌프 자동 종료 (최대 시간 초과)");
  }

  // 3. 주기적 발행
  if (millis() - lastPublish >= PUBLISH_INTERVAL) {
    lastPublish = millis();

    // 토양 수분
    int rawSoil = analogRead(SOIL_PIN);
    int pct     = soilPercent(rawSoil);

    // 온습도
    float temp = dht.readTemperature();
    float humi = dht.readHumidity();

    if (isnan(temp) || isnan(humi)) {
      Serial.println("DHT11 읽기 실패 — 다음 주기에 재시도");
    } else {
      // 발행
      mqtt.publish(T_SOIL, String(pct).c_str(), true);
      mqtt.publish(T_TEMP, String(temp, 1).c_str(), true);
      mqtt.publish(T_HUMI, String(humi, 1).c_str(), true);

      Serial.print("토양: ");
      Serial.print(pct);
      Serial.print("% / 온도: ");
      Serial.print(temp);
      Serial.print("°C / 습도: ");
      Serial.print(humi);
      Serial.println("%");

      // LED 매트릭스 갱신
      updateMatrix(pct);
    }
  }
}
