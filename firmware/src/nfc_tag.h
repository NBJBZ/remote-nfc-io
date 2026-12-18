#pragma once

#include <Arduino.h>

void nfcBegin();
bool nfcRead(String& json);   // 检测到卡片 -> 填充 json 并返回 true
void nfcPowerDown();          // 休眠前关闭天线并软断电
