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

// MIFARE Classic：默认密钥 A 读前 1K，扫描其中可打印字符串找 URL
static bool readClassic(JsonDocument& doc) {
  MFRC522::MIFARE_Key keyA;
  memset(keyA.keyByte, 0xFF, sizeof(keyA.keyByte));   // 出厂默认密钥
  String ascii;
  ascii.reserve(1024);
  for (uint8_t s = 0; s < 16; s++) {
    if (rfid.PCD_Authenticate(MFRC522::PICC_CMD_MF_AUTH_KEY_A, s * 4, &keyA, &rfid.uid) !=
        MFRC522::STATUS_OK)
      return false;
    for (uint8_t b = 1; b < 3; b++) {           // 跳过厂商块与扇区尾块
      uint8_t data[18];
      uint8_t size = sizeof(data);
      if (rfid.MIFARE_Read(s * 4 + b, data, &size) != MFRC522::STATUS_OK) break;
      for (uint8_t k = 0; k < 16; k++)
        ascii += (data[k] >= 0x20 && data[k] < 0x7F) ? (char)data[k] : '\n';
    }
  }
  doc["formatted"] = ascii.length() > 0;
  int at = ascii.indexOf("http");
  if (at < 0) at = ascii.indexOf("HTTP");
  if (at >= 0) {
    String url;
    for (int i = at; i < (int)ascii.length() && url.length() < 200; i++) {
      char c = ascii[i];
      if (c == '\n' || c == ' ' || c == '\0') break;
      url += c;
    }
    if (url.length()) doc["url"] = url;
  }
  return true;
}

void nfcBegin() {
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_SS);
  rfid.PCD_Init();
  delay(50);
  rfid.PCD_AntennaOn();
}

bool nfcRead(String& json) {
  if (!rfid.PICC_IsNewCardPresent()) return false;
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

  serializeJson(doc, json);
  return true;
}

void nfcPowerDown() {
  rfid.PCD_AntennaOff();
  rfid.PCD_SoftPowerDown();
}
