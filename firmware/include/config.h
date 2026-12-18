#pragma once

#define FW_VERSION "1.1.0"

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
#define CARD_POLL        150UL        // 寻卡轮询间隔
#define CARD_COOLDOWN    3000UL       // 同一张卡重复上报间隔
#define NO_CLIENT_SLEEP  120000UL     // 上电后 2 分钟没人连接 → 休眠
#define DISC_SLEEP       20000UL      // 断开连接 20s 无重连 → 休眠
