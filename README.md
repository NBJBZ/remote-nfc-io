# remote-nfc-io · ESP32-C3 蓝牙 NFC 读卡器

一块 **ESP32-C3 Super Mini + RC522** 做的小硬件：按下按键 → 手机蓝牙连接 → 读卡 → 自动休眠。
手机读到内容（通常是网址）后，再用手机自带 NFC 把网址写进空白标签。

**没有服务器、没有配网、没有账号**：手机与设备之间直接走 BLE，数据不出本地链路。

```
┌──────────────┐   SPI    ┌──────────────────┐   BLE(FFE0)   ┌─────────────┐
│ RC522 13.56M │◄────────►│ ESP32-C3         │◄─────────────►│ 手机 App    │
│ MIFARE/NTAG  │          │ Super Mini       │  写入/通知     │ (uni-app)   │
└──────────────┘          │ 深睡 ~50µA       │               └──────┬──────┘
                          └────────▲─────────┘                      │ 手机 NFC
                                   │ 按键唤醒(GPIO0)         空白标签 ◄┘
```

## 目录

```
firmware/            PlatformIO 工程（Arduino 框架 / NimBLE）
  include/config.h   引脚、寻卡与休眠超时
  src/ble_link.*     BLE 服务 FFE0：命令接收、分片 notify
  src/nfc_tag.*      RC522 读卡：NTAG NDEF 解析 / MIFARE Classic 读块
  src/main.cpp       主流程：广播 → 读卡 → 上报 → 休眠

app/                 uni-app 项目（HBuilderX 直接打开 app 目录）
  utils/ble.js       扫描 / 连接 / 收发行（分帧、拼包）
  utils/nfc.js       Android NFC 读写（Native.js）
  utils/config.js    本地历史与草稿
  pages/index        扫描连接 + 读卡
  pages/write        手机写卡 / 手机读卡 / 历史
  pages/setup        使用说明 + 协议
```

## 硬件

| 物料 | 型号 |
| --- | --- |
| 主控 | ESP32-C3 Super Mini（4MB Flash / BLE5 / WiFi） |
| 读卡 | RC522 Mini 黑板（SPI，**只能 3.3V**） |
| 标签 | NTAG213/215/216 贴纸、MIFARE Classic 1K 卡 |
| 其他 | 轻触按键 ×1、10kΩ 电阻 ×1（唤醒键上拉） |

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

唤醒按键：一端接 **GPIO0**，另一端接 GND，GPIO0 用 **10kΩ 上拉到 3.3V**。

> 不用板载 BOOT 键（GPIO9）：它启动时被采样为下载模式，按住唤醒会进不了固件。
> ESP32-C3 深度睡眠只支持 GPIO0~GPIO5 唤醒，所以选 GPIO0。

## 固件

```bash
cd firmware
pio run                 # 编译
pio run -t upload       # 烧录（USB-C 直连）
pio device monitor      # 115200 看日志
```

运行流程：

1. 按键唤醒（或上电）→ 等手指松开 → 初始化 RC522 + BLE
2. 以 `NFC-<MAC后3字节>` 名字广播，等待手机连接
3. 连接期间每 150ms 寻卡；读到卡片立刻 notify `CARD {...}`，同一张卡 3s 内不重复
4. 断开连接 20 秒无重连 → 深度休眠；上电 2 分钟没人连接 → 深度休眠
5. 收到 `SLEEP` 命令立即休眠

## BLE 协议

| 项 | 值 |
| --- | --- |
| 设备名 | `NFC-xxxxxx` |
| 服务 | `FFE0` |
| 写入（手机→设备） | `FFE1` |
| 通知（设备→手机） | `FFE2` |
| 编码 | UTF-8 文本，`\n` 结尾分帧，单包 ≤18 字节 |

命令与回包：

| 手机发送 | 设备回包 | 说明 |
| --- | --- | --- |
| `READ` | `OK READ` 然后 `CARD {...}` | 进入读卡等待 |
| `INFO` | `INFO {"id":"NFC-C3A1B2","fw":"1.1.0"}` | 设备信息 |
| `PING` | `PONG` | 心跳 |
| `SLEEP` | `BYE` | 立即深度休眠 |

`CARD` 负载：`{"uid":"04A1B2C3","type":"NTAG213","url":"https://...","text":"..."}`
`type` 可能为 `NTAG213/215/216`、`MIFARE 1K/4K`、`UNKNOWN`；无 NDEF 时只有 `uid`。

## App

HBuilderX → 打开目录 → 选 `app`，运行到 Android 手机或云打包。

- Android 手机需支持 BLE 与 NFC；`manifest.json` 已声明 `NFC` 权限与 `uses-feature`
- 首页扫描到 `NFC-` 前缀设备后点击连接（无配对码）
- 「写卡 / 记录」页用手机 NFC 写空白标签；写卡用的是 Android `enableReaderMode` + `NdefRecord.createUri`
- iOS 不支持写卡（CoreNFC 需原生插件与付费账号），本项目仅支持 Android

## 省电

| 状态 | 电流 |
| --- | --- |
| 连接读卡 | ~85 mA |
| BLE 广播等待 | ~25 mA |
| 深度休眠（RC522 软断电） | ~50 µA |

正确用法：要用时按一下按键，用完点「休眠」或直接放手（20s 自动睡）。

## 常见问题

- **扫描不到设备**：确认设备蓝灯在慢闪（在广播）；Android 需要定位权限才能扫 BLE。
- **连上但读不到卡**：先用 MIFARE Classic 空白卡验证 SPI 接线；NTAG 贴纸要贴天线中心。
- **只看到 UID 没有 URL**：卡未格式化或不是 NDEF；MIFARE Classic 只读前 1K，且需默认密钥 A（`FF..FF`）。
- **App 报「没有找到 NFC 服务」**：固件是旧版（MQTT 版）或 UUID 被改，重烧 `firmware/` 最新代码。
- **设备一直不休眠**：点 App 里「休眠」，或检查按键是否被卡住（GPIO0 被拉低会一直保持唤醒）。

## License

MIT
