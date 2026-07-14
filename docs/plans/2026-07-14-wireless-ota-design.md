# OLED Hub v0.4.0 无线烧录设计

## 目标

v0.4.0 为现有 ESP32-S3 N16R8 OLED Hub 增加浏览器无线烧录能力。首次安装仍然需要 Type-C；之后用户连接设备自带的 `OLED-Hub-XXXX` 管理热点，打开 `http://192.168.4.1/`，在中文可视化面板上传 Arduino 编译生成的 `.bin` 固件完成 OTA 更新。

## 方案

固件沿用现有 16MB 双 OTA 分区，不修改分区表。WebServer 新增两个接口：

- `GET /api/ota/status` 返回版本、芯片、可用 OTA 空间、写入状态。
- `POST /api/ota` 接收 multipart 固件上传，并通过 Arduino ESP32 `Update` 写入空闲 App 分区。

上传入口继承现有管理安全边界：请求必须来自 SoftAP 管理地址，并带有 `X-OLED-Hub: 1` 请求头。这样家庭 Wi-Fi 的 STA 地址不会暴露烧录接口。

## 用户体验

网页新增“无线烧录”中文面板，显示当前固件、芯片、可用空间、烧录状态和上传进度。用户选择 `.bin` 后点击“上传并烧录”，浏览器显示进度；固件端 OLED 同步显示 OTA 写入状态。写入完成后设备延迟约 1.5 秒自动重启。

## 错误处理

接口拒绝非热点侧请求、缺少专用头的请求和非 `.bin` 文件。写入失败时调用 `Update.abort()`，OLED 显示失败状态，网页返回 JSON 状态。ESP32 OTA 写入只有在 `Update.end(true)` 且 `Update.isFinished()` 成功后才触发重启。

## 验证

测试覆盖版本同步、OTA 路由、热点鉴权、Update 写入路径、重启路径和中文 UI 文案。交付前运行嵌入脚本、单元测试和 Arduino 编译。
