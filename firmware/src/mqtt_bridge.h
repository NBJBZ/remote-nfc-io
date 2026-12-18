#pragma once

#include <Arduino.h>
#include <functional>

using CmdHandler = std::function<void(const String&)>;

void mqttBegin();
void mqttLoop();
bool mqttConnected();
void mqttDisconnect();
void mqttOnCmd(CmdHandler cb);
void mqttPublishState(bool online, uint16_t sleepIn);
void mqttPublishCard(const String& json);

extern String g_topicState;   // 便于 App 端对齐（base/<id>/state）
