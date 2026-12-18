#include "mqtt_bridge.h"
#include "netcfg.h"

#include <WiFi.h>
#include <PubSubClient.h>

static WiFiClient _net;
static PubSubClient _mqtt(_net);
static CmdHandler _onCmd;
static uint32_t _lastTry = 0;

String g_topicState;

static String topic(const char* leaf) {
  return cfg().base + "/" + deviceId() + "/" + leaf;
}

static void onPayload(char*, uint8_t* p, unsigned int n) {
  if (!_onCmd) return;
  String s;
  s.reserve(n);
  for (unsigned int i = 0; i < n; i++) s += (char)p[i];
  Serial.printf("[mqtt] cmd %s\n", s.c_str());
  _onCmd(s);
}

void mqttBegin() {
  _mqtt.setServer(cfg().host.c_str(), cfg().port);
  _mqtt.setBufferSize(2048);
  _mqtt.setKeepAlive(30);
  _mqtt.setCallback(onPayload);
  g_topicState = topic("state");
}

static bool connectBroker() {
  String cid = "nfc-" + deviceId();
  const char* will = "{\"online\":0}";
  bool ok = cfg().user.length()
                ? _mqtt.connect(cid.c_str(), cfg().user.c_str(), cfg().mqttPass.c_str(),
                                g_topicState.c_str(), 1, true, will)
                : _mqtt.connect(cid.c_str(), nullptr, nullptr, g_topicState.c_str(), 1, true, will);
  if (!ok) {
    Serial.printf("[mqtt] connect fail rc=%d\n", _mqtt.state());
    return false;
  }
  _mqtt.subscribe(topic("cmd").c_str(), 0);
  Serial.println("[mqtt] online");
  return true;
}

void mqttLoop() {
  if (!_mqtt.connected()) {
    if (millis() - _lastTry < 3000) return;
    _lastTry = millis();
    if (!connectBroker()) return;
    mqttPublishState(true, 0);
    return;
  }
  _mqtt.loop();
}

bool mqttConnected() { return _mqtt.connected(); }

void mqttDisconnect() {
  if (_mqtt.connected()) _mqtt.disconnect();
}

void mqttOnCmd(CmdHandler cb) { _onCmd = cb; }

void mqttPublishState(bool online, uint16_t sleepIn) {
  if (!_mqtt.connected()) return;
  char buf[160];
  snprintf(buf, sizeof(buf),
           "{\"online\":%d,\"ip\":\"%s\",\"rssi\":%d,\"fw\":\"%s\",\"sleep_in\":%u}",
           online ? 1 : 0, WiFi.localIP().toString().c_str(), WiFi.RSSI(), FW_VERSION,
           sleepIn);
  _mqtt.publish(g_topicState.c_str(), buf, true);
}

void mqttPublishCard(const String& json) {
  if (!_mqtt.connected()) return;
  String t = topic("card");
  _mqtt.publish(t.c_str(), json.c_str(), false);
}
