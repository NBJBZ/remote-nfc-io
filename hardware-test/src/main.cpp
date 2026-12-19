/**
 * RC522 交叉验证（ESP32-WROOM-32）
 * 用途：换一块 MCU 验证 RC522 模块本身是好是坏。
 * 接线（WROOM-32 的 VSPI，注意 GPIO6~11 是 Flash 专用，严禁使用）：
 *   RC522 3.3V -> 3V3      GND -> GND
 *   SCK  -> GPIO18         MISO -> GPIO19
 *   MOSI -> GPIO23         SDA(NSS) -> GPIO5
 *   RST  -> GPIO22         IRQ -> 不接
 */

#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>

#define PIN_SCK   18
#define PIN_MISO  19
#define PIN_MOSI  23
#define PIN_SS    5
#define PIN_RST   22

MFRC522 rfid(PIN_SS, PIN_RST);

static const uint8_t KEYS[][6] = {
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},
    {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5},
    {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},
};

static void hexdump(const uint8_t* d, uint8_t n) {
  char buf[3 * 16 + 1];
  for (uint8_t i = 0; i < n; i++) sprintf(buf + i * 3, "%02X ", d[i]);
  Serial.print(buf);
  Serial.print(" |");
  for (uint8_t i = 0; i < n; i++) Serial.print(d[i] >= 0x20 && d[i] < 0x7F ? (char)d[i] : '.');
  Serial.println("|");
}

static bool auth(uint8_t block) {
  for (uint8_t k = 0; k < sizeof(KEYS) / 6; k++) {
    for (uint8_t t = 0; t < 2; t++) {
      MFRC522::MIFARE_Key key;
      memcpy(key.keyByte, KEYS[k], 6);
      uint8_t cmd = t ? MFRC522::PICC_CMD_MF_AUTH_KEY_B : MFRC522::PICC_CMD_MF_AUTH_KEY_A;
      if (rfid.PCD_Authenticate(cmd, block, &key, &rfid.uid) == MFRC522::STATUS_OK) return true;
    }
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(400);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  rfid.PCD_Init();
  delay(50);

  uint8_t v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("\n===== RC522 交叉验证 (ESP32-WROOM-32) =====\n");
  Serial.printf("VersionReg = 0x%02X ", v);
  if (v == 0x00 || v == 0xFF)
    Serial.println("-> SPI 不通（查 MISO/SCK/MOSI/NSS/3.3V/GND/RST）");
  else if (v == 0x91 || v == 0x92)
    Serial.println("-> MFRC522 正常");
  else
    Serial.println("-> clone 芯片（可用）");

  rfid.PCD_AntennaOn();
  Serial.printf("TxControl  = 0x%02X\n", rfid.PCD_ReadRegister(MFRC522::TxControlReg));
  Serial.println("把卡贴到天线，自动寻卡（每 300ms 一次）…\n");
}

void loop() {
  static uint32_t lastHealth = 0;
  if (millis() - lastHealth > 5000) {
    lastHealth = millis();
    Serial.printf("[health] ver=0x%02X tx=0x%02X\n",
                  rfid.PCD_ReadRegister(MFRC522::VersionReg),
                  rfid.PCD_ReadRegister(MFRC522::TxControlReg));
  }

  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    delay(300);
    return;
  }

  Serial.print("UID = ");
  for (uint8_t i = 0; i < rfid.uid.size; i++) Serial.printf("%02X", rfid.uid.uidByte[i]);
  MFRC522::PICC_Type t = rfid.PICC_GetType(rfid.uid.sak);
  Serial.printf("  SAK=0x%02X  type=%s\n", rfid.uid.sak, rfid.PICC_GetTypeName(t));

  if (t == MFRC522::PICC_TYPE_MIFARE_1K || t == MFRC522::PICC_TYPE_MIFARE_4K) {
    for (uint8_t s = 1; s <= 3; s++) {
      if (!auth(s * 4)) {
        Serial.printf("  扇区 %u: 认证失败（密钥不在内置表）\n", s);
        continue;
      }
      for (uint8_t b = 0; b < 3; b++) {
        uint8_t data[18];
        uint8_t size = sizeof(data);
        if (rfid.MIFARE_Read(s * 4 + b, data, &size) == MFRC522::STATUS_OK) {
          Serial.printf("  块 %2u: ", s * 4 + b);
          hexdump(data, 16);
        }
      }
    }
  }
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  delay(500);
}
