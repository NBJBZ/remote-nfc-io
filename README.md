# remote-nfc-io · ESP32-WROOM-32 蓝牙 NFC 读卡器

**ESP32-WROOM-32 + RC522** 做的 NFC 读卡器：手机通过蓝牙连接，设备把卡片 UID 推给手机，手机再把内容写进空白标签。

没有服务器、没有配网，数据只在手机与设备之间走 BLE。

```
┌──────────────┐   SPI    ┌──────────────────┐   BLE(FFE0)   ┌─────────────┐
│ RC522 13.56M │◄────────►│ ESP32-WROOM-32   │◄─────────────►│ 手机 App    │
│ MIFARE/NTAG  │          │ VSPI 18/19/23/5  │  写入/通知     │ (uni-app)   │
└──────────────┘          └──────────────────┘               └──────┬──────┘
                                                                    │ 手机 NFC
                                                            空白标签 ◄┘
```

## 目录

```
firmware/            PlatformIO 工程（主固件：BLE 读卡器）
  include/config.h   引脚（WROOM-32 VSPI）、轮询参数
  src/ble_link.*     BLE 服务 FFE0：命令接收、分片 notify
  src/nfc_tag.*      RC522 读卡：NTAG NDEF 解析 / MIFARE Classic 多密钥读取
  src/main.cpp       主流程 + 串口自测命令

hardware-test/       RC522 纯验证固件（同一块 WROOM-32，只打印状态/寻卡）

app/                 uni-app 项目（HBuilderX 直接打开 app 目录）
  utils/ble.js       扫描 / 连接 / 分帧收发
  utils/nfc.js       Android NFC 读写（Native.js）
  pages/index        扫描连接 + 读卡
  pages/write        手机写卡 / 手机读卡 / 历史
  pages/setup        使用说明 + 协议
```

## 接线（WROOM-32 VSPI，GPIO6~11 是 Flash 专用，严禁占用）

| RC522 | ESP32-WROOM-32 |
| --- | --- |
| 3.3V | 3V3 |
| GND | GND |
| SCK | GPIO18 |
| MISO | GPIO19 |
| MOSI | GPIO23 |
| SDA（NSS/CS） | GPIO5（strapping 脚，只作输出片选没问题） |
| RST | GPIO22 |
| IRQ | 不接 |

RC522 只能 3.3V 供电，接 5V 直接烧模块。SPI 四根线建议 ≤10cm，模块天线区下方不要放金属。

## 固件

```bash
cd firmware
pio run                   # 编译
pio run -t upload         # 烧录
pio device monitor -b 115200
```

板载蓝灯（GPIO2）：BLE 已连接时常亮，否则 400ms 慢闪。

开机日志：

```
[sys] remote-nfc-io fw=1.2.0 name=NFC-F87352
[nfc] VersionReg=0x92 TxControl=0x83
```

`VersionReg` 期望 `0x91/0x92`（原厂）、`0x88/0x12`（兼容片）；`0x00/0xFF` 表示 SPI 不通，查线。

### 串口自测命令（不需要手机）

| 命令 | 作用 |
| --- | --- |
| `t` | 硬件自检（会软复位芯片，仅供排查） |
| `d` | 连读 30 次版本寄存器，判断是否虚焊 |
| `c` | 连续寻卡，读到即停 |
| `r` | 读一次卡（10 秒窗口） |
| `w` / `w https://x` | 往 NTAG 写网址 |
| `s` | 立即休眠（默认常驻不休眠） |

## BLE 协议

| 项 | 值 |
| --- | --- |
| 设备名 | `NFC-<MAC后3字节>`，如 `NFC-F87352` |
| 服务 / 写入 / 通知 | `FFE0` / `FFE1` / `FFE2` |
| 编码 | UTF-8 文本，`\n` 分帧，单包 ≤18 字节 |

| 手机发送 | 设备回包 |
| --- | --- |
| `READ` | `OK READ`，读到卡后 `CARD {...}` |
| `INFO` | `INFO {"id":"NFC-F87352","fw":"1.2.0"}` |
| `PING` | `PONG` |
| `SLEEP` | `BYE` 后休眠 |

`CARD` 负载：`{"uid":"7BB92F6F","type":"MIFARE 1K","url":"https://...","text":"..."}`
加密卡读不到内容时会带 `"locked":true`。

## App

HBuilderX 打开 `app` → `manifest.json` 的 App模块配置勾选 **Bluetooth** → 制作自定义调试基座或云打包。

流程：扫描 → 点 `NFC-xxxxxx` 连接 → 贴卡（自动推送）或点「读卡」→ 结果为 UID/类型/网址。

Android 12+ 首次扫描需允许「附近的设备」；Android 11 及以下需允许定位并打开系统定位。

## 说明

- WROOM-32 没有唤醒按键，固件默认 `NFC_NO_SLEEP=1`，插着 USB 一直在线，App 随时可连。
- 加密的 MIFARE Classic（如支付宝/门禁卡）只能读到 UID：扇区密钥不在内置表（`FF..FF`、`A0A1..`、`D3F7..`）时读不出块内容，这是密钥问题，不是硬件问题。
- 想实现完整读写闭环，用 NTAG213/215 贴纸或出厂密钥为 `FF..FF` 的国产 M1 白卡。

## License

MIT
