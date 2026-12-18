#include <Arduino.h>

#include "config.h"
#include "nfc_tag.h"
#include "ble_link.h"

static uint32_t lastPoll = 0;
static uint32_t lastCardAt = 0;
static String   lastUid;
static bool     everConnected = false;
static bool     wantSleep = false;

static void led(bool on) { digitalWrite(PIN_LED, on ? HIGH : LOW); }

static void goSleep() {
  Serial.println("[sys] deep sleep");
  bleNotifyLine("BYE");
  delay(120);
  bleStop();
  nfcPowerDown();
  led(false);
  // 深度睡眠唤醒：GPIO0 低电平（按键外接 10k 上拉）
  pinMode(PIN_WAKE, INPUT_PULLUP);
  gpio_wakeup_enable((gpio_num_t)PIN_WAKE, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  delay(50);
  esp_deep_sleep_start();
}

static void onCmd(const String& cmd) {
  String c = cmd;
  c.toUpperCase();
  if (c == "READ") {
    bleNotifyLine("OK READ");
  } else if (c == "PING") {
    bleNotifyLine("PONG");
  } else if (c == "INFO") {
    bleNotifyLine("INFO {\"id\":\"" + bleDeviceName() + "\",\"fw\":\"" FW_VERSION "\"}");
  } else if (c == "SLEEP") {
    wantSleep = true;
  } else {
    bleNotifyLine("ERR " + c);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_WAKE, INPUT_PULLUP);
  delay(30);
  // 若是按键唤醒，等手指松开再开始广播
  for (uint32_t t0 = millis(); digitalRead(PIN_WAKE) == LOW && millis() - t0 < 3000;)
    delay(10);

  nfcBegin();
  bleBegin();
  bleOnCommand(onCmd);
  Serial.printf("\n[sys] remote-nfc-io fw=%s name=%s\n", FW_VERSION,
                bleDeviceName().c_str());
}

void loop() {
  bool conn = bleConnected();
  if (conn) everConnected = true;

  // 连接期间持续寻卡，读到即推送
  if (conn && millis() - lastPoll >= CARD_POLL) {
    lastPoll = millis();
    String json;
    if (nfcRead(json)) {
      String uid = json.substring(json.indexOf("\"uid\":\"") + 7);
      uid = uid.substring(0, uid.indexOf('"'));
      if (uid != lastUid || millis() - lastCardAt > CARD_COOLDOWN) {
        lastUid = uid;
        lastCardAt = millis();
        Serial.printf("[card] %s\n", json.c_str());
        bleNotifyLine("CARD " + json);
      }
    }
  }

  // 状态灯：连接常亮，广播中慢闪
  led(conn ? true : (millis() / 400) % 2);

  if (wantSleep) goSleep();

  // 无人连接超时 / 断开后超时 → 休眠
  if (!conn) {
    uint32_t idle = everConnected ? bleSinceDisconnect() : millis();
    uint32_t limit = everConnected ? DISC_SLEEP : NO_CLIENT_SLEEP;
    if (idle > limit) goSleep();
  }
}
