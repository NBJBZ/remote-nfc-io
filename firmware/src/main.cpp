#include <Arduino.h>
#include "driver/gpio.h"

#include "config.h"
#include "nfc_tag.h"
#include "ble_link.h"

static uint32_t lastPoll = 0;
static bool     everConnected = false;
static bool     wantSleep = false;
static uint32_t holdUntil = 0;          // 串口 k 命令：测试期间不休眠

static uint8_t  act = 0;                // 1=读 2=写
static uint32_t actUntil = 0;
static String   actUrl;

static bool     contRead = false;       // 连续寻卡模式（串口 c，读到即停）
static uint32_t contAt = 0;
static uint32_t contCnt = 0;

static uint32_t readUntil = 0;          // 收到 READ 后的寻卡窗口

static void led(bool on) { digitalWrite(PIN_LED, on ? HIGH : LOW); }

// ESP32-C3 没有 RTC IO 上拉 API，改用「数字上拉 + 深睡 hold」把电平锁住，替代外部 10k 电阻
static void armWakePin() {
  gpio_num_t pin = (gpio_num_t)PIN_WAKE;
  gpio_set_direction(pin, GPIO_MODE_INPUT);
  gpio_pulldown_dis(pin);
  gpio_pullup_en(pin);
  gpio_hold_en(pin);
  gpio_deep_sleep_hold_en();
  gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
}

// 只配唤醒源就睡，用于硬件尚未初始化时的假唤醒重睡
static void sleepNow() {
  armWakePin();
  delay(50);
  esp_deep_sleep_start();
}

static void goSleep() {
  Serial.println("[sys] deep sleep");
  bleNotifyLine("BYE");
  delay(120);
  bleStop();
  nfcPowerDown();
  led(false);
  sleepNow();
}

// ---------- 串口自测 ----------

static void printHelp() {
  Serial.println();
  Serial.println("===== RC522 自测（不用手机）=====");
  Serial.println(" t             硬件自检（SPI/芯片/天线）");
  Serial.println(" d             连续读 30 次版本寄存器（查虚焊）");
  Serial.println(" c             连续寻卡，读到即停（纯测试）");
  Serial.println(" r             读卡，5 秒内把卡贴到天线");
  Serial.println(" w             写入测试网址到 NTAG");
  Serial.println(" w https://x   写入指定网址");
  Serial.println(" k             保持唤醒 10 分钟");
  Serial.println(" s             立即休眠");
  Serial.println("================================");
}

static void doReadOnce() {
  String json;
  if (nfcRead(json)) {
    Serial.printf("[card] %s\n", json.c_str());
    act = 0;
  }
}

static void doWriteOnce() {
  String err;
  if (nfcWriteUrl(actUrl, err)) {
    Serial.printf("[write] ok -> %s\n", actUrl.c_str());
    delay(80);
    String json;
    if (nfcRead(json)) Serial.printf("[verify] %s\n", json.c_str());
    act = 0;
  } else if (err != "未检测到卡片" && err != "选卡失败") {
    Serial.printf("[write] fail: %s\n", err.c_str());
    act = 0;
  }
}

static void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (!line.length()) return;
  char c = tolower(line.charAt(0));
  contRead = false;                       // 任何输入都退出连续寻卡

  if (c == 'c') {
    contRead = true;
    contCnt = 0;
    contAt = 0;
    Serial.println("[test] 连续寻卡中：贴卡即报告并停止，按其他键中断");
  } else if (c == 't') {
    Serial.println(nfcSelfTest());
  } else if (c == 'd') {
    Serial.println("[test] 连续 30 次读版本寄存器…");
    uint8_t ok = 0;
    for (uint8_t i = 0; i < 30; i++) {
      uint8_t v = nfcVersionReg();
      if (v == 0x91 || v == 0x92 || v == 0x88 || v == 0x12) ok++;
      Serial.printf("%02X ", v);
      delay(60);
    }
    Serial.printf("\n[test] 有效读数 %u/30\n", ok);
  } else if (c == 'r') {
    act = 1;
    actUntil = millis() + 10000;
    Serial.println("[sys] 请贴卡（10 秒）…");
  } else if (c == 'w') {
    actUrl = line.length() > 1 ? line.substring(1) : "";
    actUrl.trim();
    if (!actUrl.length()) actUrl = "https://github.com/NBJBZ/remote-nfc-io";
    act = 2;
    actUntil = millis() + 5000;
    Serial.printf("[sys] 请贴空白 NTAG（5 秒），写入 %s\n", actUrl.c_str());
  } else if (c == 'k') {
    holdUntil = millis() + 600000UL;
    Serial.println("[sys] 保持唤醒 10 分钟");
  } else if (c == 's') {
    wantSleep = true;
  } else {
    printHelp();
  }
}

// ---------- BLE 指令 ----------

static void onCmd(const String& cmd) {
  String c = cmd;
  c.toUpperCase();
  if (c == "READ") {
    readUntil = millis() + 15000;       // 只在收到指令后寻卡 15 秒
    bleNotifyLine("OK READ");
  } else if (c == "STOP") {
    readUntil = 0;
    bleNotifyLine("OK STOP");
  } else if (c.startsWith("WRITE ")) {
    actUrl = cmd.substring(6);
    act = 2;
    actUntil = millis() + 8000;
    bleNotifyLine("OK WRITE");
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
  delay(300);
  // 若是按键唤醒，等手指松开再开始广播
  for (uint32_t t0 = millis(); digitalRead(PIN_WAKE) == LOW && millis() - t0 < 3000;)
    delay(10);

  // 内部上拉抗干扰弱：GPIO 唤醒后按键已松开说明是干扰触发，直接回睡
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO && digitalRead(PIN_WAKE) == HIGH)
    sleepNow();

  nfcBegin();
  bleBegin();
  bleOnCommand(onCmd);
  Serial.printf("\n[sys] remote-nfc-io fw=%s name=%s\n", FW_VERSION,
                bleDeviceName().c_str());
  // 开机只报状态，不做 PCD_PerformSelfTest（它会软复位芯片，容易打乱刚初始化的状态）
  Serial.printf("[nfc] VersionReg=0x%02X TxControl=0x%02X\n", nfcVersionReg(), nfcTxControl());
  printHelp();
}

void loop() {
  handleSerial();

  // 连续寻卡模式：不做任何自愈，纯轮询，读到即停
  if (contRead) {
    if (millis() - contAt >= 400) {
      contAt = millis();
      contCnt++;
      String json;
      if (nfcRead(json)) {
        Serial.printf("[card] %s\n", json.c_str());
        Serial.printf("[test] 第 %u 次寻卡命中，已停止\n", contCnt);
        bleNotifyLine("CARD " + json);
        contRead = false;
      } else if (contCnt % 5 == 0) {
        Serial.printf("[scan] 已寻 %u 次，ver=0x%02X\n", contCnt, nfcVersionReg());
      }
    }
    led((millis() / 400) % 2);
    return;
  }

  // 每 2 秒检查读卡器是否还活着，天线掉了自动补开（虚焊/掉压时会看到日志）
  static uint32_t lastHealth = 0;
  if (!act && millis() - lastHealth > 2000) {
    lastHealth = millis();
    nfcCheckAndRecover();
  }

  bool conn = bleConnected();
  if (conn) everConnected = true;

  // 读/写任务：5~8 秒等待窗口
  if (act) {
    if (millis() > actUntil) {
      Serial.println("[sys] 超时，未检测到卡片");
      act = 0;
    } else if (act == 1) {
      doReadOnce();
    } else {
      doWriteOnce();
    }
  }

  // 只在收到 READ 后的窗口内寻卡：读到一张就停，避免持续扫描
  if (conn && !act) {
    if (readUntil && millis() > readUntil) {
      readUntil = 0;
      Serial.println("[nfc] 读卡窗口结束，未读到卡片");
      bleNotifyLine("ERR NO_CARD");
    } else if (readUntil && millis() - lastPoll >= CARD_POLL) {
      lastPoll = millis();
      String json;
      if (nfcRead(json)) {
        readUntil = 0;
        Serial.printf("[card] %s\n", json.c_str());
        bleNotifyLine("CARD " + json);
      }
    }
  }

  // 状态灯：连接常亮，广播中慢闪
  led(conn ? true : (millis() / 400) % 2);

  if (wantSleep) goSleep();

#if !NFC_NO_SLEEP
  // 串口测试期间不休眠
  if (millis() < holdUntil) return;

  // 无人连接超时 / 断开后超时 → 休眠
  if (!conn) {
    uint32_t idle = everConnected ? bleSinceDisconnect() : millis();
    uint32_t limit = everConnected ? DISC_SLEEP : NO_CLIENT_SLEEP;
    if (idle > limit) goSleep();
  }
#endif
}
