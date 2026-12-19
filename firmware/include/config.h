#pragma once

#define FW_VERSION "1.2.0"

// ---------- RC522 (SPI) ----------
// 默认值对应 ESP32-WROOM-32 的 VSPI；可用 -D 覆盖
// 注意：WROOM-32 的 GPIO6~11 接 Flash，严禁使用
#ifndef PIN_SCK
#define PIN_SCK   18
#endif
#ifndef PIN_MISO
#define PIN_MISO  19
#endif
#ifndef PIN_MOSI
#define PIN_MOSI  23
#endif
#ifndef PIN_SS
#define PIN_SS    5
#endif
#ifndef PIN_RST
#define PIN_RST   22
#endif

// ---------- 板载资源 ----------
#ifndef PIN_LED
#define PIN_LED   2          // WROOM-32 开发板板载蓝灯
#endif

// 无唤醒按键的板子默认常驻不休眠（NFC_NO_SLEEP=1）
#ifndef NFC_NO_SLEEP
#define NFC_NO_SLEEP  1
#endif

// 深度睡眠唤醒脚（仅在接按键且关闭 NFC_NO_SLEEP 时有用）
#ifndef PIN_WAKE
#define PIN_WAKE  0
#endif

// ---------- 时间参数 ----------
#define CARD_POLL        150UL        // 寻卡轮询间隔
#define CARD_COOLDOWN    3000UL       // 同一张卡重复上报间隔
#define NO_CLIENT_SLEEP  120000UL     // 休眠模式下：2 分钟无人连接则休眠
#define DISC_SLEEP       20000UL      // 休眠模式下：断开 20s 无重连则休眠
