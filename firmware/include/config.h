#pragma once

#define FW_VERSION "1.0.0"

// ---------- RC522 (SPI) ----------
#define PIN_SCK   4
#define PIN_MISO  5
#define PIN_MOSI  6
#define PIN_SS    7
#define PIN_RST   10

// ---------- 板载资源 ----------
#define PIN_LED   8
// 唤醒/读卡按键：ESP32-C3 深度睡眠只支持 GPIO0~GPIO5 唤醒，必须外接 10k 上拉到 3.3V
#define PIN_WAKE  0

// ---------- 时间参数 ----------
#define AP_PASSWORD      "nfcsetup"     // 配网热点密码
#define PORTAL_TIMEOUT   180000UL       // 未配网时开热点保持 3 分钟
#define WIFI_TIMEOUT     20000UL        // WiFi 连接超时
#define AWAKE_IDLE      60000UL         // 空闲 60s 自动休眠
#define CARD_COOLDOWN   3000UL          // 同一张卡重复上报间隔
#define CARD_POLL       150UL           // 寻卡轮询间隔

// ---------- 默认 MQTT ----------
#define DEFAULT_MQTT_HOST "broker.emqx.io"
#define DEFAULT_MQTT_PORT 1883
#define DEFAULT_TOPIC_BASE "nfc"
