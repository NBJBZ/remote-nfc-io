#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoJson.h>

#include "config.h"
#include "netcfg.h"
#include "nfc_tag.h"
#include "mqtt_bridge.h"

static uint32_t lastActive = 0;
static uint32_t lastPoll = 0;
static uint32_t lastCardAt = 0;
static uint32_t awakeIdle = AWAKE_IDLE;
static String   lastUid;
static bool     mqttUp = false;
static bool     wantSleep = false;

static void led(bool on) { digitalWrite(PIN_LED, on ? HIGH : LOW); }

static void goSleep() {
  Serial.println("[sys] deep sleep");
  mqttPublishState(false, 0);
  delay(120);
  mqttDisconnect();
  nfcPowerDown();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  led(false);
  // 深度睡眠唤醒：GPIO0 低电平（按键外接 10k 上拉）
  pinMode(PIN_WAKE, INPUT_PULLUP);
  gpio_wakeup_enable((gpio_num_t)PIN_WAKE, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  delay(50);
  esp_deep_sleep_start();
}

static void onCmd(const String& payload) {
  StaticJsonDocument<256> d;
  if (deserializeJson(d, payload)) return;
  const char* cmd = d["cmd"] | "";
  if (!strcmp(cmd, "read")) {
    lastActive = millis();
    Serial.println("[cmd] read");
  } else if (!strcmp(cmd, "awake")) {
    uint32_t sec = d["sec"] | 600;
    awakeIdle = sec * 1000UL;
    lastActive = millis();
    Serial.printf("[cmd] awake %lus\n", (unsigned long)sec);
  } else if (!strcmp(cmd, "sleep")) {
    wantSleep = true;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_WAKE, INPUT_PULLUP);
  delay(50);
  // 若是按键唤醒，等手指松开再启动网络
  for (uint32_t t0 = millis(); digitalRead(PIN_WAKE) == LOW && millis() - t0 < 3000;)
    delay(10);

  cfgLoad();
  nfcBegin();
  Serial.printf("\n[sys] remote-nfc-io fw=%s id=%s\n", FW_VERSION, deviceId().c_str());

  if (!wifiConnect(WIFI_TIMEOUT)) {
    Serial.println("[wifi] 连接失败，进入配网模式");
    portalStart();
    return;
  }
  Serial.printf("[wifi] %s ip=%s\n", cfg().ssid.c_str(), WiFi.localIP().toString().c_str());
  mqttBegin();
  mqttOnCmd(onCmd);
  lastActive = millis();
}

void loop() {
  // ---- 配网模式 ----
  if (portalActive()) {
    portalLoop();
    led((millis() / 200) % 2);
    if (millis() > PORTAL_TIMEOUT) goSleep();
    return;
  }

  // ---- 网络 ----
  mqttLoop();
  bool up = mqttConnected();
  if (up && !mqttUp) {
    mqttUp = true;
    lastActive = millis();
    mqttPublishState(true, awakeIdle / 1000);
  } else if (!up && mqttUp) {
    mqttUp = false;
  }
  led(up);
  if (!up) {
    if (WiFi.status() != WL_CONNECTED && millis() - lastActive > 30000) {
      Serial.println("[wifi] 掉线，重连");
      WiFi.reconnect();
      lastActive = millis();
    }
  }

  // ---- 按键：手动触发一次读卡（延长唤醒） ----
  if (digitalRead(PIN_WAKE) == LOW) lastActive = millis();

  // ---- 寻卡 ----
  if (millis() - lastPoll >= CARD_POLL) {
    lastPoll = millis();
    String json;
    if (nfcRead(json)) {
      lastActive = millis();
      StaticJsonDocument<256> d;
      deserializeJson(d, json);
      String uid = (const char*)(d["uid"] | "");
      if (uid != lastUid || millis() - lastCardAt > CARD_COOLDOWN) {
        lastUid = uid;
        lastCardAt = millis();
        Serial.printf("[card] %s\n", json.c_str());
        mqttPublishCard(json);
      }
    }
  }

  if (wantSleep) goSleep();
  if (millis() - lastActive > awakeIdle) goSleep();
}
