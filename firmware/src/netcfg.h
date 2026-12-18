#pragma once

#include <Arduino.h>
#include "config.h"

struct Config {
  String ssid, pass;                         // WiFi
  String host = DEFAULT_MQTT_HOST;           // MQTT 服务器
  uint16_t port = DEFAULT_MQTT_PORT;
  String user, mqttPass;                     // MQTT 账号（可空）
  String base = DEFAULT_TOPIC_BASE;          // 主题前缀
  bool hasWifi() const { return ssid.length() > 0; }
};

Config& cfg();
void    cfgLoad();
void    cfgSave();
String  deviceId();                          // MAC 派生，形如 nfc-c3a1b2

bool wifiConnect(uint32_t timeoutMs);
bool portalStart();                          // 开 AP + 配置页
void portalLoop();
bool portalActive();
