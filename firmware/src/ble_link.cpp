#include "ble_link.h"
#include "config.h"

#include <NimBLEDevice.h>
#include <esp_mac.h>

#define BLE_SVC "FFE0"
#define BLE_RX  "FFE1"
#define BLE_TX  "FFE2"

static NimBLECharacteristic* txChar = nullptr;
static std::function<void(const String&)> onCmd;
static volatile bool connFlag = false;
static uint32_t discAt = 0;
static bool started = false;

String bleDeviceName() {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_BT);
  char b[16];
  snprintf(b, sizeof(b), "NFC-%02X%02X%02X", mac[3], mac[4], mac[5]);
  return String(b);
}

class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override {
    connFlag = true;
    Serial.println("[ble] connected");
  }
  void onDisconnect(NimBLEServer*) override {
    connFlag = false;
    discAt = millis();
    Serial.println("[ble] disconnected, re-advertising");
    NimBLEDevice::getAdvertising()->start();
  }
};

class RxCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    String cmd(v.c_str());
    cmd.trim();
    if (!cmd.length()) return;
    Serial.printf("[ble] cmd: %s\n", cmd.c_str());
    if (onCmd) onCmd(cmd);
  }
};

void bleBegin() {
  if (started) return;
  started = true;
  NimBLEDevice::init(bleDeviceName().c_str());
  NimBLEDevice::setMTU(185);
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);

  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new ServerCB());

  NimBLEService* svc = srv->createService(BLE_SVC);
  txChar = svc->createCharacteristic(BLE_TX, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rx =
      svc->createCharacteristic(BLE_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new RxCB());
  svc->start();

  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC);
  adv->setScanResponse(true);
  adv->start();
  Serial.printf("[ble] advertising as %s\n", bleDeviceName().c_str());
}

void bleStop() {
  if (!started) return;
  NimBLEDevice::deinit(true);
  started = false;
  connFlag = false;
  txChar = nullptr;
}

bool bleConnected() { return connFlag; }

uint32_t bleSinceDisconnect() {
  if (connFlag || !discAt) return 0;
  return millis() - discAt;
}

void bleNotifyLine(const String& line) {
  if (!connFlag || !txChar) return;
  String s = line + "\n";
  const size_t CH = 18;   // 保守分片，兼容 MTU 23
  for (size_t i = 0; i < s.length(); i += CH) {
    size_t n = s.length() - i > CH ? CH : s.length() - i;
    txChar->setValue((uint8_t*)s.c_str() + i, n);
    txChar->notify();
    delay(8);
  }
}

void bleOnCommand(std::function<void(const String&)> cb) { onCmd = cb; }
