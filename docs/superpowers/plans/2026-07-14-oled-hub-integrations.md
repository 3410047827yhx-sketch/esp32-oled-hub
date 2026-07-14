# OLED Hub Integrations Implementation Plan

> **For agentic workers:** REQUIRED: Use superpowers:subagent-driven-development (if subagents available) or superpowers:executing-plans to implement this plan. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship OLED Hub v0.3.0 with MQTT/Home Assistant, BLE notifications, shortcut control, Pomodoro statistics, QR, calendar, weather, and server monitoring while preserving v0.2.0 behavior.

**Architecture:** Keep the current single-sketch firmware and embedded single-page editor. Add AP+STA networking and bounded background service loops; persist settings in Preferences while never returning stored passwords.

**Tech Stack:** ESP32 Arduino Core 3.3.10, Adafruit SSD1306/GFX, ESP32 BLE/HTTP/QR libraries, PubSubClient 2.8.0, vanilla HTML/CSS/JavaScript, Python unittest.

---

## Chunk 1: Contract and persistence

### Task 1: Lock the v0.3.0 contract in tests

**Files:**
- Modify: `tests/test_project.py`

- [ ] Add failing assertions for version 0.3.0 and all 15 App IDs.
- [ ] Add failing assertions for Wi-Fi/MQTT secret non-disclosure, BLE NUS UUIDs, MQTT Discovery, QR bounds, HTTP monitor bounds, shortcut whitelist, and updated embedded UI.
- [ ] Run `python -m unittest discover -s tests -v` and verify the new tests fail.

### Task 2: Add settings and safe persistence

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Increase the app table to 15 entries and update the default order.
- [ ] Add bounded settings for Wi-Fi, MQTT, coordinates, QR, calendar, and monitor URL.
- [ ] Persist secrets but expose only `has_wifi_password` and `has_mqtt_password` booleans.
- [ ] Run the tests and verify persistence/security contract tests pass.

## Chunk 2: Connectivity and integrations

### Task 3: Implement AP+STA and online service state

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Add non-blocking STA connect/reconnect without stopping the AP.
- [ ] Add `/api/settings` GET/POST with the existing mutation header and strict bounds.
- [ ] Add NTP sync after STA connection.
- [ ] Verify invalid fields return 400 and password values never appear in GET JSON.

### Task 4: Implement MQTT and Home Assistant Discovery

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Configure PubSubClient only when enabled and connected to STA.
- [ ] Publish retained availability and discovery for uptime, RSSI, focus sessions, and focus minutes.
- [ ] Subscribe to the notification topic and route bounded payloads to the notification inbox.
- [ ] Verify the N16R8 target compiles with PubSubClient 2.8.0.

### Task 5: Implement weather and server monitor

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Fetch and minimally parse Open-Meteo current temperature/weather code.
- [ ] Probe one validated HTTP/HTTPS URL with a three-second timeout.
- [ ] Add Weather and Server OLED apps with stale/offline/error states.
- [ ] Verify disabled features issue no requests and offline states remain responsive.

## Chunk 3: Local apps and bridges

### Task 6: Implement BLE notification inbox

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Add Nordic UART compatible BLE service and bounded RX parsing.
- [ ] Add a notification app with title/body pages and connection state.
- [ ] Restart advertising after disconnect.

### Task 7: Implement shortcuts and Windows bridge

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`
- Create: `tools/shortcut_bridge.ps1`

- [ ] Add Copy, Paste, Save, and Undo actions to the shortcut app.
- [ ] Emit only `HK1` whitelist frames through CH340 serial.
- [ ] Convert those frames to keyboard input with Windows `SendKeys`; never execute received text as code or shell.
- [ ] Verify malformed and unknown frames are ignored.

### Task 8: Implement Pomodoro statistics, QR, and calendar

**Files:**
- Modify: `ESP32OLEDHub/ESP32OLEDHub.ino`

- [ ] Persist completed sessions, total focus minutes, and the local date counter.
- [ ] Render QR version 2 at 2× scale within the 128×64 display and reject data over 32 bytes.
- [ ] Show the configured next calendar event and relative status.
- [ ] Verify completion increments once and survives Preferences reload.

## Chunk 4: Mobile editor and delivery

### Task 9: Extend the mobile editor

**Files:**
- Modify: `web/index.html`
- Regenerate: `ESP32OLEDHub/web_ui.h`

- [ ] Add compact Network, MQTT/Home Assistant, Weather, Calendar, QR, and Server Monitor panels.
- [ ] Keep passwords blank on load and label blank as “keep existing”.
- [ ] Preserve app ordering, toggles, OLED preview, and 390px mobile layout.
- [ ] Run `python tools/embed_web.py` and verify exact embedding.

### Task 10: Verify, flash, and document

**Files:**
- Modify: `README.md`

- [ ] Install PubSubClient 2.8.0; use the QR encoder bundled with ESP32 Core 3.3.10.
- [ ] Run all Python tests and the security scan.
- [ ] Compile for `esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,PSRAM=opi`.
- [ ] Upload to COM9 and inspect the serial boot log.
- [ ] Update README with setup instructions, BLE payload format, MQTT topics, HA discovery, shortcut bridge, and hardware USB limitation.
