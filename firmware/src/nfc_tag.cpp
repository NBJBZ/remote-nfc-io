#include "nfc_tag.h"
#include "config.h"

#include <SPI.h>
#include <MFRC522.h>
#include <ArduinoJson.h>

static MFRC522 rfid(PIN_SS, PIN_RST);

// NFC Forum URI 前缀码表（NDEF "U" 记录首字节）
static const char* kPrefix[] = {
    "", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:",
    "ftp://anonymous:anonymous@", "ftp://ftp.", "ftps://", "sftp://", "smb://",
    "nfs://", "ftp://", "dav://", "news:", "telnet://", "imap:", "rtsp://",
    "urn:", "pop:", "sip:", "sips:", "tftp:", "btspp://", "btl2cap://",
    "btgoep://", "tcpobex://", "irdaobex://", "file://", "urn:epc:id:",
    "urn:epc:tag:", "urn:epc:pat:", "urn:epc:raw:", "urn:epc:", "urn:nfc:"};

static String hexOf(const uint8_t* b, uint8_t n) {
  static const char* H = "0123456789ABCDEF";
  String s;
  s.reserve(n * 2);
  for (uint8_t i = 0; i < n; i++) {
    s += H[b[i] >> 4];
    s += H[b[i] & 0x0F];
  }
  return s;
}

static bool readPages(uint8_t start, uint8_t count, uint8_t* out) {
  for (uint8_t i = 0; i < count; i += 4) {
    uint8_t buf[18];
    uint8_t size = sizeof(buf);
    if (rfid.MIFARE_Read(start + i, buf, &size) != MFRC522::STATUS_OK) return false;
    uint8_t n = (count - i) > 4 ? 4 : (count - i);
    memcpy(out + i * 4, buf, n * 4);
  }
  return true;
}

// 解析 NDEF 消息，取出第一个 URI / 文本
static void parseNdef(const uint8_t* d, uint16_t len, String& url, String& text) {
  uint16_t i = 0;
  while (i < len) {
    uint8_t h = d[i++];
    if (h & 0x20) return;                       // 分块记录不支持
    bool me = h & 0x40, sr = h & 0x10, il = h & 0x08;
    uint8_t tnf = h & 0x07;
    if (i >= len) return;
    uint8_t tlen = d[i++];
    uint32_t plen;
    if (sr) {
      if (i >= len) return;
      plen = d[i++];
    } else {
      if (i + 4 > len) return;
      plen = ((uint32_t)d[i] << 24) | ((uint32_t)d[i + 1] << 16) |
             ((uint32_t)d[i + 2] << 8) | d[i + 3];
      i += 4;
    }
    uint8_t ilen = 0;
    if (il) {
      if (i >= len) return;
      ilen = d[i++];
    }
    if ((uint32_t)i + tlen + ilen > len) return;
    const uint8_t* type = d + i;
    i += tlen + ilen;
    if ((uint32_t)i + plen > len) plen = len - i;
    const uint8_t* pl = d + i;

    if (tnf == 0x01 && tlen == 1) {
      char t = (char)type[0];
      if (t == 'U' && plen >= 1) {
        uint8_t pfx = pl[0] & 0x3F;
        if (pfx >= sizeof(kPrefix) / sizeof(kPrefix[0])) pfx = 0;
        url = kPrefix[pfx];
        for (uint32_t k = 1; k < plen; k++) url += (char)pl[k];
        url.trim();
      } else if (t == 'T' && plen >= 1) {
        uint8_t lang = pl[0] & 0x3F;
        for (uint32_t k = 1 + lang; k < plen; k++) text += (char)pl[k];
        text.trim();
      }
    }
    i += plen;
    if (me) break;
  }
}

static const char* type2Name(uint8_t cc2) {
  switch (cc2) {
    case 0x12: return "NTAG213";
    case 0x3E: return "NTAG215";
    case 0x6D: return "NTAG216";
    default:   return "Type2";
  }
}

static bool readType2(JsonDocument& doc) {
  uint8_t cc[16];
  if (!readPages(3, 4, cc)) return false;

  doc["type"] = type2Name(cc[2]);
  uint16_t bytes  = cc[2] ? (uint16_t)cc[2] * 8 : 48;
  uint16_t pages  = bytes / 4;
  if (pages > 224) pages = 224;

  static uint8_t mem[224 * 4 + 4];
  memset(mem, 0, sizeof(mem));
  for (uint16_t p = 0; p < pages; p += 4) {
    uint8_t n = (pages - p) > 4 ? 4 : (pages - p);
    if (!readPages(p, n, mem + p * 4)) break;
  }

  if (cc[0] != 0xE1) {                          // 未格式化
    doc["formatted"] = false;
    return true;
  }
  doc["formatted"] = true;

  String url, text;
  uint16_t i = 16;                              // TLV 从第 4 页开始
  while (i + 1 < sizeof(mem)) {
    uint8_t t = mem[i++];
    if (t == 0x00) continue;
    if (t == 0xFE) break;
    uint32_t l = mem[i++];
    if (l == 0xFF) {
      if (i + 1 >= sizeof(mem)) break;
      l = ((uint32_t)mem[i] << 8) | mem[i + 1];
      i += 2;
    }
    if (t == 0x03) {
      uint32_t avail = sizeof(mem) - i;
      parseNdef(mem + i, (uint16_t)(l < avail ? l : avail), url, text);
      break;
    }
    i += l;
  }
  if (url.length())  doc["url"]  = url;
  if (text.length()) doc["text"] = text;
  if (!url.length() && !text.length()) doc["empty"] = true;
  return true;
}

// MIFARE Classic：多密钥轮试 + 逐扇区容错，按 TLV/NDEF 解析
static const uint8_t kClassicKeys[][6] = {
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},   // 出厂默认
    {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5},   // NDEF 规范默认密钥
    {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},   // 常见厂商密钥
};

// 失败后必须重新选卡：Crypto1 状态一旦被错误密钥污染，后续正确密钥也会认证失败
static bool reselect() {
  rfid.PICC_HaltA();
  delay(6);
  if (!rfid.PICC_IsNewCardPresent()) return false;
  return rfid.PICC_ReadCardSerial();
}

static bool authBlock(uint8_t block) {
  for (uint8_t k = 0; k < sizeof(kClassicKeys) / 6; k++) {
    for (uint8_t t = 0; t < 2; t++) {
      MFRC522::MIFARE_Key key;
      memcpy(key.keyByte, kClassicKeys[k], 6);
      uint8_t cmd = t ? MFRC522::PICC_CMD_MF_AUTH_KEY_B : MFRC522::PICC_CMD_MF_AUTH_KEY_A;
      if (rfid.PCD_Authenticate(cmd, block, &key, &rfid.uid) == MFRC522::STATUS_OK) return true;
      if (!reselect()) return false;   // 卡被拿走就停
    }
  }
  return false;
}

static bool readClassic(JsonDocument& doc) {
  static uint8_t raw[15 * 48];               // 扇区 1~15，每扇区 3 个数据块
  uint16_t n = 0;
  uint8_t okSectors = 0;

  for (uint8_t s = 1; s < 16; s++) {
    if (!authBlock(s * 4)) continue;         // 单扇区认证失败不影响其他扇区
    okSectors++;
    for (uint8_t b = 0; b < 3; b++) {        // 块 3 是扇区尾，不读
      uint8_t data[18];
      uint8_t size = sizeof(data);
      if (rfid.MIFARE_Read(s * 4 + b, data, &size) == MFRC522::STATUS_OK)
        memcpy(raw + n, data, 16);
      else
        memset(raw + n, 0, 16);
      n += 16;
    }
  }
  if (!okSectors) {
    doc["locked"] = true;                    // 密钥不在内置表里
    return false;
  }
  Serial.printf("[nfc] %u 个扇区认证成功\n", okSectors);

  // 按 TLV 解析 NDEF（Classic 的 NDEF 从 block 4 字节 0 开始）
  String url, text;
  uint16_t i = 0;
  while (i + 1 < n) {
    uint8_t t = raw[i++];
    if (t == 0x00) continue;
    if (t == 0xFE) break;
    uint32_t l = raw[i++];
    if (l == 0xFF) {
      if (i + 1 >= n) break;
      l = ((uint32_t)raw[i] << 8) | raw[i + 1];
      i += 2;
    }
    if (t == 0x03) {
      uint32_t avail = n - i;
      parseNdef(raw + i, (uint16_t)(l < avail ? l : avail), url, text);
      break;
    }
    i += l;
  }

  if (!url.length() && !text.length()) {     // 兜底：扫描可打印字符串找 URL
    String ascii;
    ascii.reserve(768);
    for (uint16_t k = 0; k < n; k++)
      ascii += (raw[k] >= 0x20 && raw[k] < 0x7F) ? (char)raw[k] : '\n';
    int at = ascii.indexOf("http");
    if (at < 0) at = ascii.indexOf("HTTP");
    if (at >= 0) {
      for (int j = at; j < (int)ascii.length() && url.length() < 200; j++) {
        char c = ascii[j];
        if (c == '\n' || c == ' ' || c == '\0') break;
        url += c;
      }
    }
  }

  if (url.length()) doc["url"] = url;
  if (text.length()) doc["text"] = text;
  doc["formatted"] = url.length() || text.length();
  if (!url.length() && !text.length()) doc["empty"] = true;
  return true;
}

void nfcBegin() {
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  rfid.PCD_Init();
  delay(50);
  rfid.PCD_AntennaOn();
}

// 卡贴在场上时可能处于 HALT 状态：先 WUPA 唤醒，再退回 REQA
static bool cardPresent() {
  uint8_t atqa[2];
  uint8_t size = sizeof(atqa);
  if (rfid.PICC_WakeupA(atqa, &size) == MFRC522::STATUS_OK) return true;
  size = sizeof(atqa);
  return rfid.PICC_RequestA(atqa, &size) == MFRC522::STATUS_OK;
}

// 读完关断片刻射频，让还贴着的卡回到 IDLE，下次立刻可再读
static void resetField() {
  rfid.PCD_AntennaOff();
  delay(6);
  rfid.PCD_AntennaOn();
}

bool nfcRead(String& json) {
  if (!cardPresent()) return false;
  if (!rfid.PICC_ReadCardSerial()) return false;

  DynamicJsonDocument doc(2048);
  doc["uid"] = hexOf(rfid.uid.uidByte, rfid.uid.size);

  uint8_t sak = rfid.uid.sak;
  MFRC522::PICC_Type t = rfid.PICC_GetType(sak);
  bool ok = false;
  switch (t) {
    case MFRC522::PICC_TYPE_MIFARE_UL:
      ok = readType2(doc);
      break;
    case MFRC522::PICC_TYPE_MIFARE_1K:
      doc["type"] = "MIFARE 1K";
      ok = readClassic(doc);
      break;
    case MFRC522::PICC_TYPE_MIFARE_4K:
      doc["type"] = "MIFARE 4K";
      ok = readClassic(doc);
      break;
    default:
      doc["type"] = "UNKNOWN";
      doc["sak"]  = hexOf(&sak, 1);
      ok = false;
      break;
  }
  if (!ok && !doc.containsKey("type")) doc["type"] = "UNKNOWN";

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  resetField();

  serializeJson(doc, json);
  return true;
}

// ---------- 硬件自检 ----------

static bool validVer(uint8_t v) {
  return v == 0x91 || v == 0x92 || v == 0x88 || v == 0x12 || v == 0x13;
}

// 强制打开天线：写 0x83 并回读校验，最多试 3 次
static bool antennaOn() {
  for (uint8_t i = 0; i < 3; i++) {
    rfid.PCD_WriteRegister(MFRC522::TxControlReg, 0x83);
    delay(5);
    if ((rfid.PCD_ReadRegister(MFRC522::TxControlReg) & 0x03) == 0x03) return true;
  }
  return false;
}

// 硬复位：拉 RST 低再拉高，再重新初始化
static bool hardInit() {
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  delay(50);
  digitalWrite(PIN_RST, HIGH);
  delay(50);
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  rfid.PCD_Init();
  delay(30);
  if (!antennaOn()) return false;
  return validVer(rfid.PCD_ReadRegister(MFRC522::VersionReg));
}

String nfcSelfTest() {
  String r;
  uint8_t v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  if (!validVer(v)) {
    r += "[test] 初始读取 0x" + hexOf(&v, 1) + " 无效，执行硬复位…\n";
    hardInit();
    v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  }
  r += "[test] VersionReg=0x" + hexOf(&v, 1) + " ";
  if (v == 0x00 || v == 0xFF) {
    r += "SPI 未通信：查 MISO(5)/SCK(4)/MOSI(6)/NSS(7)/3.3V/GND 是否虚焊或错位";
  } else if (v == 0x91 || v == 0x92) {
    r += "MFRC522 正常";
  } else {
    r += "兼容芯片（能用，属正常 clone）";
  }

  uint8_t tx = rfid.PCD_ReadRegister(MFRC522::TxControlReg);
  r += "\n[test] TxControl=0x" + hexOf(&tx, 1) + ((tx & 0x03) ? " 天线已开" : " 天线已关");
  if ((tx & 0x03) != 0x03) {
    r += antennaOn() ? " → 已强制打开" : " → 打不开：查 3.3V 供电";
    tx = rfid.PCD_ReadRegister(MFRC522::TxControlReg);
    r += "（现 0x" + hexOf(&tx, 1) + "）";
  }

  bool st = rfid.PCD_PerformSelfTest();
  r += "\n[test] 芯片自检: ";
  r += st ? "通过" : "失败（多为供电不足或模块损坏）";
  if (st) {
    // 自检结尾芯片被软复位，必须重新初始化，否则后续寄存器全读 0
    rfid.PCD_Init();
    delay(30);
    antennaOn();
    uint8_t v2 = nfcVersionReg();
    uint8_t t2 = rfid.PCD_ReadRegister(MFRC522::TxControlReg);
    r += "\n[test] 复位后 VersionReg=0x" + hexOf(&v2, 1) + " TxControl=0x" +
         hexOf(&t2, 1) + "，可以贴卡试 r";
  }
  return r;
}

uint8_t nfcVersionReg() { return rfid.PCD_ReadRegister(MFRC522::VersionReg); }

uint8_t nfcTxControl() { return rfid.PCD_ReadRegister(MFRC522::TxControlReg); }

// 轻量健康检查：只读状态，天线被关掉才补写；版本连续失败很久才硬复位，避免复位风暴
bool nfcCheckAndRecover() {
  static uint8_t badVer = 0;
  static uint8_t badTx = 0;
  static bool reported = false;

  uint8_t v = nfcVersionReg();
  if (!validVer(v)) {
    if (++badVer >= 20) {                 // 约 40 秒持续异常才硬复位一次
      badVer = 0;
      Serial.printf("[nfc] 长时间无响应(0x%02X)，硬复位一次\n", v);
      hardInit();
    }
    return false;
  }
  badVer = 0;

  uint8_t tx = rfid.PCD_ReadRegister(MFRC522::TxControlReg);
  if ((tx & 0x03) != 0x03) {
    if (++badTx >= 2) {
      badTx = 0;
      if (!antennaOn() && !reported) {
        reported = true;
        Serial.println("[nfc] 天线补开失败，检查 3.3V 供电");
      } else if ((tx & 0x03) != 0x03) {
        reported = false;
      }
    }
  } else {
    badTx = 0;
    reported = false;
  }
  return true;
}

void nfcPowerDown() {
  rfid.PCD_AntennaOff();
  rfid.PCD_SoftPowerDown();
}

// ---------- 写卡（仅 NTAG / Type 2） ----------

static bool writePage(uint8_t page, const uint8_t* d) {
  uint8_t buf[4] = {d[0], d[1], d[2], d[3]};
  return rfid.MIFARE_Ultralight_Write(page, buf, 4) == MFRC522::STATUS_OK;
}

bool nfcWriteUrl(const String& urlIn, String& err) {
  String url = urlIn;
  url.trim();
  if (!url.length()) { err = "网址为空"; return false; }
  if (!cardPresent()) { err = "未检测到卡片"; return false; }
  if (!rfid.PICC_ReadCardSerial()) { err = "选卡失败"; return false; }

  bool ok = false;
  do {
    if (rfid.PICC_GetType(rfid.uid.sak) != MFRC522::PICC_TYPE_MIFARE_UL) {
      err = "只支持 NTAG213/215/216";
      break;
    }
    uint8_t cc[16];
    if (!readPages(3, 4, cc)) { err = "读 CC 页失败"; break; }
    if (cc[0] != 0xE1) { err = "卡片未格式化（不是 NDEF）"; break; }
    uint16_t cap = cc[2] ? (uint16_t)cc[2] * 8 : 48;
    if (url.length() > 200) { err = "网址过长"; break; }

    // NDEF：短记录 + well-known "U"
    uint8_t out[260];
    uint16_t m = 0;
    out[m++] = 0x03;                                   // NDEF TLV
    out[m++] = (uint8_t)(3 + 1 + 1 + url.length());     // 记录长度
    out[m++] = 0xD1;                                    // MB/ME/SR + TNF=1
    out[m++] = 0x01;                                    // type 长度
    out[m++] = 'U';                                     // type
    out[m++] = (uint8_t)(1 + url.length());             // payload 长度
    out[m++] = 0x00;                                    // URI 前缀码：无压缩
    for (uint16_t i = 0; i < url.length(); i++) out[m++] = (uint8_t)url[i];
    out[m++] = 0xFE;                                    // 终止符

    uint16_t pages = (m + 3) / 4;
    if ((uint32_t)pages * 4 > cap) {
      err = "超出卡片容量 " + String(cap) + " 字节";
      break;
    }

    uint8_t zero[4] = {0x03, 0x00, 0x00, 0x00};         // 先把长度清零，防读到半截
    writePage(4, zero);

    bool bad = false;
    for (uint16_t p = 1; p < pages; p++) {
      uint8_t buf[4] = {0, 0, 0, 0};
      for (uint8_t k = 0; k < 4; k++) {
        uint16_t idx = p * 4 + k;
        if (idx < m) buf[k] = out[idx];
      }
      if (!writePage(4 + p, buf)) {
        err = "写页 " + String(4 + p) + " 失败";
        bad = true;
        break;
      }
    }
    if (bad) break;

    uint8_t head[4] = {out[0], out[1], out[2], out[3]};
    if (!writePage(4, head)) { err = "写首页失败"; break; }
    ok = true;
  } while (0);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  resetField();
  return ok;
}
