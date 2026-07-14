# ESP32 OLED Hub

把 ESP32-S3 N16R8 和 0.96 英寸 SSD1306 OLED 变成一个可由手机配置的多应用桌面终端。

当前版本：`v0.5.0`

## 功能

固件内置 15 个 App：

- Dino Run、Codex Monitor、Focus Timer、Wi-Fi Radar、Clock、Pixel Pet、Reaction、System。
- Home：显示家庭 Wi-Fi、MQTT 和 Home Assistant 连接状态。
- Notify：接收 BLE Nordic UART 或 MQTT 通知。
- Shortcut：Copy、Paste、Save、Undo 快捷键。
- QR Code：显示手机后台配置的二维码。
- Calendar：月历与下一事件倒计时。
- Weather：通过 Open-Meteo 获取当前天气。
- Server：定时检查一个 HTTP/HTTPS 服务的状态码和延迟。

Focus Timer 会持久化今日完成次数、累计次数和累计分钟数。手机后台支持 App 排序、名称、开关、菜单主题、家庭 Wi-Fi、MQTT、天气坐标、二维码、日历事件和服务器地址配置。

## 接线

| OLED | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL | GPIO 9 |
| SDA | GPIO 8 |

板载 BOOT 键使用 GPIO 0。

## 启动与手机管理

1. 给开发板供电，OLED 会显示 `OLED-Hub-XXXX`、热点密码和 `192.168.4.1`。
2. 手机连接这个热点；系统提示“无互联网”时选择继续连接。
3. 用 Edge 或其他浏览器访问 `http://192.168.4.1/`。
4. 填写配置并点击 `SAVE & APPLY TO OLED`。

管理热点一直保留。配置家庭 Wi-Fi 后，ESP32 会同时作为 STA 联网，让天气、MQTT 和服务器监控脱离手机独立运行。管理 API 只接受从热点 `192.168.4.1` 进入的请求，不在家庭 Wi-Fi 地址上开放。

Wi-Fi 和 MQTT 密码采用“只写”方式：后台可以设置或清除，但设备 API 永不返回密码。密码存放在 ESP32 NVS；未启用 Flash Encryption 的普通开发板不能抵御拿到实物后的闪存提取。

## 操作

| 位置 | 短按 BOOT | 长按 BOOT |
|---|---|---|
| Hub 菜单 | 下一个 App | 打开 App |
| 一般 App | App 内操作或翻页 | 返回 Hub |
| Shortcut | 选择下一个快捷键 | 发送快捷键并返回 Hub |

二维码限制为 32 个 ASCII 字符，以便在 128×64 OLED 上使用 QR version 2 和 2× 像素，提高扫码成功率。

## MQTT 与 Home Assistant

手机后台配置 broker 主机、端口、用户名、密码和 base topic。v0.5.0 使用普通 MQTT，适合可信家庭局域网，不应把 broker 端口直接暴露到互联网。

设备连接后会发布 Home Assistant MQTT Discovery，并提供以下 retained 状态：

```text
<base>/availability
<base>/uptime
<base>/rssi
<base>/focus_sessions
<base>/focus_minutes
```

向下面的主题发送 ASCII 文本即可推送到 Notify App：

```text
<base>/notification/set
```

载荷格式为 `TITLE|message body`；没有 `|` 时标题显示为 `HOME ASSIST`。

## BLE 通知

设备广播名与热点名一致，并提供 Nordic UART Service：

```text
Service  6E400001-B5A3-F393-E0A9-E50E24DCCA9E
RX Write 6E400002-B5A3-F393-E0A9-E50E24DCCA9E
TX Notify 6E400003-B5A3-F393-E0A9-E50E24DCCA9E
```

用 nRF Connect、Tasker BLE 插件或自己的手机自动化向 RX 写入 `TITLE|message` 即可。该版本提供 BLE 收件箱协议，不会在没有手机通知权限的情况下自动读取 Android/iOS 的所有系统通知。

## 快捷键与当前 CH340 Type-C

当前连接枚举为 `USB-SERIAL CH340 (COM9)`，这个 Type-C 口不是 ESP32-S3 原生 USB HID。现有硬件通过串口桥使用快捷键：

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\shortcut_bridge.ps1 -Port COM9
```

脚本只识别 `COPY`、`PASTE`、`SAVE`、`UNDO` 四个固定帧，不执行设备传来的命令或脚本。串口一次只能由一个程序占用，因此该桥不能与另一个正在占用 COM9 的 Codex Monitor 同时运行。

固件也包含原生 TinyUSB HID 支持。如果以后把 ESP32-S3 GPIO19/20 接到 USB-OTG 接口，快捷键可以不经过 Windows 桥直接作为 USB 键盘发送；不要把 GPIO19/20 直接接到不明 Type-C 线，建议使用带正确 D+/D-/GND 引脚的 USB 转接板。

## 天气、日历和服务器监控

- Weather 使用 Open-Meteo 免密钥接口，每 10 分钟自动刷新，BOOT 短按可立即刷新。
- Calendar 的时间由手机打开后台时校准，联网后也会通过 NTP 校准；后台可设置一个下一事件。
- Server 每 60 秒对一个 `http://` 或 `https://` 地址执行一次 GET，只记录状态码和延迟，不发送 Cookie、Authorization 或自定义凭据。
- HTTPS 探活为了兼容局域网自签名证书不校验证书身份，因此它只能证明服务有响应，不能证明响应来自未被中间人替换的服务器。

## 脱离电脑运行

连接充电宝后，除 Codex Monitor 和 CH340 快捷键桥以外的功能都可脱离电脑运行。在线功能需要设备能连接到已配置的家庭 Wi-Fi；管理热点本身不提供 NAT 上网。

部分充电宝会在低电流时自动断电。如果发生这种情况，请启用充电宝的小电流模式或使用不会自动休眠的 USB 电源。

## 编译与烧录

安装 Arduino ESP32 Core 3.3.10 以及：

- Adafruit GFX Library
- Adafruit SSD1306
- PubSubClient 2.8.0

二维码使用 ESP32 Core 自带的 `espressif__qrcode`，不需要额外 QRCode 库。

```powershell
arduino-cli compile `
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,USBMode=default,CDCOnBoot=default" `
  .\ESP32OLEDHub

arduino-cli upload `
  -p COM9 `
  --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi,USBMode=default,CDCOnBoot=default" `
  .\ESP32OLEDHub
```

### 无线烧录

第一次仍然需要用 Type-C 执行上面的 `arduino-cli upload`。刷入 v0.5.0 后，手机或电脑连接 `OLED-Hub-XXXX` 热点，打开 `http://192.168.4.1/`，在“无线烧录”面板选择 Arduino 编译输出的 `.bin` 固件并点击“上传并烧录”。

无线烧录入口只接受来自设备热点侧的请求，不在家庭 Wi-Fi 地址上开放。烧录过程中不要断电；网页和 OLED 会同时显示写入状态，完成后设备会自动重启。

### 源码直接烧录助手

ESP32 和手机浏览器不能直接编译 Arduino/C++ 源码；源码编译需要在电脑上完成。v0.5.0 提供本地中文烧录助手，可以编译当前仓库、上传源码 ZIP 编译，或上传现成 `.bin`，再通过设备 OTA 接口无线烧录。

电脑本机使用：

```powershell
python .\tools\source_ota_server.py
```

手机控制电脑编译烧录时，让手机和电脑连到同一个 `OLED-Hub-XXXX` 热点或同一局域网，然后在电脑上运行：

```powershell
python .\tools\source_ota_server.py --host 0.0.0.0
```

浏览器打开 `http://电脑IP:8765/`。助手默认只支持本项目的 ESP32-S3 N16R8 FQBN；如果没有找到 `arduino-cli`，会下载 Arduino 官方便携版到 `.tool-cache/`，该目录不会提交到 Git。

修改 `web/index.html` 后必须重新生成内嵌页面：

```powershell
python .\tools\embed_web.py
```

验证：

```powershell
python -m unittest discover -s tests -v
```

## 项目结构

```text
ESP32OLEDHub/     Arduino 固件与生成的内嵌网页
web/              手机后台源文件
tools/            网页嵌入与 Windows 快捷键桥
tests/            一致性、安全与功能契约测试
docs/plans/       设计说明和 ADR
```

## License

MIT
