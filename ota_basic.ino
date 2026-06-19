#include <WiFiS3.h>
#include <ArduinoOTA.h>
#include "arduino_secrets.h"

char ssid[] = SECRET_SSID;
char pass[] = SECRET_PASS;

void setup() {
  Serial.begin(9600);

  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) delay(500);
  Serial.println("WiFi 연결 완료");

  // OTA 설정
  ArduinoOTA.setHostname("r4wifi-ota");    // mDNS 호스트명
  ArduinoOTA.setPassword("my_secret_pw"); // 업로드 비밀번호

  ArduinoOTA.onStart([]() {
    String type = (ArduinoOTA.getCommand() == U_FLASH) ? "스케치" : "파일시스템";
    Serial.println("OTA 시작: " + type);
  });

  ArduinoOTA.onEnd([]() {
    Serial.println("OTA 완료. 재시작...");
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("진행: %u%%\r", progress * 100 / total);
  });

  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("오류[%u]: ", error);
    if (error == OTA_AUTH_ERROR) Serial.println("인증 실패");
    else if (error == OTA_BEGIN_ERROR) Serial.println("시작 실패");
    else if (error == OTA_CONNECT_ERROR) Serial.println("연결 실패");
    else if (error == OTA_RECEIVE_ERROR) Serial.println("수신 실패");
    else if (error == OTA_END_ERROR) Serial.println("완료 실패");
  });

  ArduinoOTA.begin();

  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
  Serial.println("Arduino IDE 포트 목록에서 보드 IP를 선택하세요.");
}

void loop() {
  ArduinoOTA.handle();  // 필수: 매 loop마다 호출

  // 실제 작업 코드...
}
