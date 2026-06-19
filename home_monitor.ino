#include <WiFiS3.h>
#include <WebSocketsServer.h>
#include "Arduino_LED_Matrix.h"
#include "arduino_secrets.h"

// --- 핀 정의 ---
#define PIR_PIN   3
#define DOOR_PIN  4

// --- 상수 ---
const unsigned long DEBOUNCE_MS   = 50;
const unsigned long PING_INTERVAL = 30000UL;
const unsigned long ALARM_BLINK   = 300UL;   // 경보 깜빡임 간격

// --- LED 프레임 ---
// 경보 ON 프레임 (전체 켜짐)
byte alarmOnFrame[8][12];   // 런타임에 memset으로 채움

// 경보 OFF 프레임 (전체 꺼짐)
byte alarmOffFrame[8][12] = {
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0}
};

// 대기 상태 프레임 (눈 모양)
byte idleFrame[8][12] = {
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,1,1,0,0,0,0,1,1,0,0,0},
  {1,0,0,1,0,0,1,0,0,1,0,0},
  {1,0,1,1,0,0,1,0,1,1,0,0},
  {1,0,0,1,0,0,1,0,0,1,0,0},
  {0,1,1,0,0,0,0,1,1,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,0,0,0}
};

// --- 전역 객체 ---
WebSocketsServer webSocket(81);
ArduinoLEDMatrix matrix;

// --- 상태 변수 ---
int  prevPirState  = LOW;
int  prevDoorState = HIGH; // INPUT_PULLUP: 닫힘 = LOW

bool alarmActive    = false;
bool alarmLedState  = false;
unsigned long lastDoorChange  = 0;
unsigned long lastPirChange   = 0;
unsigned long lastPing        = 0;
unsigned long lastAlarmBlink  = 0;

// --- WebSocket 이벤트 핸들러 ---
void onWebSocketEvent(uint8_t num, WStype_t type,
                      uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    Serial.print("클라이언트 연결: ");
    Serial.println(num);
    // 현재 상태를 신규 연결에 즉시 전송
    String initMsg = "{\"type\":\"status\",\"motion\":";
    initMsg += (prevPirState == HIGH) ? "true" : "false";
    initMsg += ",\"door\":\"";
    initMsg += (prevDoorState == LOW) ? "open" : "closed";
    initMsg += "\"}";
    webSocket.sendTXT(num, initMsg);
  } else if (type == WStype_DISCONNECTED) {
    Serial.print("클라이언트 연결 해제: ");
    Serial.println(num);
  }
}

// --- 모든 클라이언트에 이벤트 브로드캐스트 ---
void broadcast(String msg) {
  webSocket.broadcastTXT(msg);
  Serial.println("브로드캐스트: " + msg);
}

void setup() {
  Serial.begin(9600);

  // 핀 설정
  pinMode(PIR_PIN,  INPUT);
  pinMode(DOOR_PIN, INPUT_PULLUP);

  // 경보 ON 프레임 (전체 1로 채우기)
  memset(alarmOnFrame, 1, sizeof(alarmOnFrame));

  // LED 매트릭스
  matrix.begin();
  matrix.loadFrame(idleFrame);

  // WiFi 연결
  Serial.print("WiFi 연결 중...");
  WiFi.begin(SECRET_SSID, SECRET_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(" 완료");
  Serial.print("보드 IP: ");
  Serial.println(WiFi.localIP());
  Serial.println("브라우저에서: ws://<보드IP>:81");

  // PIR 안정화 대기
  Serial.println("PIR 안정화 중 (20초)...");
  delay(20000);
  Serial.println("모니터링 시작");

  // WebSocket 서버 시작
  webSocket.begin();
  webSocket.onEvent(onWebSocketEvent);

  prevPirState  = digitalRead(PIR_PIN);
  prevDoorState = digitalRead(DOOR_PIN);
}

void loop() {
  webSocket.loop();

  unsigned long now = millis();

  // --- PIR 모션 감지 ---
  int pirNow = digitalRead(PIR_PIN);
  if (pirNow != prevPirState && now - lastPirChange > DEBOUNCE_MS) {
    lastPirChange = now;
    prevPirState  = pirNow;

    if (pirNow == HIGH) {
      broadcast("{\"type\":\"motion\",\"state\":\"detected\"}");
      alarmActive = true;
    } else {
      broadcast("{\"type\":\"motion\",\"state\":\"clear\"}");
      // 도어도 닫혔으면 경보 해제
      if (prevDoorState != LOW) alarmActive = false;
    }
  }

  // --- 도어 스위치 ---
  int doorNow = digitalRead(DOOR_PIN);
  if (doorNow != prevDoorState && now - lastDoorChange > DEBOUNCE_MS) {
    lastDoorChange = now;
    prevDoorState  = doorNow;

    if (doorNow == LOW) {
      broadcast("{\"type\":\"door\",\"state\":\"open\"}");
      alarmActive = true;
    } else {
      broadcast("{\"type\":\"door\",\"state\":\"closed\"}");
      if (prevPirState == LOW) alarmActive = false;
    }
  }

  // --- LED 매트릭스 경보/대기 ---
  if (alarmActive) {
    if (now - lastAlarmBlink >= ALARM_BLINK) {
      lastAlarmBlink = now;
      alarmLedState  = !alarmLedState;
      matrix.loadFrame(alarmLedState ? alarmOnFrame : alarmOffFrame);
    }
  } else {
    matrix.loadFrame(idleFrame);
  }

  // --- 30초 생존 신호 ---
  if (now - lastPing >= PING_INTERVAL) {
    lastPing = now;
    broadcast("{\"type\":\"ping\"}");
  }
}
