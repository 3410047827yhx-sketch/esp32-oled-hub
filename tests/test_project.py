import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = (ROOT / "ESP32OLEDHub" / "ESP32OLEDHub.ino").read_text(encoding="utf-8")
WEB = (ROOT / "web" / "index.html").read_text(encoding="utf-8")
HEADER = (ROOT / "ESP32OLEDHub" / "web_ui.h").read_text(encoding="utf-8")
HELPER = (ROOT / "tools" / "source_ota_server.py").read_text(encoding="utf-8")
GITIGNORE = (ROOT / ".gitignore").read_text(encoding="utf-8")


class ProjectTests(unittest.TestCase):
    def test_version_is_visible_and_synchronized(self):
        self.assertIn('const char* VERSION = "0.5.0"', FIRMWARE)
        self.assertIn("固件 0.5.0", WEB)

    def test_all_builtin_apps_are_exposed(self):
        app_ids = (
            "dino", "codex", "timer", "home", "notify", "shortcut", "qr",
            "calendar", "weather", "server", "wifi", "clock", "pet", "reaction", "system",
        )
        self.assertIn("const uint8_t APP_COUNT = 15", FIRMWARE)
        for app_id in app_ids:
            self.assertIn(f'{{"{app_id}"', FIRMWARE)
            self.assertRegex(WEB, rf"id:'{app_id}'")

    def test_phone_time_sync_is_bounded(self):
        self.assertIn('server.on("/api/time", HTTP_POST, updateTime)', FIRMWARE)
        self.assertIn("epoch < 1577836800ULL", FIRMWARE)
        self.assertIn("epoch > 4102444800ULL", FIRMWARE)
        self.assertIn("offset < -720 || offset > 840", FIRMWARE)
        self.assertIn("syncTime()", WEB)

    def test_mobile_editor_is_embedded(self):
        self.assertIn('name="viewport"', WEB)
        self.assertIn("保存并应用到 OLED", WEB)
        self.assertIn(WEB.strip(), HEADER)

    def test_mobile_editor_is_chinese_first(self):
        for text in (
            "OLED 实时预览", "外观设置", "设备标题", "网络", "家庭 Wi-Fi 名称",
            "工具应用", "今日番茄钟", "已安装应用", "设备在线", "本地预览",
        ):
            self.assertIn(text, WEB)
        for text in (
            "Hub appearance", "Installed apps", "Save & apply to OLED",
            "Reset focus stats", "Send test notification", "DEVICE ONLINE",
        ):
            self.assertNotIn(text, WEB)

    def test_config_mutation_requires_hub_header(self):
        self.assertIn('server.header("X-OLED-Hub") == "1"', FIRMWARE)
        self.assertIn("'X-OLED-Hub':'1'", WEB)

    def test_wireless_ota_is_ap_only_and_visual(self):
        self.assertIn("#include <Update.h>", FIRMWARE)
        self.assertIn('server.on("/api/ota/status", HTTP_GET, sendOtaStatus)', FIRMWARE)
        self.assertIn('server.on("/api/ota", HTTP_POST, finishOtaUpload, handleOtaUpload)', FIRMWARE)
        self.assertIn("otaUploadAllowed", FIRMWARE)
        self.assertIn("requestFromManagementAp() && server.header(\"X-OLED-Hub\") == \"1\"", FIRMWARE)
        self.assertIn("Update.begin(sketchSpace, U_FLASH)", FIRMWARE)
        self.assertIn("Update.end(true) && Update.isFinished()", FIRMWARE)
        self.assertIn("ESP.restart()", FIRMWARE)
        self.assertIn("无线烧录", WEB)
        self.assertIn("上传并烧录", WEB)
        self.assertIn("XMLHttpRequest", WEB)

    def test_source_flash_helper_builds_and_flashes_without_shell(self):
        self.assertIn("源码烧录助手", HELPER)
        self.assertIn("ThreadingHTTPServer", HELPER)
        self.assertIn("safe_extract_zip", HELPER)
        self.assertIn("FQBN =", HELPER)
        self.assertIn("esp32:esp32:esp32s3:FlashSize=16M", HELPER)
        self.assertIn("/api/build-current", HELPER)
        self.assertIn("/api/build-zip", HELPER)
        self.assertIn("/api/flash-bin", HELPER)
        self.assertIn('"X-OLED-Hub": "1"', HELPER)
        self.assertIn("subprocess.Popen", HELPER)
        self.assertNotIn("shell=True", HELPER)
        self.assertIn(".tool-cache/", GITIGNORE)

    def test_management_api_is_not_exposed_on_home_wifi(self):
        self.assertIn("requestFromManagementAp", FIRMWARE)
        self.assertIn("server.client().localIP() == WiFi.softAPIP()", FIRMWARE)
        self.assertIn('{\\"error\\":\\"ap only\\"}', FIRMWARE)

    def test_settings_api_is_bounded_and_does_not_return_secrets(self):
        self.assertIn('server.on("/api/settings", HTTP_GET, sendSettings)', FIRMWARE)
        self.assertIn('server.on("/api/settings", HTTP_POST, updateSettings)', FIRMWARE)
        self.assertIn("has_wifi_password", FIRMWARE)
        self.assertIn("has_mqtt_password", FIRMWARE)
        send_settings = FIRMWARE.split("void sendSettings()", 1)[1].split("void updateSettings()", 1)[0]
        self.assertNotIn("staPassword", send_settings)
        self.assertNotIn("mqttPassword", send_settings)
        self.assertIn("MAX_QR_TEXT = 32", FIRMWARE)
        self.assertIn("MAX_MONITOR_URL = 160", FIRMWARE)
        self.assertIn("validMonitorUrl", FIRMWARE)

    def test_mqtt_home_assistant_and_notification_topic_are_fixed_integrations(self):
        self.assertIn("#include <PubSubClient.h>", FIRMWARE)
        self.assertIn('"homeassistant/sensor/"', FIRMWARE)
        self.assertIn('"notification/set"', FIRMWARE)
        self.assertIn("publishHomeAssistantDiscovery", FIRMWARE)
        self.assertNotIn("json_path", FIRMWARE.lower())
        self.assertNotIn("api card", WEB.lower())

    def test_ble_notification_inbox_uses_nordic_uart_service(self):
        self.assertIn("6E400001-B5A3-F393-E0A9-E50E24DCCA9E", FIRMWARE)
        self.assertIn("6E400002-B5A3-F393-E0A9-E50E24DCCA9E", FIRMWARE)
        self.assertIn("class NotificationRxCallbacks", FIRMWARE)

    def test_shortcuts_are_whitelisted_and_bridge_never_evaluates_input(self):
        bridge = (ROOT / "tools" / "shortcut_bridge.ps1").read_text(encoding="utf-8")
        for action in ("COPY", "PASTE", "SAVE", "UNDO"):
            self.assertIn(f'"HK1|{action}"', FIRMWARE)
            self.assertIn(f"'HK1|{action}'", bridge)
        self.assertNotRegex(bridge, r"\b(Invoke-Expression|iex)\b")

    def test_weather_calendar_qr_and_monitor_are_configurable(self):
        for field in (
            "weather_enabled", "weather_lat", "weather_lon", "calendar_title",
            "calendar_epoch", "qr_text", "monitor_enabled", "monitor_url",
        ):
            self.assertIn(field, WEB)
            self.assertIn(field, FIRMWARE)
        self.assertIn("api.open-meteo.com/v1/forecast", FIRMWARE)
        self.assertIn("esp_qrcode_generate", FIRMWARE)

    def test_focus_statistics_are_persistent_and_published(self):
        self.assertIn("recordFocusSession", FIRMWARE)
        self.assertIn('preferences.putUInt("focus_all"', FIRMWARE)
        self.assertIn('preferences.putUInt("focus_mins"', FIRMWARE)
        self.assertIn('"focus_sessions"', FIRMWARE)
        self.assertIn('"focus_minutes"', FIRMWARE)

    def test_captive_portal_has_dns_and_platform_probes(self):
        self.assertIn('dnsServer.start(53, "*", address)', FIRMWARE)
        for path in ("/generate_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt"):
            self.assertIn(path, FIRMWARE)

    def test_user_labels_are_bounded_and_known_ids_are_validated(self):
        self.assertIn("cleanLabel(server.arg(\"title\"), 12)", FIRMWARE)
        self.assertIn("if (!applyOrder(newOrder))", FIRMWARE)
        self.assertIn("result.length() < limit", FIRMWARE)

    def test_no_private_credential_shapes(self):
        combined = FIRMWARE + WEB
        self.assertIsNone(re.search(r"sk-[A-Za-z0-9_-]{16,}", combined))
        self.assertNotRegex(combined, r'(?i)wifi[_ -]?password\s*=\s*"[^\"]+"')
        self.assertNotIn("BEGIN PRIVATE KEY", combined)


if __name__ == "__main__":
    unittest.main()
