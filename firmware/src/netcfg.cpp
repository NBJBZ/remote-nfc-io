#include "netcfg.h"

#include <WiFi.h>
#include <Preferences.h>
#include <WebServer.h>
#include <DNSServer.h>

static Config _cfg;
static Preferences _prefs;
static WebServer _server(80);
static DNSServer _dns;
static bool _portalUp = false;
static uint32_t _portalAt = 0;

Config& cfg() { return _cfg; }

String deviceId() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02x%02x%02x", mac[3], mac[4], mac[5]);
  return String(buf);
}

void cfgLoad() {
  _prefs.begin("netcfg", true);
  _cfg.ssid     = _prefs.getString("ssid", "");
  _cfg.pass     = _prefs.getString("pass", "");
  _cfg.host     = _prefs.getString("host", DEFAULT_MQTT_HOST);
  _cfg.port     = _prefs.getUShort("port", DEFAULT_MQTT_PORT);
  _cfg.user     = _prefs.getString("user", "");
  _cfg.mqttPass = _prefs.getString("mpass", "");
  _cfg.base     = _prefs.getString("base", DEFAULT_TOPIC_BASE);
  _prefs.end();
  if (!_cfg.base.length()) _cfg.base = DEFAULT_TOPIC_BASE;
}

void cfgSave() {
  _prefs.begin("netcfg", false);
  _prefs.putString("ssid", _cfg.ssid);
  _prefs.putString("pass", _cfg.pass);
  _prefs.putString("host", _cfg.host);
  _prefs.putUShort("port", _cfg.port);
  _prefs.putString("user", _cfg.user);
  _prefs.putString("mpass", _cfg.mqttPass);
  _prefs.putString("base", _cfg.base);
  _prefs.end();
}

bool wifiConnect(uint32_t timeoutMs) {
  if (!_cfg.hasWifi()) return false;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(_cfg.ssid.c_str(), _cfg.pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) delay(50);
  return WiFi.status() == WL_CONNECTED;
}

// ---------------- 配网门户 ----------------

static String esc(const String& s) {
  String o = s;
  o.replace("&", "&amp;");
  o.replace("<", "&lt;");
  o.replace(">", "&gt;");
  o.replace("\"", "&quot;");
  return o;
}

static const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="zh"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>NFC 读卡器配网</title>
<style>
:root{color-scheme:dark}
*{box-sizing:border-box}
body{margin:0;padding:24px 18px 40px;background:#0e1116;color:#e6edf3;
 font:15px/1.6 -apple-system,"PingFang SC","Microsoft YaHei",sans-serif}
h1{font-size:19px;margin:0 0 4px}
p.sub{color:#8b949e;font-size:13px;margin:0 0 20px}
.card{background:#161b22;border:1px solid #232b36;border-radius:14px;padding:16px;margin-bottom:14px}
label{display:block;font-size:13px;color:#8b949e;margin:12px 0 6px}
input{width:100%;padding:11px 12px;border-radius:9px;border:1px solid #2d3742;
 background:#0d1117;color:#e6edf3;font-size:15px;outline:none}
input:focus{border-color:#2f81f7}
button{width:100%;margin-top:18px;padding:13px;border:0;border-radius:10px;
 background:#2f81f7;color:#fff;font-size:16px;font-weight:600}
button:active{background:#1f6feb}
.tip{font-size:12px;color:#6e7681;margin-top:10px}
</style></head><body>
<h1>NFC 读卡器 · 配网</h1>
<p class="sub">设备 ID：__ID__　固件：__FW__</p>
<form method="POST" action="/save">
<div class="card">
  <label>WiFi 名称 (2.4G)</label><input name="ssid" value="__SSID__" required>
  <label>WiFi 密码</label><input name="pass" value="__PASS__" type="password">
</div>
<div class="card">
  <label>MQTT 服务器</label><input name="host" value="__HOST__" required>
  <label>端口</label><input name="port" value="__PORT__" type="number">
  <label>用户名（可空）</label><input name="user" value="__USER__">
  <label>密码（可空）</label><input name="mpass" value="__MPASS__" type="password">
  <label>主题前缀</label><input name="base" value="__BASE__">
  <p class="tip">手机 App 里填同样的服务器与主题前缀即可收到数据。默认公共服务器 broker.emqx.io。</p>
</div>
<button type="submit">保存并重启</button>
</form></body></html>)HTML";

static String render() {
  String p = FPSTR(PAGE);
  p.replace("__ID__", deviceId());
  p.replace("__FW__", FW_VERSION);
  p.replace("__SSID__", esc(_cfg.ssid));
  p.replace("__PASS__", esc(_cfg.pass));
  p.replace("__HOST__", esc(_cfg.host));
  p.replace("__PORT__", String(_cfg.port));
  p.replace("__USER__", esc(_cfg.user));
  p.replace("__MPASS__", esc(_cfg.mqttPass));
  p.replace("__BASE__", esc(_cfg.base));
  return p;
}

static void handleSave() {
  if (_server.hasArg("ssid"))     _cfg.ssid     = _server.arg("ssid");
  if (_server.hasArg("pass"))     _cfg.pass     = _server.arg("pass");
  if (_server.hasArg("host"))     _cfg.host     = _server.arg("host");
  if (_server.hasArg("port"))     _cfg.port     = _server.arg("port").toInt();
  if (_server.hasArg("user"))     _cfg.user     = _server.arg("user");
  if (_server.hasArg("mpass"))    _cfg.mqttPass = _server.arg("mpass");
  if (_server.hasArg("base"))     _cfg.base     = _server.arg("base");
  if (!_cfg.port) _cfg.port = DEFAULT_MQTT_PORT;
  cfgSave();
  _server.send(200, "text/html; charset=utf-8",
               "<meta charset='utf-8'><body style='background:#0e1116;color:#e6edf3;font:16px sans-serif;padding:40px'>"
               "已保存，设备正在重启…</body>");
  delay(800);
  ESP.restart();
}

bool portalStart() {
  if (_portalUp) return true;
  WiFi.mode(WIFI_AP);
  String ap = "NFC-" + deviceId();
  WiFi.softAP(ap.c_str(), AP_PASSWORD);
  delay(200);
  _dns.start(53, "*", WiFi.softAPIP());
  _server.on("/", [] { _server.send(200, "text/html; charset=utf-8", render()); });
  _server.on("/save", HTTP_POST, handleSave);
  _server.onNotFound([] { _server.send(200, "text/html; charset=utf-8", render()); });
  _server.begin();
  _portalUp = true;
  _portalAt = millis();
  Serial.printf("[portal] AP=%s  pass=%s  http://%s\n", ap.c_str(), AP_PASSWORD,
                WiFi.softAPIP().toString().c_str());
  return true;
}

void portalLoop() {
  if (!_portalUp) return;
  _dns.processNextRequest();
  _server.handleClient();
}

bool portalActive() { return _portalUp; }
