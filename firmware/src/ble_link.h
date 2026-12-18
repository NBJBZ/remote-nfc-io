#pragma once

#include <Arduino.h>
#include <functional>

// 自定义 16-bit UUID：服务 FFE0，写入 FFE1（手机→设备），通知 FFE2（设备→手机）
void bleBegin();
void bleStop();
bool bleConnected();
void bleNotifyLine(const String& line);            // 自动分片，尾部补 '\n'
void bleOnCommand(std::function<void(const String&)> cb);
uint32_t bleSinceDisconnect();                     // 未连接时返回断连毫秒数
String bleDeviceName();
