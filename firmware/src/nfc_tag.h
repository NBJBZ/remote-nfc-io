#pragma once

#include <Arduino.h>

void nfcBegin();
bool nfcRead(String& json);   // 检测到卡片 -> 填充 json 并返回 true
bool nfcWriteUrl(const String& url, String& err);   // 写 NDEF 网址到 NTAG（Type 2）
String nfcSelfTest();         // SPI/芯片/天线自检文本
uint8_t nfcVersionReg();      // 直接读版本寄存器，用于判虚焊
uint8_t nfcTxControl();       // 天线控制寄存器
bool nfcCheckAndRecover();    // 轻量健康检查（只读，不主动复位）
void nfcPowerDown();          // 休眠前关闭天线并软断电
