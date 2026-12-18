# remote-nfc-io · ESP32-C3 远程 NFC 读卡器

用一块 **ESP32-C3 Super Mini + RC522** 做的「按一下唤醒 → 远程读卡 → 自动休眠」小硬件，配一个 **uni-app（Android）** 手机端：
手机通过 MQTT 让设备读卡，读到内容（通常是网址）后再用手机 NFC 把网址写进空白标签。

```
┌─────────────┐   SPI    ┌──────────────┐        ┌────────────┐   WebSocket   ┌──────────┐
│  RC522 13.56M│◄────────►│ ESP32-C3     │  WiFi  │  MQTT      │◄─────────────►│ 手机 App │
│  MIFARE/NTAG │  SPI     │ Super Mini   │◄──────►│  Broker    │   MQTT/WS     │ (uni-app)│
└─────────────┘          │ 深睡 43µA    │        └────────────┘               └────┬─────┘
                         └──────┬───────┘                                          │ NFC
                                │ 按键唤醒(GPIO0)                    空白标签 ◄──────┘
```

## 目录

```
firmware/            PlatformIO 工程（ESP32-C3 / Arduino 框架）
  include/config.h   引脚、超时、默认 broker
  src/netcfg.*       NVS 配置 + WiFi 连接 + 配网热点(AP+网页)
  src/nfc_tag.*      RC522 读卡：NTAG NDEF 解析 / MIFARE Classic 读块
  src/mqtt_bridge.*  MQTT 连接、遗嘱、状态与卡片上报
  src/main.cpp       状态机：唤醒 → 联网 → 读卡 → 休眠
app/                 uni-app 项目（HBuilderX 直接打开 app 目录）
  utils/mqtt.js      极简 MQTT 3.1.1 over WebSocket（零依赖）
  utils/link.js      连接管理 / 设备自动发现 / 指令下发
  utils/nfc.js       Android NFC 读写（Native.js）
  pages/index        设备状态 + 一键读卡
  pages/write        手机写卡 / 手机读卡 / 历史记录
  pages/setup        设备配网引导 + MQTT 设置 + 设备控制
```

## 硬件

| 物料 | 型号 |
| --- | --- |
| 主控 | ESP32-C3 Super Mini（4MB Flash / BLE5 / WiFi） |
| 读卡 | RC522 Mini 黑板（SPI，**只能 3.3V**） |
| 标签 | NTAG213/215/216 贴纸、MIFARE Classic 1K 卡 |
| 其他 | 轻触按键 ×1、10kΩ 电阻 ×1（唤醒按键上拉） |

接线（模块丝印 → ESP32-C3）：

| RC522 | ESP32-C3 | 说明 |
| --- | --- | --- |
| 3.3V | 3.3V | 严禁接 5V，会烧模块 |
| GND | G | |
| SCK | GPIO4 | SPI SCK |
| MISO | GPIO5 | SPI MISO |
| MOSI | GPIO6 | SPI MOSI |
| NSS | GPIO7 | SPI CS |
| RST | GPIO10 | 复位 |

唤醒按键：一端接 **GPIO0**，另一端接 GND，同时 GPIO0 用 **10kΩ 上拉到 3.3V**。

> 为什么不用板载 BOOT 键（GPIO9）：它会在启动时被采样为下载模式，按住唤醒会进不了固件。
> ESP32-C3 深度睡眠只支持 GPIO0~GPIO5 唤醒，所以选 GPIO0。

## 固件

```bash
cd firmware
pio run                 # 编译
pio run -t upload       # 烧录（USB-C 直连）
pio device monitor      # 115200 看日志
```

关键参数在 [config.h](firmware/include/config.h)：引脚、`AWAKE_IDLE`（默认 60s 无操作休眠）、默认 MQTT 服务器。

运行流程：

1. 按键唤醒（或上电）→ 等手指松开 → 初始化 RC522
2. 用 NVS 里的 WiFi 连接（20s 超时），成功则连 MQTT
3. 每 150ms 寻卡，读到卡片立即上报 `card` 主题；同一张卡 3s 内不重复上报
4. `AWAKE_IDLE` 内无任何交互 → 上报 `online:0` → RC522 软断电 → 深睡（GPIO0 低电平唤醒）
5. 若 WiFi 未配置/连不上 → 开热点 `NFC-<mac>`（密码 `nfcsetup`）+ 配置网页，3 分钟后自动休眠

## 配网

1. 设备首次上电进配网模式（蓝灯 200ms 闪烁）
2. 手机 Wi-Fi 连 `NFC-xxxxxx`，密码 `nfcsetup`
3. 浏览器打开 `http://192.168.4.1`，填 WiFi（2.4G）+ MQTT 服务器/端口/账号/主题前缀
4. 保存 → 设备重启并联网

也可以直接用公共服务器 `broker.emqx.io:1883` 试跑（注意：公开 broker 任何人都能订阅，仅用于验证）。

## MQTT 协议

主题前缀 `base`（默认 `nfc`），设备 ID 为 MAC 后 3 字节，例如 `c3a1b2`。

| 主题 | 方向 | 说明 |
| --- | --- | --- |
| `nfc/<id>/state` | 设备 → 手机 | retained，`{"online":1,"ip":"..","rssi":-58,"fw":"1.0.0","sleep_in":60}`，遗嘱为 `{"online":0}` |
| `nfc/<id>/card` | 设备 → 手机 | `{"uid":"04A1B2C3","type":"NTAG213","url":"https://..","text":".."}` |
| `nfc/<id>/cmd` | 手机 → 设备 | `{"cmd":"read"}` / `{"cmd":"awake","sec":600}` / `{"cmd":"sleep"}` |

读卡数据字段：`uid`、`type`（NTAG213/215/216、MIFARE 1K/4K、UNKNOWN）、`url`、`text`、`formatted`（是否已格式化 NDEF）。

## App

HBuilderX → 打开目录 → 选择 `app`，运行到 Android 手机或云打包。

首次运行会连默认 `wss://broker.emqx.io:8084/mqtt`；在「配网 / 设置」里改成你自己 broker 的 **WebSocket 端口**（EMQX 默认 `8084/mqtt`（wss）/ `8083/mqtt`（ws））。

流程：

1. 首页 → 按一下设备按键唤醒 → 状态变「在线」
2. 点「读取 NFC 卡片」，把卡贴到 RC522
3. 卡片出现后点「写入新卡」跳到写卡页，把空白标签贴到**手机** NFC 感应区写入

要求：

- Android 手机，**必须有 NFC**；`manifest.json` 已加 `NFC` 权限与 `uses-feature`
- iOS 不支持本项目写卡（CoreNFC 需要原生插件与付费账号），仅可做 MQTT 查看

## 省电

| 状态 | 电流 |
| --- | --- |
| 唤醒 + WiFi 收卡 | ~80–100 mA |
| 深睡（RC522 软断电） | ~50 µA |

所以正确用法是：**要用的时候按一下按键，用完自动睡**。想长时间在线，可以在 App 里点「保持唤醒 10 分钟」，或改成 USB 常供电。

## 常见问题

- **读不到卡**：先用 MIFARE Classic 空白卡验证 SPI 接线；NTAG 贴纸要贴天线中心；确认 3.3V 供电，天线周围不要放金属。
- **卡片能读到 UID 但没有 URL**：卡未格式化或不是 NDEF；MIFARE Classic 只读前 1K 且需要默认密钥 A（`FF..FF`）。
- **App 连不上 broker**：设备端是 TCP `1883`，App 端是 WebSocket `8084/mqtt`，两者要指向同一个 broker 实例。
- **改了主题前缀后收不到**：设备端在配网页、App 端在设置页，两边必须一致。
- **设备一直不睡**：点 App 里的「立即休眠」，或检查是否有人按住按键（GPIO0 被拉低会持续保活）。

## License

MIT
