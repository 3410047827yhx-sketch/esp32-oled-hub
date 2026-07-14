#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <Update.h>
#include <qrcode.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <time.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE == 0
#include <USB.h>
#include <USBHIDKeyboard.h>
#endif
#include "web_ui.h"

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define OLED_ADDRESS 0x3C
#define OLED_SDA 8
#define OLED_SCL 9
#define BUTTON_PIN 0

const char* VERSION = "0.5.0";
const uint16_t LONG_PRESS_MS = 700;
const uint16_t DEBOUNCE_MS = 25;
const uint16_t OTA_REBOOT_DELAY_MS = 1500;
const uint8_t APP_COUNT = 15;
const uint8_t MAX_QR_TEXT = 32;
const uint16_t MAX_MONITOR_URL = 160;
const char* DEFAULT_ORDER = "dino,codex,timer,home,notify,shortcut,qr,calendar,weather,server,wifi,clock,pet,reaction,system";

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
WebServer server(80);
DNSServer dnsServer;
Preferences preferences;
WiFiClient mqttNetwork;
PubSubClient mqttClient(mqttNetwork);
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE == 0
USBHIDKeyboard Keyboard;
#endif

struct AppConfig {
  String id;
  String label;
  bool enabled;
};

AppConfig apps[APP_COUNT] = {
  {"dino", "DINO RUN", true},
  {"codex", "CODEX", true},
  {"timer", "FOCUS", true},
  {"home", "HOME", true},
  {"notify", "NOTIFY", true},
  {"shortcut", "SHORTCUT", true},
  {"qr", "QR CODE", true},
  {"calendar", "CALENDAR", true},
  {"weather", "WEATHER", true},
  {"server", "SERVER", true},
  {"wifi", "WI-FI", true},
  {"clock", "CLOCK", true},
  {"pet", "PIXEL PET", true},
  {"reaction", "REACTION", true},
  {"system", "SYSTEM", true},
};

String hubTitle = "OLED HUB";
String menuTheme = "outline";
String accessPointName;
String accessPointPassword;
String deviceId;
int selectedIndex = 0;
int runningIndex = -1;
bool menuDirty = true;

bool otaUploadActive = false;
bool otaUploadOk = false;
String otaStatus = "idle";
uint32_t otaWrittenBytes = 0;
uint32_t otaExpectedBytes = 0;
uint32_t otaRebootAt = 0;

String staSsid;
String staPassword;
uint32_t staLastAttempt = 0;
bool staWasConnected = false;

bool mqttEnabled = false;
String mqttHost;
uint16_t mqttPort = 1883;
String mqttUser;
String mqttPassword;
String mqttBaseTopic;
uint32_t mqttLastAttempt = 0;
uint32_t mqttLastPublish = 0;
bool mqttDiscoveryPublished = false;

bool weatherEnabled = false;
float weatherLatitude = 31.2304f;
float weatherLongitude = 121.4737f;
float weatherTemperature = 0;
int weatherCode = -1;
bool weatherFresh = false;
uint32_t weatherLastFetch = 0;
uint32_t weatherLastDraw = 0;

String qrText = "http://192.168.4.1";
String calendarTitle = "NO EVENT";
uint64_t calendarEpoch = 0;
uint8_t calendarPage = 0;
uint32_t calendarLastDraw = 0;

bool monitorEnabled = false;
String monitorUrl;
int monitorStatusCode = 0;
uint32_t monitorLatencyMs = 0;
uint32_t monitorSuccessCount = 0;
uint32_t monitorFailureCount = 0;
uint32_t monitorLastCheck = 0;
uint32_t monitorLastDraw = 0;

String notificationTitle = "NOTIFICATION";
String notificationBody = "Waiting for BLE or MQTT";
uint32_t notificationReceivedAt = 0;
uint8_t notificationPage = 0;
uint32_t notificationLastDraw = 0;
volatile bool bleConnected = false;
volatile bool bleRestartAdvertising = false;
portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;
char blePending[129] = {};
volatile bool blePendingReady = false;

uint8_t shortcutIndex = 0;
uint32_t shortcutFeedbackUntil = 0;
uint32_t shortcutLastDraw = 0;

uint32_t focusTotalSessions = 0;
uint32_t focusTotalMinutes = 0;
uint32_t focusTodaySessions = 0;
uint32_t focusDayKey = 0;

uint64_t clockEpochAtSync = 0;
uint32_t clockSyncedAt = 0;
int16_t clockOffsetMinutes = 480;
bool clockShowDate = false;
uint32_t clockLastDraw = 0;

enum ButtonEvent : uint8_t { BUTTON_NONE, BUTTON_SHORT, BUTTON_LONG };

ButtonEvent pollButton() {
  static bool rawState = HIGH;
  static bool stableState = HIGH;
  static uint32_t changedAt = 0;
  static uint32_t pressedAt = 0;
  static bool longFired = false;

  bool reading = digitalRead(BUTTON_PIN);
  uint32_t now = millis();
  if (reading != rawState) {
    rawState = reading;
    changedAt = now;
  }
  if (now - changedAt >= DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {
      pressedAt = now;
      longFired = false;
    } else if (!longFired) {
      return BUTTON_SHORT;
    }
  }
  if (stableState == LOW && !longFired && now - pressedAt >= LONG_PRESS_MS) {
    longFired = true;
    return BUTTON_LONG;
  }
  return BUTTON_NONE;
}

void drawCentered(const String& text, int16_t y, uint8_t size) {
  int16_t x1, y1;
  uint16_t width, height;
  display.setTextSize(size);
  display.getTextBounds(text, 0, y, &x1, &y1, &width, &height);
  display.setCursor(max(0, (SCREEN_WIDTH - (int)width) / 2), y);
  display.print(text);
}

String cleanLabel(String value, uint8_t limit) {
  value.trim();
  String result;
  result.reserve(limit);
  for (size_t i = 0; i < value.length() && result.length() < limit; i++) {
    char c = value[i];
    if (c >= 32 && c <= 126) result += c;
  }
  return result;
}

String cleanAscii(String value, size_t limit) {
  value.trim();
  String result;
  result.reserve(min(limit, value.length()));
  for (size_t i = 0; i < value.length() && result.length() < limit; i++) {
    char c = value[i];
    if (c >= 32 && c <= 126) result += c;
  }
  return result;
}

String cleanNetworkName(String value, size_t limit) {
  value.trim();
  if (value.length() > limit) value.remove(limit);
  for (size_t i = 0; i < value.length(); i++) {
    if ((uint8_t)value[i] < 32 || value[i] == 127) return "";
  }
  return value;
}

bool validHost(const String& value) {
  if (value.length() == 0 || value.length() > 63) return false;
  for (size_t i = 0; i < value.length(); i++) {
    char c = value[i];
    if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_') return false;
  }
  return true;
}

bool validTopic(const String& value) {
  if (value.length() == 0 || value.length() > 48 || value[0] == '/' || value.endsWith("/")) return false;
  for (size_t i = 0; i < value.length(); i++) {
    char c = value[i];
    if (!isalnum((unsigned char)c) && c != '/' && c != '-' && c != '_') return false;
  }
  return true;
}

bool validMonitorUrl(const String& value) {
  if (value.length() == 0 || value.length() > MAX_MONITOR_URL) return false;
  if (!value.startsWith("http://") && !value.startsWith("https://")) return false;
  if (value.indexOf('@') >= 0 || value.indexOf(' ') >= 0 || value.indexOf('\r') >= 0 || value.indexOf('\n') >= 0) return false;
  return true;
}

void saveSettings() {
  preferences.begin("oled-hub", false);
  preferences.putString("wifi_ssid", staSsid);
  preferences.putString("wifi_pass", staPassword);
  preferences.putBool("mqtt_on", mqttEnabled);
  preferences.putString("mqtt_host", mqttHost);
  preferences.putUShort("mqtt_port", mqttPort);
  preferences.putString("mqtt_user", mqttUser);
  preferences.putString("mqtt_pass", mqttPassword);
  preferences.putString("mqtt_topic", mqttBaseTopic);
  preferences.putBool("weather_on", weatherEnabled);
  preferences.putFloat("weather_lat", weatherLatitude);
  preferences.putFloat("weather_lon", weatherLongitude);
  preferences.putString("qr_text", qrText);
  preferences.putString("cal_title", calendarTitle);
  preferences.putULong64("cal_epoch", calendarEpoch);
  preferences.putBool("monitor_on", monitorEnabled);
  preferences.putString("monitor_url", monitorUrl);
  preferences.end();
}

void loadSettings() {
  preferences.begin("oled-hub", true);
  staSsid = cleanNetworkName(preferences.getString("wifi_ssid", ""), 32);
  staPassword = preferences.getString("wifi_pass", "");
  if (staPassword.length() > 63) staPassword = "";
  mqttEnabled = preferences.getBool("mqtt_on", false);
  mqttHost = cleanAscii(preferences.getString("mqtt_host", ""), 63);
  mqttPort = preferences.getUShort("mqtt_port", 1883);
  if (mqttPort == 0) mqttPort = 1883;
  mqttUser = cleanAscii(preferences.getString("mqtt_user", ""), 32);
  mqttPassword = preferences.getString("mqtt_pass", "");
  if (mqttPassword.length() > 64) mqttPassword = "";
  mqttBaseTopic = cleanAscii(preferences.getString("mqtt_topic", ""), 48);
  weatherEnabled = preferences.getBool("weather_on", false);
  weatherLatitude = constrain(preferences.getFloat("weather_lat", 31.2304f), -90.0f, 90.0f);
  weatherLongitude = constrain(preferences.getFloat("weather_lon", 121.4737f), -180.0f, 180.0f);
  qrText = cleanAscii(preferences.getString("qr_text", "http://192.168.4.1"), MAX_QR_TEXT);
  if (qrText.length() == 0) qrText = "http://192.168.4.1";
  calendarTitle = cleanAscii(preferences.getString("cal_title", "NO EVENT"), 20);
  if (calendarTitle.length() == 0) calendarTitle = "NO EVENT";
  calendarEpoch = preferences.getULong64("cal_epoch", 0);
  monitorEnabled = preferences.getBool("monitor_on", false);
  monitorUrl = cleanAscii(preferences.getString("monitor_url", ""), MAX_MONITOR_URL);
  preferences.end();
  if (!validMonitorUrl(monitorUrl)) {
    monitorEnabled = false;
    monitorUrl = "";
  }
  if (!validHost(mqttHost) || !validTopic(mqttBaseTopic)) mqttEnabled = false;
}

void saveFocusStats() {
  preferences.begin("oled-hub", false);
  preferences.putUInt("focus_all", focusTotalSessions);
  preferences.putUInt("focus_mins", focusTotalMinutes);
  preferences.putUInt("focus_today", focusTodaySessions);
  preferences.putUInt("focus_day", focusDayKey);
  preferences.end();
}

void loadFocusStats() {
  preferences.begin("oled-hub", true);
  focusTotalSessions = preferences.getUInt("focus_all", 0);
  focusTotalMinutes = preferences.getUInt("focus_mins", 0);
  focusTodaySessions = preferences.getUInt("focus_today", 0);
  focusDayKey = preferences.getUInt("focus_day", 0);
  preferences.end();
}

int findApp(const String& id) {
  for (int i = 0; i < APP_COUNT; i++) {
    if (apps[i].id == id) return i;
  }
  return -1;
}

bool csvContains(const String& csv, const String& value) {
  return (String(",") + csv + ",").indexOf(String(",") + value + ",") >= 0;
}

bool applyOrder(const String& csv) {
  AppConfig ordered[APP_COUNT];
  bool used[APP_COUNT] = {};
  int count = 0;
  int start = 0;
  while (start <= (int)csv.length() && count < APP_COUNT) {
    int comma = csv.indexOf(',', start);
    if (comma < 0) comma = csv.length();
    String id = csv.substring(start, comma);
    int source = findApp(id);
    if (source < 0 || used[source]) return false;
    ordered[count++] = apps[source];
    used[source] = true;
    start = comma + 1;
  }
  if (count != APP_COUNT) return false;
  for (int i = 0; i < APP_COUNT; i++) apps[i] = ordered[i];
  return true;
}

String currentOrder() {
  String result;
  for (int i = 0; i < APP_COUNT; i++) {
    if (i) result += ',';
    result += apps[i].id;
  }
  return result;
}

void saveConfig() {
  preferences.begin("oled-hub", false);
  preferences.putString("title", hubTitle);
  preferences.putString("theme", menuTheme);
  preferences.putString("order", currentOrder());
  for (int i = 0; i < APP_COUNT; i++) {
    preferences.putString(("label_" + apps[i].id).c_str(), apps[i].label);
    preferences.putBool(("on_" + apps[i].id).c_str(), apps[i].enabled);
  }
  preferences.end();
}

void loadConfig() {
  preferences.begin("oled-hub", true);
  hubTitle = cleanLabel(preferences.getString("title", "OLED HUB"), 12);
  if (hubTitle.length() == 0) hubTitle = "OLED HUB";
  menuTheme = preferences.getString("theme", "outline") == "solid" ? "solid" : "outline";
  for (int i = 0; i < APP_COUNT; i++) {
    String key = apps[i].id;
    String savedLabel = cleanLabel(preferences.getString(("label_" + key).c_str(), apps[i].label), 10);
    if (savedLabel.length()) apps[i].label = savedLabel;
    apps[i].enabled = preferences.getBool(("on_" + key).c_str(), true);
  }
  String order = preferences.getString("order", DEFAULT_ORDER);
  preferences.end();
  applyOrder(order);
}

int firstEnabled() {
  for (int i = 0; i < APP_COUNT; i++) if (apps[i].enabled) return i;
  return -1;
}

int nextEnabled(int from) {
  for (int offset = 1; offset <= APP_COUNT; offset++) {
    int candidate = (from + offset + APP_COUNT) % APP_COUNT;
    if (apps[candidate].enabled) return candidate;
  }
  return -1;
}

void ensureSelection() {
  if (selectedIndex < 0 || selectedIndex >= APP_COUNT || !apps[selectedIndex].enabled) {
    selectedIndex = firstEnabled();
  }
}

void drawMenu() {
  ensureSelection();
  display.invertDisplay(false);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  if (menuTheme == "solid") {
    display.fillRect(0, 0, 128, 13, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
    display.setCursor(3, 3);
    display.print(hubTitle);
    display.setTextColor(SSD1306_WHITE);
  } else {
    display.setCursor(3, 2);
    display.print(hubTitle);
    display.drawLine(0, 12, 127, 12, SSD1306_WHITE);
  }
  display.setCursor(112, 2);
  if (menuTheme == "solid") display.setTextColor(SSD1306_BLACK);
  display.print("AP");
  display.setTextColor(SSD1306_WHITE);

  if (selectedIndex < 0) {
    drawCentered("NO APPS", 27, 1);
    drawCentered("Use phone editor", 44, 1);
  } else {
    drawCentered(apps[selectedIndex].label, 22, apps[selectedIndex].label.length() <= 9 ? 2 : 1);
    drawCentered("HOLD TO OPEN", 46, 1);
    int enabledCount = 0;
    int activeDot = 0;
    for (int i = 0; i < APP_COUNT; i++) {
      if (!apps[i].enabled) continue;
      if (i == selectedIndex) activeDot = enabledCount;
      enabledCount++;
    }
    int startX = (128 - (enabledCount * 7 - 3)) / 2;
    for (int i = 0; i < enabledCount; i++) {
      if (i == activeDot) display.fillRect(startX + i * 7, 58, 4, 4, SSD1306_WHITE);
      else display.drawRect(startX + i * 7, 58, 4, 4, SSD1306_WHITE);
    }
  }
  display.display();
  menuDirty = false;
}

// ---------------- Dino app ----------------

enum DinoState : uint8_t { DINO_START, DINO_PLAYING, DINO_OVER };
DinoState dinoState = DINO_START;
float dinoY = 41, dinoVelocity = 0, obstacleX = 150, dinoSpeed = 2;
int obstacleWidth = 6, obstacleHeight = 16;
uint32_t dinoScore = 0, dinoBest = 0, dinoFrame = 0, dinoLastFrame = 0;

void dinoPlaceObstacle(bool first) {
  obstacleWidth = random(5, 9);
  obstacleHeight = random(11, 22);
  obstacleX = 128 + random(first ? 25 : 50, first ? 60 : 110);
}

void dinoStartGame() {
  dinoY = 41;
  dinoVelocity = 0;
  dinoSpeed = 2;
  dinoScore = 0;
  dinoFrame = 0;
  dinoPlaceObstacle(true);
  dinoState = DINO_PLAYING;
}

bool dinoOnGround() { return dinoY >= 40.9f; }

void dinoDrawScene() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0); display.print("HI "); display.print(dinoBest);
  display.setCursor(98, 0); display.print(dinoScore);
  display.drawLine(0, 55, 127, 55, SSD1306_WHITE);
  int y = (int)dinoY;
  display.fillRect(16, y + 5, 8, 7, SSD1306_WHITE);
  display.fillRect(21, y, 5, 7, SSD1306_WHITE);
  display.drawPixel(24, y + 2, SSD1306_BLACK);
  display.fillTriangle(16, y + 6, 11, y + 4, 16, y + 10, SSD1306_WHITE);
  bool step = (dinoFrame / 4) % 2;
  display.drawLine(18, y + 11, step ? 17 : 16, y + 14, SSD1306_WHITE);
  display.drawLine(22, y + 11, step ? 24 : 22, y + 14, SSD1306_WHITE);
  int ox = (int)obstacleX;
  display.fillRect(ox, 55 - obstacleHeight, obstacleWidth, obstacleHeight, SSD1306_WHITE);
  int offset = (dinoFrame * 2) % 12;
  for (int x = -offset; x < 128; x += 12) display.drawPixel(x, 60, SSD1306_WHITE);
  display.display();
}

void dinoHandleShort() {
  if (dinoState == DINO_START || dinoState == DINO_OVER) dinoStartGame();
  else if (dinoOnGround()) dinoVelocity = -4.3f;
}

void dinoLoop() {
  if (millis() - dinoLastFrame < 33) return;
  dinoLastFrame = millis();
  if (dinoState == DINO_START) {
    display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
    drawCentered("DINO RUN", 8, 2); drawCentered("Press to start", 36, 1); drawCentered("Hold: hub", 52, 1); display.display();
    return;
  }
  if (dinoState == DINO_OVER) {
    display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
    drawCentered("GAME OVER", 5, 2); drawCentered("SCORE " + String(dinoScore), 31, 1); drawCentered("PRESS AGAIN", 49, 1); display.display();
    return;
  }
  dinoVelocity += 0.28f;
  dinoY += dinoVelocity;
  if (dinoY >= 41) { dinoY = 41; dinoVelocity = 0; }
  obstacleX -= dinoSpeed;
  if (obstacleX + obstacleWidth < 0) {
    dinoScore++;
    dinoSpeed = min(4.5f, 2.0f + dinoScore * 0.12f);
    dinoPlaceObstacle(false);
  }
  int ox = (int)obstacleX;
  if (25 > ox && 15 < ox + obstacleWidth && (int)dinoY + 14 > 55 - obstacleHeight) {
    dinoBest = max(dinoBest, dinoScore);
    dinoState = DINO_OVER;
  }
  dinoFrame++;
  dinoDrawScene();
}

// ---------------- Codex app ----------------

struct CodexState {
  String status = "IDLE";
  int step = 0;
  int total = 0;
  uint32_t elapsed = 0;
  String tool = "-";
  String program = "-";
  String command = "Waiting for Codex";
};

CodexState codex;
String serialLine;
uint32_t codexLastFrame = 0;
uint32_t codexLastDraw = 0;

void parseCodexFrame(String line) {
  line.trim();
  String fields[8];
  int field = 0, start = 0;
  for (int i = 0; i <= (int)line.length() && field < 8; i++) {
    if (i == (int)line.length() || line[i] == '|') {
      fields[field++] = line.substring(start, i);
      start = i + 1;
    }
  }
  if (field != 8 || fields[0] != "CX1") return;
  codex.status = fields[1].substring(0, 8);
  codex.step = (int)max(0L, fields[2].toInt());
  codex.total = (int)max(0L, fields[3].toInt());
  codex.elapsed = (uint32_t)max(0L, fields[4].toInt());
  codex.tool = fields[5];
  codex.program = fields[6];
  codex.command = fields[7];
  codexLastFrame = millis();
}

void readCodexSerial() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n') { parseCodexFrame(serialLine); serialLine = ""; }
    else if (c != '\r' && serialLine.length() < 255) serialLine += c;
  }
}

String elapsedText(uint32_t seconds) {
  char buffer[10];
  snprintf(buffer, sizeof(buffer), "%02lu:%02lu", seconds / 60, seconds % 60);
  return String(buffer);
}

void codexLoop() {
  if (millis() - codexLastDraw < 100) return;
  codexLastDraw = millis();
  display.invertDisplay(codex.status == "DONE" && ((millis() / 300) % 2));
  display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  if (codexLastFrame == 0 || millis() - codexLastFrame > 5000) {
    drawCentered("CODEX OFFLINE", 12, 1); drawCentered("Start monitor.py", 29, 1); drawCentered("Hold: hub", 48, 1); display.display(); return;
  }
  display.setCursor(0, 0); display.print("CODEX "); display.print(codex.status);
  String timer = elapsedText(codex.elapsed); display.setCursor(128 - timer.length() * 6, 0); display.print(timer);
  display.drawRect(0, 11, 128, 6, SSD1306_WHITE);
  if (codex.total > 0) display.fillRect(1, 12, constrain(codex.step, 0, codex.total) * 126 / codex.total, 4, SSD1306_WHITE);
  display.setCursor(0, 21); display.print("STEP "); display.print(codex.step); display.print('/'); display.print(codex.total);
  display.setCursor(0, 31); display.print("TOOL "); display.print(codex.tool.substring(0, 14));
  display.setCursor(0, 41); display.print("RUN  "); display.print(codex.program.substring(0, 14));
  display.setCursor(0, 53); display.print(codex.command.substring(0, 21));
  display.display();
}

// ---------------- Focus timer app ----------------

const uint32_t FOCUS_SECONDS = 25 * 60;
bool timerRunning = false;
uint32_t timerRemaining = FOCUS_SECONDS;
uint32_t timerLastTick = 0;
uint32_t timerLastDraw = 0;
bool timerCompletionCounted = false;

uint64_t currentUtcEpoch() {
  if (clockEpochAtSync == 0) return 0;
  return clockEpochAtSync + (millis() - clockSyncedAt) / 1000;
}

uint32_t currentLocalDayKey() {
  uint64_t utc = currentUtcEpoch();
  if (utc == 0) return 0;
  time_t localEpoch = (time_t)(utc + clockOffsetMinutes * 60L);
  struct tm parts;
  gmtime_r(&localEpoch, &parts);
  return (uint32_t)(parts.tm_year + 1900) * 10000UL + (uint32_t)(parts.tm_mon + 1) * 100UL + parts.tm_mday;
}

void refreshFocusDay() {
  uint32_t today = currentLocalDayKey();
  if (today != 0 && today != focusDayKey) {
    focusDayKey = today;
    focusTodaySessions = 0;
    saveFocusStats();
  }
}

void recordFocusSession() {
  refreshFocusDay();
  focusTotalSessions++;
  focusTotalMinutes += FOCUS_SECONDS / 60;
  focusTodaySessions++;
  saveFocusStats();
}

void timerHandleShort() {
  if (timerRemaining == 0) {
    timerRemaining = FOCUS_SECONDS;
    timerCompletionCounted = false;
  }
  timerRunning = !timerRunning;
  timerLastTick = millis();
}

void timerLoop() {
  uint32_t now = millis();
  if (timerRunning && now - timerLastTick >= 1000) {
    uint32_t ticks = (now - timerLastTick) / 1000;
    timerLastTick += ticks * 1000;
    timerRemaining = ticks >= timerRemaining ? 0 : timerRemaining - ticks;
    if (timerRemaining == 0) {
      timerRunning = false;
      if (!timerCompletionCounted) {
        timerCompletionCounted = true;
        recordFocusSession();
      }
    }
  }
  refreshFocusDay();
  if (now - timerLastDraw < 100) return;
  timerLastDraw = now;
  display.invertDisplay(timerRemaining == 0 && ((now / 300) % 2));
  display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  drawCentered(timerRemaining == 0 ? "FOCUS DONE" : (timerRunning ? "FOCUSING" : "FOCUS READY"), 2, 1);
  char timeBuffer[8]; snprintf(timeBuffer, sizeof(timeBuffer), "%02lu:%02lu", timerRemaining / 60, timerRemaining % 60);
  drawCentered(String(timeBuffer), 18, 3);
  display.drawRect(4, 48, 120, 7, SSD1306_WHITE);
  display.fillRect(5, 49, (FOCUS_SECONDS - timerRemaining) * 118 / FOCUS_SECONDS, 5, SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 57); display.print("TODAY "); display.print(focusTodaySessions);
  display.setCursor(76, 57); display.print("ALL "); display.print(focusTotalSessions);
  display.display();
}

// ---------------- Wi-Fi radar app ----------------

int wifiCount = -1;
int wifiPage = 0;
uint32_t wifiScanAt = 0;
uint32_t wifiLastDraw = 0;

void startWifiScan() {
  WiFi.scanDelete();
  WiFi.scanNetworks(true, true);
  wifiCount = -1;
  wifiScanAt = millis();
}

void wifiHandleShort() {
  if (wifiCount > 0) wifiPage = (wifiPage + 1) % min(wifiCount, 3);
  else startWifiScan();
}

void wifiLoop() {
  int complete = WiFi.scanComplete();
  if (complete >= 0) wifiCount = complete;
  if (millis() - wifiLastDraw < 200) return;
  wifiLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  display.setCursor(0, 0); display.print("WI-FI RADAR");
  display.setCursor(93, 0); display.print(WiFi.softAPgetStationNum()); display.print(" DEV");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  if (wifiCount < 0) {
    drawCentered("SCANNING...", 27, 1);
  } else if (wifiCount == 0) {
    drawCentered("NO NETWORKS", 27, 1); drawCentered("Press to rescan", 44, 1);
  } else {
    int index = min(wifiPage, wifiCount - 1);
    display.setCursor(0, 17); display.print('#'); display.print(index + 1); display.print('/'); display.print(wifiCount);
    drawCentered(WiFi.SSID(index).substring(0, 20), 30, 1);
    display.setCursor(8, 47); display.print(WiFi.RSSI(index)); display.print(" dBm");
    display.setCursor(82, 47); display.print("CH "); display.print(WiFi.channel(index));
    display.setCursor(8, 57); display.print("Press: next");
  }
  display.display();
}

// ---------------- Clock app ----------------

void syncClock(uint64_t epoch, int16_t offsetMinutes) {
  clockEpochAtSync = epoch;
  clockSyncedAt = millis();
  clockOffsetMinutes = constrain(offsetMinutes, -720, 840);
}

void clockHandleShort() { clockShowDate = !clockShowDate; }

void clockLoop() {
  if (millis() - clockLastDraw < 200) return;
  clockLastDraw = millis();
  display.invertDisplay(false);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  if (clockEpochAtSync == 0) {
    drawCentered("CLOCK", 5, 2);
    drawCentered("Open phone editor", 32, 1);
    drawCentered("to sync time", 47, 1);
    display.display();
    return;
  }
  time_t localEpoch = (time_t)(clockEpochAtSync + (millis() - clockSyncedAt) / 1000 + clockOffsetMinutes * 60L);
  struct tm parts;
  gmtime_r(&localEpoch, &parts);
  char timeBuffer[12];
  char dateBuffer[18];
  strftime(timeBuffer, sizeof(timeBuffer), "%H:%M:%S", &parts);
  strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d", &parts);
  drawCentered(clockShowDate ? dateBuffer : timeBuffer, clockShowDate ? 20 : 17, clockShowDate ? 2 : 2);
  char weekBuffer[12];
  strftime(weekBuffer, sizeof(weekBuffer), "%A", &parts);
  drawCentered(clockShowDate ? weekBuffer : dateBuffer, 44, 1);
  drawCentered("PRESS: VIEW", 56, 1);
  display.display();
}

// ---------------- Pixel pet app ----------------

uint32_t petLastDraw = 0;
uint32_t petActionUntil = 0;
uint32_t petFrame = 0;

void petHandleShort() { petActionUntil = millis() + 1200; }

void petLoop() {
  if (millis() - petLastDraw < 90) return;
  petLastDraw = millis();
  petFrame++;
  bool action = millis() < petActionUntil;
  bool blink = !action && petFrame % 47 < 3;
  int bob = action ? -((petFrame / 2) % 2) : ((petFrame / 8) % 2);
  display.invertDisplay(false);
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0); display.print("PIXEL PET");
  display.setCursor(98, 0); display.print(action ? "WOW" : "IDLE");
  int x = 43, y = 18 + bob;
  display.fillTriangle(x + 4, y + 6, x + 9, y - 1, x + 13, y + 8, SSD1306_WHITE);
  display.fillTriangle(x + 29, y + 6, x + 34, y - 1, x + 38, y + 8, SSD1306_WHITE);
  display.drawRoundRect(x, y + 5, 42, 29, 7, SSD1306_WHITE);
  if (blink) {
    display.drawLine(x + 10, y + 17, x + 15, y + 17, SSD1306_WHITE);
    display.drawLine(x + 27, y + 17, x + 32, y + 17, SSD1306_WHITE);
  } else {
    display.fillRect(x + 11, y + 15, 4, 5, SSD1306_WHITE);
    display.fillRect(x + 28, y + 15, 4, 5, SSD1306_WHITE);
  }
  display.drawPixel(x + 20, y + 23, SSD1306_WHITE);
  display.drawPixel(x + 21, y + 24, SSD1306_WHITE);
  display.drawPixel(x + 22, y + 23, SSD1306_WHITE);
  if (action) {
    display.drawLine(x + 41, y + 15, x + 49, y + 8, SSD1306_WHITE);
    display.drawLine(x + 49, y + 8, x + 52, y + 13, SSD1306_WHITE);
  }
  drawCentered(action ? "HELLO!" : "PRESS TO PLAY", 54, 1);
  display.display();
}

// ---------------- Reaction app ----------------

enum ReactionState : uint8_t { REACTION_IDLE, REACTION_WAIT, REACTION_GO, REACTION_RESULT, REACTION_EARLY };
ReactionState reactionState = REACTION_IDLE;
uint32_t reactionTargetAt = 0;
uint32_t reactionGoAt = 0;
uint32_t reactionResultMs = 0;
uint32_t reactionLastDraw = 0;

void reactionHandleShort() {
  uint32_t now = millis();
  if (reactionState == REACTION_IDLE || reactionState == REACTION_RESULT || reactionState == REACTION_EARLY) {
    reactionState = REACTION_WAIT;
    reactionTargetAt = now + random(1500, 4500);
  } else if (reactionState == REACTION_WAIT) {
    reactionState = REACTION_EARLY;
  } else if (reactionState == REACTION_GO) {
    reactionResultMs = now - reactionGoAt;
    reactionState = REACTION_RESULT;
  }
}

void reactionLoop() {
  uint32_t now = millis();
  if (reactionState == REACTION_WAIT && now >= reactionTargetAt) {
    reactionState = REACTION_GO;
    reactionGoAt = now;
  }
  if (now - reactionLastDraw < 50) return;
  reactionLastDraw = now;
  display.invertDisplay(reactionState == REACTION_GO && ((now / 120) % 2));
  display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  if (reactionState == REACTION_IDLE) {
    drawCentered("REACTION", 6, 2); drawCentered("Press to arm", 35, 1); drawCentered("Wait for GO", 50, 1);
  } else if (reactionState == REACTION_WAIT) {
    drawCentered("WAIT...", 16, 2); drawCentered("Do not press", 43, 1);
  } else if (reactionState == REACTION_GO) {
    drawCentered("GO!", 12, 3); drawCentered("PRESS NOW", 48, 1);
  } else if (reactionState == REACTION_EARLY) {
    drawCentered("TOO SOON", 10, 2); drawCentered("Press to retry", 42, 1);
  } else {
    drawCentered(String(reactionResultMs) + " ms", 12, 2);
    drawCentered(reactionResultMs < 220 ? "LIGHTNING" : (reactionResultMs < 350 ? "NICE" : "KEEP TRYING"), 38, 1);
    drawCentered("Press to retry", 53, 1);
  }
  display.display();
}

// ---------------- System app ----------------

uint8_t systemPage = 0;
uint32_t systemLastDraw = 0;

void systemHandleShort() { systemPage = (systemPage + 1) % 3; }

String memoryText(uint32_t bytes) {
  if (bytes >= 1024 * 1024) return String(bytes / (1024 * 1024)) + " MB";
  return String(bytes / 1024) + " KB";
}

void systemLoop() {
  if (millis() - systemLastDraw < 300) return;
  systemLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  display.setCursor(0, 0); display.print("SYSTEM  "); display.print(systemPage + 1); display.print("/3");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  if (systemPage == 0) {
    display.setCursor(0, 18); display.print("UP   "); display.print(elapsedText(millis() / 1000));
    display.setCursor(0, 31); display.print("HEAP "); display.print(memoryText(ESP.getFreeHeap()));
    display.setCursor(0, 44); display.print("PSRAM "); display.print(memoryText(ESP.getFreePsram()));
  } else if (systemPage == 1) {
    display.setCursor(0, 18); display.print("AP "); display.print(accessPointName);
    display.setCursor(0, 31); display.print("IP 192.168.4.1");
    display.setCursor(0, 44); display.print("CLIENTS "); display.print(WiFi.softAPgetStationNum());
  } else {
    display.setCursor(0, 18); display.print("FW v"); display.print(VERSION);
    display.setCursor(0, 31); display.print("FLASH "); display.print(memoryText(ESP.getFlashChipSize()));
    display.setCursor(0, 44); display.print("APPS "); display.print(APP_COUNT);
  }
  drawCentered("PRESS: NEXT", 56, 1);
  display.display();
}

// ---------------- Notification center ----------------

void setNotification(const String& rawTitle, const String& rawBody) {
  String title = cleanAscii(rawTitle, 20);
  String body = cleanAscii(rawBody, 96);
  notificationTitle = title.length() ? title : "NOTIFICATION";
  notificationBody = body.length() ? body : "(empty message)";
  notificationReceivedAt = millis();
  notificationPage = 0;
}

void setNotificationPayload(const String& source, String payload) {
  payload = cleanAscii(payload, 120);
  int separator = payload.indexOf('|');
  if (separator < 0) setNotification(source, payload);
  else setNotification(payload.substring(0, separator), payload.substring(separator + 1));
}

void drawWrappedText(const String& text, int16_t y, uint8_t maxLines) {
  display.setTextSize(1);
  int start = 0;
  for (uint8_t line = 0; line < maxLines && start < (int)text.length(); line++) {
    int length = min(21, (int)text.length() - start);
    if (start + length < (int)text.length()) {
      int split = text.lastIndexOf(' ', start + length);
      if (split > start) length = split - start;
    }
    display.setCursor(0, y + line * 10);
    display.print(text.substring(start, start + length));
    start += length;
    while (start < (int)text.length() && text[start] == ' ') start++;
  }
}

class HubBleServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { bleConnected = true; }
  void onDisconnect(BLEServer*) override {
    bleConnected = false;
    bleRestartAdvertising = true;
  }
};

class NotificationRxCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* characteristic) override {
    String value = characteristic->getValue();
    if (value.length() == 0) return;
    if (value.length() > 128) value.remove(128);
    portENTER_CRITICAL(&bleMux);
    value.toCharArray(blePending, sizeof(blePending));
    blePendingReady = true;
    portEXIT_CRITICAL(&bleMux);
  }
};

void setupBleNotifications() {
  BLEDevice::init(accessPointName.c_str());
  BLEServer* bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new HubBleServerCallbacks());
  BLEService* service = bleServer->createService("6E400001-B5A3-F393-E0A9-E50E24DCCA9E");
  BLECharacteristic* tx = service->createCharacteristic(
    "6E400003-B5A3-F393-E0A9-E50E24DCCA9E", BLECharacteristic::PROPERTY_NOTIFY
  );
  tx->addDescriptor(new BLE2902());
  BLECharacteristic* rx = service->createCharacteristic(
    "6E400002-B5A3-F393-E0A9-E50E24DCCA9E",
    BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
  );
  rx->setCallbacks(new NotificationRxCallbacks());
  service->start();
  BLEAdvertising* advertising = bleServer->getAdvertising();
  advertising->addServiceUUID(service->getUUID());
  advertising->setScanResponse(true);
  advertising->start();
}

void maintainBleNotifications() {
  if (blePendingReady) {
    char pending[sizeof(blePending)];
    portENTER_CRITICAL(&bleMux);
    strncpy(pending, blePending, sizeof(pending));
    pending[sizeof(pending) - 1] = 0;
    blePendingReady = false;
    portEXIT_CRITICAL(&bleMux);
    setNotificationPayload("BLE", String(pending));
  }
  if (bleRestartAdvertising) {
    bleRestartAdvertising = false;
    BLEDevice::startAdvertising();
  }
}

void notificationHandleShort() { notificationPage = (notificationPage + 1) % 2; }

void notificationLoop() {
  if (millis() - notificationLastDraw < 150) return;
  notificationLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  display.setCursor(0, 0); display.print("NOTIFY "); display.print(bleConnected ? "BLE ONLINE" : "BLE WAIT");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  if (notificationReceivedAt == 0) {
    drawCentered("NO MESSAGES", 24, 1);
    drawCentered("NUS: title|message", 42, 1);
  } else if (notificationPage == 0) {
    drawCentered(notificationTitle, 18, notificationTitle.length() <= 10 ? 2 : 1);
    drawWrappedText(notificationBody, 39, 2);
  } else {
    drawWrappedText(notificationBody, 17, 4);
  }
  display.display();
}

// ---------------- Shortcut app ----------------

const char* SHORTCUT_NAMES[] = {"COPY", "PASTE", "SAVE", "UNDO"};
const char SHORTCUT_KEYS[] = {'c', 'v', 's', 'z'};

void shortcutHandleShort() {
  shortcutIndex = (shortcutIndex + 1) % 4;
  shortcutFeedbackUntil = 0;
}

void sendShortcut() {
  String frame = String("HK1|") + SHORTCUT_NAMES[shortcutIndex];
  if (frame == "HK1|COPY" || frame == "HK1|PASTE" || frame == "HK1|SAVE" || frame == "HK1|UNDO") {
    Serial.println(frame);
  }
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE == 0
  Keyboard.press(KEY_LEFT_CTRL);
  Keyboard.press(SHORTCUT_KEYS[shortcutIndex]);
  delay(12);
  Keyboard.releaseAll();
#endif
  shortcutFeedbackUntil = millis() + 650;
}

void shortcutHandleLong() {
  sendShortcut();
}

void shortcutLoop() {
  if (millis() - shortcutLastDraw < 100) return;
  shortcutLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  drawCentered(millis() < shortcutFeedbackUntil ? "SENT" : "SHORTCUT", 3, 1);
  drawCentered(SHORTCUT_NAMES[shortcutIndex], 18, 2);
  drawCentered("PRESS: NEXT", 44, 1);
  drawCentered("HOLD: SEND", 55, 1);
  display.display();
}

// ---------------- QR code app ----------------

void drawQrToOled(esp_qrcode_handle_t code) {
  int size = esp_qrcode_get_size(code);
  int scale = size <= 25 ? 2 : 1;
  int startX = (SCREEN_WIDTH - size * scale) / 2;
  int startY = (SCREEN_HEIGHT - size * scale) / 2;
  display.invertDisplay(false); display.clearDisplay();
  display.fillRect(startX - 3, startY - 3, size * scale + 6, size * scale + 6, SSD1306_WHITE);
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      if (esp_qrcode_get_module(code, x, y)) {
        display.fillRect(startX + x * scale, startY + y * scale, scale, scale, SSD1306_BLACK);
      }
    }
  }
  display.display();
}

void qrLoop() {
  static uint32_t lastDraw = 0;
  if (millis() - lastDraw < 1000) return;
  lastDraw = millis();
  esp_qrcode_config_t config = {
    .display_func = drawQrToOled,
    .max_qrcode_version = 2,
    .qrcode_ecc_level = ESP_QRCODE_ECC_LOW,
  };
  esp_qrcode_generate(&config, qrText.c_str());
}

// ---------------- Calendar app ----------------

bool localTimeParts(uint64_t utcEpoch, struct tm& parts) {
  if (utcEpoch == 0) utcEpoch = currentUtcEpoch();
  if (utcEpoch == 0) return false;
  time_t localEpoch = (time_t)(utcEpoch + clockOffsetMinutes * 60L);
  gmtime_r(&localEpoch, &parts);
  return true;
}

uint8_t daysInMonth(int year, int month) {
  static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && (year % 400 == 0 || (year % 4 == 0 && year % 100 != 0))) return 29;
  return days[month - 1];
}

uint8_t weekdayOfDate(int year, int month, int day) {
  static const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (month < 3) year--;
  return (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day) % 7;
}

void calendarHandleShort() { calendarPage = (calendarPage + 1) % 2; }

void drawMonthCalendar(const struct tm& parts) {
  static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  int year = parts.tm_year + 1900;
  int month = parts.tm_mon + 1;
  display.setTextSize(1);
  display.setCursor(0, 0); display.print(months[parts.tm_mon]); display.print(' '); display.print(year);
  display.setCursor(82, 0); display.print("EVENT >");
  const char* days = "SMTWTFS";
  for (int column = 0; column < 7; column++) {
    display.setCursor(column * 18 + 6, 11); display.print(days[column]);
  }
  uint8_t first = weekdayOfDate(year, month, 1);
  uint8_t count = daysInMonth(year, month);
  for (uint8_t day = 1; day <= count; day++) {
    uint8_t cell = first + day - 1;
    uint8_t column = cell % 7;
    uint8_t row = cell / 7;
    int x = column * 18 + (day < 10 ? 6 : 3);
    int y = 21 + row * 8;
    if (day == parts.tm_mday) display.drawRect(column * 18 + 1, y - 1, 16, 8, SSD1306_WHITE);
    display.setCursor(x, y); display.print(day);
  }
}

void drawCalendarEvent() {
  display.setTextSize(1);
  display.setCursor(0, 0); display.print("NEXT EVENT");
  display.setCursor(91, 0); display.print("MONTH >");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  if (calendarEpoch == 0) {
    drawCentered("NO EVENT", 25, 1); drawCentered("Set in phone editor", 43, 1); return;
  }
  drawCentered(calendarTitle, 16, calendarTitle.length() <= 10 ? 2 : 1);
  struct tm eventParts;
  if (localTimeParts(calendarEpoch, eventParts)) {
    char date[20];
    strftime(date, sizeof(date), "%m-%d %H:%M", &eventParts);
    drawCentered(date, 38, 1);
  }
  int64_t remaining = (int64_t)calendarEpoch - (int64_t)currentUtcEpoch();
  String status;
  if (remaining < -3600) status = "EVENT PASSED";
  else if (remaining <= 0) status = "HAPPENING NOW";
  else if (remaining < 3600) status = "IN " + String((long)(remaining / 60)) + " MIN";
  else if (remaining < 86400) status = "IN " + String((long)(remaining / 3600)) + " HOURS";
  else status = "IN " + String((long)(remaining / 86400)) + " DAYS";
  drawCentered(status, 53, 1);
}

void calendarLoop() {
  if (millis() - calendarLastDraw < 500) return;
  calendarLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  struct tm nowParts;
  if (!localTimeParts(0, nowParts)) {
    drawCentered("CALENDAR", 8, 2); drawCentered("Open phone editor", 35, 1); drawCentered("to sync time", 49, 1);
  } else if (calendarPage == 0) drawMonthCalendar(nowParts);
  else drawCalendarEvent();
  display.display();
}

// ---------------- Station Wi-Fi and MQTT/Home Assistant ----------------

void beginStationConnection() {
  if (staSsid.length() == 0) return;
  staLastAttempt = millis();
  WiFi.begin(staSsid.c_str(), staPassword.length() ? staPassword.c_str() : nullptr);
}

void maintainStation() {
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !staWasConnected) {
    staWasConnected = true;
    configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
    weatherLastFetch = 0;
    monitorLastCheck = 0;
    mqttLastAttempt = 0;
  } else if (!connected && staWasConnected) {
    staWasConnected = false;
    mqttClient.disconnect();
    mqttDiscoveryPublished = false;
  }
  if (!connected && staSsid.length() && (staLastAttempt == 0 || millis() - staLastAttempt >= 15000)) {
    beginStationConnection();
  }
  static uint32_t lastTimeCheck = 0;
  if (connected && millis() - lastTimeCheck >= 10000) {
    lastTimeCheck = millis();
    time_t networkTime = time(nullptr);
    if (networkTime >= 1577836800 && (clockEpochAtSync == 0 || millis() - clockSyncedAt > 3600000)) {
      syncClock((uint64_t)networkTime, clockOffsetMinutes);
    }
  }
}

String mqttTopic(const String& suffix) {
  return mqttBaseTopic + "/" + suffix;
}

void publishDiscoverySensor(const String& key, const String& name, const String& unit) {
  String topic = "homeassistant/sensor/" + deviceId + "/" + key + "/config";
  String payload = "{\"name\":\"" + name + "\",\"uniq_id\":\"" + deviceId + "_" + key
    + "\",\"stat_t\":\"" + mqttTopic(key) + "\",\"avty_t\":\"" + mqttTopic("availability")
    + "\",\"pl_avail\":\"online\",\"pl_not_avail\":\"offline\"";
  if (unit.length()) payload += ",\"unit_of_meas\":\"" + unit + "\"";
  payload += ",\"dev\":{\"ids\":[\"" + deviceId + "\"],\"name\":\"OLED Hub " + deviceId
    + "\",\"mf\":\"DIY\",\"mdl\":\"ESP32-S3 OLED Hub\",\"sw\":\"" + String(VERSION) + "\"}}";
  mqttClient.publish(topic.c_str(), payload.c_str(), true);
}

void publishHomeAssistantDiscovery() {
  publishDiscoverySensor("uptime", "OLED Hub Uptime", "s");
  publishDiscoverySensor("rssi", "OLED Hub WiFi RSSI", "dBm");
  publishDiscoverySensor("focus_sessions", "OLED Hub Focus Sessions", "sessions");
  publishDiscoverySensor("focus_minutes", "OLED Hub Focus Minutes", "min");
  mqttDiscoveryPublished = true;
}

void publishMqttState() {
  mqttClient.publish(mqttTopic("uptime").c_str(), String(millis() / 1000).c_str(), true);
  mqttClient.publish(mqttTopic("rssi").c_str(), String(WiFi.RSSI()).c_str(), true);
  mqttClient.publish(mqttTopic("focus_sessions").c_str(), String(focusTotalSessions).c_str(), true);
  mqttClient.publish(mqttTopic("focus_minutes").c_str(), String(focusTotalMinutes).c_str(), true);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String expected = mqttTopic("notification/set");
  if (String(topic) != expected || length == 0) return;
  String message;
  message.reserve(min(length, 120U));
  for (unsigned int i = 0; i < length && i < 120; i++) {
    if (payload[i] >= 32 && payload[i] <= 126) message += (char)payload[i];
  }
  setNotificationPayload("HOME ASSIST", message);
}

void maintainMqtt() {
  if (!mqttEnabled || WiFi.status() != WL_CONNECTED || !validHost(mqttHost) || !validTopic(mqttBaseTopic)) {
    if (mqttClient.connected()) mqttClient.disconnect();
    return;
  }
  if (!mqttClient.connected()) {
    if (mqttLastAttempt != 0 && millis() - mqttLastAttempt < 10000) return;
    mqttLastAttempt = millis();
    mqttClient.setServer(mqttHost.c_str(), mqttPort);
    String clientId = "oled-hub-" + deviceId;
    String availability = mqttTopic("availability");
    const char* user = mqttUser.length() ? mqttUser.c_str() : nullptr;
    const char* password = mqttPassword.length() ? mqttPassword.c_str() : nullptr;
    if (mqttClient.connect(clientId.c_str(), user, password, availability.c_str(), 0, true, "offline")) {
      mqttClient.publish(availability.c_str(), "online", true);
      mqttClient.subscribe(mqttTopic("notification/set").c_str());
      mqttDiscoveryPublished = false;
      mqttLastPublish = 0;
    }
    return;
  }
  mqttClient.loop();
  if (!mqttDiscoveryPublished) publishHomeAssistantDiscovery();
  if (mqttLastPublish == 0 || millis() - mqttLastPublish >= 30000) {
    mqttLastPublish = millis();
    publishMqttState();
  }
}

void homeHandleShort() {
  if (WiFi.status() != WL_CONNECTED) {
    staLastAttempt = 0;
    beginStationConnection();
  } else if (mqttEnabled && !mqttClient.connected()) mqttLastAttempt = 0;
}

void homeLoop() {
  static uint32_t lastDraw = 0;
  if (millis() - lastDraw < 300) return;
  lastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  display.setCursor(0, 0); display.print("HOME INTEGRATION");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  display.setCursor(0, 17); display.print("WIFI ");
  if (WiFi.status() == WL_CONNECTED) {
    display.print("OK "); display.print(WiFi.RSSI()); display.print("dBm");
    display.setCursor(0, 29); display.print(WiFi.localIP());
  } else {
    display.print(staSsid.length() ? "CONNECTING" : "NOT SET");
  }
  display.setCursor(0, 41); display.print("MQTT ");
  display.print(!mqttEnabled ? "OFF" : (mqttClient.connected() ? "ONLINE" : "OFFLINE"));
  display.setCursor(0, 53); display.print("PRESS: RETRY");
  display.display();
}

// ---------------- Weather app ----------------

bool parseJsonNumber(const String& json, const String& key, int startAt, float& result) {
  int position = json.indexOf(String("\"") + key + "\":", startAt);
  if (position < 0) return false;
  position += key.length() + 3;
  char* end = nullptr;
  result = strtof(json.c_str() + position, &end);
  return end != json.c_str() + position;
}

void fetchWeather() {
  weatherLastFetch = millis();
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(weatherLatitude, 4)
    + "&longitude=" + String(weatherLongitude, 4) + "&current=temperature_2m,weather_code";
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(2000);
  http.setTimeout(2000);
  if (!http.begin(client, url)) { weatherFresh = false; return; }
  int status = http.GET();
  if (status == 200) {
    String payload = http.getString();
    int current = payload.indexOf("\"current\":");
    float temperature = 0, code = -1;
    if (current >= 0 && parseJsonNumber(payload, "temperature_2m", current, temperature)
        && parseJsonNumber(payload, "weather_code", current, code)) {
      weatherTemperature = temperature;
      weatherCode = (int)code;
      weatherFresh = true;
    } else weatherFresh = false;
  } else weatherFresh = false;
  http.end();
}

String weatherDescription(int code) {
  if (code == 0) return "CLEAR";
  if (code <= 3) return "CLOUDY";
  if (code == 45 || code == 48) return "FOG";
  if (code >= 51 && code <= 67) return "RAIN";
  if (code >= 71 && code <= 77) return "SNOW";
  if (code >= 80 && code <= 82) return "SHOWERS";
  if (code >= 95) return "STORM";
  return "UNKNOWN";
}

void maintainWeather() {
  if (!weatherEnabled || WiFi.status() != WL_CONNECTED) return;
  if (weatherLastFetch == 0 || millis() - weatherLastFetch >= 600000) fetchWeather();
}

void weatherHandleShort() { weatherLastFetch = 0; }

void weatherLoop() {
  if (millis() - weatherLastDraw < 300) return;
  weatherLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  drawCentered("WEATHER", 0, 1);
  if (!weatherEnabled) {
    drawCentered("DISABLED", 21, 2); drawCentered("Open phone editor", 47, 1);
  } else if (WiFi.status() != WL_CONNECTED) {
    drawCentered("WIFI OFFLINE", 22, 1); drawCentered("Press to retry", 43, 1);
  } else if (!weatherFresh) {
    drawCentered("FETCHING...", 22, 1); drawCentered("Press to retry", 43, 1);
  } else {
    drawCentered(String(weatherTemperature, 1) + " C", 16, 3);
    drawCentered(weatherDescription(weatherCode), 47, 1);
    drawCentered("PRESS: REFRESH", 57, 1);
  }
  display.display();
}

// ---------------- Server monitor app ----------------

int runHttpProbe() {
  HTTPClient http;
  http.setConnectTimeout(2000);
  http.setTimeout(2000);
  int result = -1;
  if (monitorUrl.startsWith("https://")) {
    WiFiClientSecure secure;
    secure.setInsecure();
    if (http.begin(secure, monitorUrl)) {
      result = http.GET();
      http.end();
    }
  } else {
    WiFiClient client;
    if (http.begin(client, monitorUrl)) {
      result = http.GET();
      http.end();
    }
  }
  return result;
}

void checkServer() {
  monitorLastCheck = millis();
  uint32_t started = millis();
  int status = runHttpProbe();
  monitorLatencyMs = millis() - started;
  monitorStatusCode = status;
  if (status >= 200 && status < 400) monitorSuccessCount++;
  else monitorFailureCount++;
}

void maintainServerMonitor() {
  if (!monitorEnabled || WiFi.status() != WL_CONNECTED || !validMonitorUrl(monitorUrl)) return;
  if (monitorLastCheck == 0 || millis() - monitorLastCheck >= 60000) checkServer();
}

void serverHandleShort() { monitorLastCheck = 0; }

void serverLoop() {
  if (millis() - monitorLastDraw < 300) return;
  monitorLastDraw = millis();
  display.invertDisplay(false); display.clearDisplay(); display.setTextColor(SSD1306_WHITE); display.setTextSize(1);
  display.setCursor(0, 0); display.print("SERVER MONITOR");
  display.drawLine(0, 11, 127, 11, SSD1306_WHITE);
  if (!monitorEnabled) {
    drawCentered("DISABLED", 23, 2); drawCentered("Open phone editor", 49, 1);
  } else if (WiFi.status() != WL_CONNECTED) {
    drawCentered("WIFI OFFLINE", 23, 1); drawCentered("Press to retry", 45, 1);
  } else if (monitorLastCheck == 0) {
    drawCentered("CHECKING...", 25, 1);
  } else {
    bool up = monitorStatusCode >= 200 && monitorStatusCode < 400;
    drawCentered(up ? "ONLINE" : "OFFLINE", 16, 2);
    display.setCursor(0, 39); display.print("HTTP "); display.print(monitorStatusCode);
    display.setCursor(76, 39); display.print(monitorLatencyMs); display.print("ms");
    display.setCursor(0, 51); display.print("OK "); display.print(monitorSuccessCount);
    display.setCursor(76, 51); display.print("ERR "); display.print(monitorFailureCount);
  }
  display.display();
}

void enterSelectedApp() {
  ensureSelection();
  if (selectedIndex < 0) return;
  runningIndex = selectedIndex;
  display.invertDisplay(false);
  if (apps[runningIndex].id == "wifi") startWifiScan();
  if (apps[runningIndex].id == "dino") dinoState = DINO_START;
  if (apps[runningIndex].id == "reaction") reactionState = REACTION_IDLE;
  if (apps[runningIndex].id == "weather" && weatherEnabled) weatherLastFetch = 0;
  if (apps[runningIndex].id == "server" && monitorEnabled) monitorLastCheck = 0;
}

void leaveApp() {
  display.invertDisplay(false);
  runningIndex = -1;
  menuDirty = true;
}

void handleAppShort() {
  if (runningIndex < 0) return;
  String id = apps[runningIndex].id;
  if (id == "dino") dinoHandleShort();
  else if (id == "timer") timerHandleShort();
  else if (id == "home") homeHandleShort();
  else if (id == "notify") notificationHandleShort();
  else if (id == "shortcut") shortcutHandleShort();
  else if (id == "calendar") calendarHandleShort();
  else if (id == "weather") weatherHandleShort();
  else if (id == "server") serverHandleShort();
  else if (id == "wifi") wifiHandleShort();
  else if (id == "clock") clockHandleShort();
  else if (id == "pet") petHandleShort();
  else if (id == "reaction") reactionHandleShort();
  else if (id == "system") systemHandleShort();
}

void runCurrentApp() {
  if (runningIndex < 0) return;
  String id = apps[runningIndex].id;
  if (id == "dino") dinoLoop();
  else if (id == "codex") codexLoop();
  else if (id == "timer") timerLoop();
  else if (id == "home") homeLoop();
  else if (id == "notify") notificationLoop();
  else if (id == "shortcut") shortcutLoop();
  else if (id == "qr") qrLoop();
  else if (id == "calendar") calendarLoop();
  else if (id == "weather") weatherLoop();
  else if (id == "server") serverLoop();
  else if (id == "wifi") wifiLoop();
  else if (id == "clock") clockLoop();
  else if (id == "pet") petLoop();
  else if (id == "reaction") reactionLoop();
  else if (id == "system") systemLoop();
}

// ---------------- Mobile editor ----------------

String jsonEscape(const String& source) {
  String result;
  for (size_t i = 0; i < source.length(); i++) {
    char c = source[i];
    if (c == '"' || c == '\\') { result += '\\'; result += c; }
    else if (c == '\n') result += "\\n";
    else if (c == '\r') result += "\\r";
    else if (c == '\t') result += "\\t";
    else if ((uint8_t)c >= 32) result += c;
  }
  return result;
}

bool wifiSecretStored() { return staPassword.length() > 0; }
bool mqttSecretStored() { return mqttPassword.length() > 0; }

bool requestFromManagementAp() {
  return server.client().localIP() == WiFi.softAPIP();
}

bool allowManagementRead() {
  if (requestFromManagementAp()) return true;
  server.send(403, "application/json", "{\"error\":\"ap only\"}");
  return false;
}

void sendSettings() {
  if (!allowManagementRead()) return;
  bool wifiSecret = wifiSecretStored();
  bool mqttSecret = mqttSecretStored();
  String json = "{\"version\":\"" + String(VERSION) + "\",\"wifi_ssid\":\"" + jsonEscape(staSsid)
    + "\",\"has_wifi_password\":" + String(wifiSecret ? "true" : "false")
    + ",\"wifi_connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false")
    + ",\"wifi_ip\":\"" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "") + "\""
    + ",\"mqtt_enabled\":" + String(mqttEnabled ? "true" : "false")
    + ",\"mqtt_host\":\"" + jsonEscape(mqttHost) + "\",\"mqtt_port\":" + String(mqttPort)
    + ",\"mqtt_user\":\"" + jsonEscape(mqttUser) + "\",\"mqtt_topic\":\"" + jsonEscape(mqttBaseTopic)
    + "\",\"has_mqtt_password\":" + String(mqttSecret ? "true" : "false")
    + ",\"mqtt_connected\":" + String(mqttClient.connected() ? "true" : "false")
    + ",\"weather_enabled\":" + String(weatherEnabled ? "true" : "false")
    + ",\"weather_lat\":" + String(weatherLatitude, 5) + ",\"weather_lon\":" + String(weatherLongitude, 5)
    + ",\"qr_text\":\"" + jsonEscape(qrText) + "\",\"calendar_title\":\"" + jsonEscape(calendarTitle)
    + "\",\"calendar_epoch\":" + String((unsigned long long)calendarEpoch)
    + ",\"monitor_enabled\":" + String(monitorEnabled ? "true" : "false")
    + ",\"monitor_url\":\"" + jsonEscape(monitorUrl) + "\",\"focus_sessions\":" + String(focusTotalSessions)
    + ",\"focus_minutes\":" + String(focusTotalMinutes) + ",\"focus_today\":" + String(focusTodaySessions) + "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}

bool parseBoundedFloatArg(const char* name, float minimum, float maximum, float& output) {
  if (!server.hasArg(name)) return false;
  String value = server.arg(name);
  char* end = nullptr;
  output = strtof(value.c_str(), &end);
  return end != value.c_str() && *end == 0 && isfinite(output) && output >= minimum && output <= maximum;
}

bool mutationAllowed() {
  if (requestFromManagementAp() && server.header("X-OLED-Hub") == "1") return true;
  server.send(403, "application/json", "{\"error\":\"forbidden\"}");
  return false;
}

void drawOtaStatus(const String& title, const String& detail) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  drawCentered(title, 7, title.length() <= 10 ? 2 : 1);
  drawCentered(detail, 34, 1);
  drawCentered("Keep power on", 52, 1);
  display.display();
}

String otaJson() {
  size_t freeSketch = ESP.getFreeSketchSpace();
  String json = "{\"version\":\"" + String(VERSION)
    + "\",\"state\":\"" + jsonEscape(otaStatus)
    + "\",\"active\":" + String(otaUploadActive ? "true" : "false")
    + ",\"ok\":" + String(otaUploadOk ? "true" : "false")
    + ",\"written\":" + String(otaWrittenBytes)
    + ",\"expected\":" + String(otaExpectedBytes)
    + ",\"free_sketch\":" + String((uint32_t)freeSketch)
    + ",\"sketch_size\":" + String((uint32_t)ESP.getSketchSize())
    + ",\"chip\":\"" + jsonEscape(String(ESP.getChipModel())) + "\"}";
  return json;
}

void sendOtaStatus() {
  if (!allowManagementRead()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", otaJson());
}

bool otaUploadAllowed() {
  return requestFromManagementAp() && server.header("X-OLED-Hub") == "1";
}

void failOtaUpload(const String& message) {
  otaUploadActive = false;
  otaUploadOk = false;
  otaStatus = message.length() ? message : "upload failed";
  if (Update.isRunning()) Update.abort();
  drawOtaStatus("OTA FAILED", otaStatus.substring(0, 18));
}

void handleOtaUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    otaUploadActive = false;
    otaUploadOk = false;
    otaWrittenBytes = 0;
    otaExpectedBytes = 0;
    otaRebootAt = 0;
    otaStatus = "starting";
    if (!otaUploadAllowed()) {
      otaStatus = "forbidden";
      return;
    }
    String filename = upload.filename;
    filename.toLowerCase();
    if (!filename.endsWith(".bin")) {
      otaStatus = "firmware must be .bin";
      return;
    }
    size_t sketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(sketchSpace, U_FLASH)) {
      failOtaUpload(Update.errorString());
      return;
    }
    otaUploadActive = true;
    otaStatus = "writing";
    drawOtaStatus("OTA UPDATE", "Starting upload");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaUploadActive) return;
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      failOtaUpload(Update.errorString());
      return;
    }
    otaWrittenBytes += upload.currentSize;
    drawOtaStatus("OTA UPDATE", String(otaWrittenBytes / 1024) + " KB written");
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!otaUploadActive) return;
    otaExpectedBytes = otaWrittenBytes;
    if (Update.end(true) && Update.isFinished()) {
      otaUploadActive = false;
      otaUploadOk = true;
      otaStatus = "complete";
      otaRebootAt = millis() + OTA_REBOOT_DELAY_MS;
      drawOtaStatus("OTA DONE", "Rebooting...");
    } else {
      failOtaUpload(Update.errorString());
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    failOtaUpload("upload aborted");
  }
}

void finishOtaUpload() {
  if (!otaUploadAllowed()) {
    server.send(403, "application/json", "{\"ok\":false,\"error\":\"forbidden\"}");
    return;
  }
  if (otaUploadOk) {
    server.send(200, "application/json; charset=utf-8", otaJson());
    return;
  }
  server.send(400, "application/json; charset=utf-8", otaJson());
}

void updateSettings() {
  if (!mutationAllowed()) return;
  const char* required[] = {
    "wifi_ssid", "mqtt_enabled", "mqtt_host", "mqtt_port", "mqtt_user", "mqtt_topic",
    "weather_enabled", "weather_lat", "weather_lon", "qr_text", "calendar_title",
    "calendar_epoch", "monitor_enabled", "monitor_url"
  };
  for (const char* field : required) {
    if (!server.hasArg(field)) { server.send(400, "application/json", "{\"error\":\"missing fields\"}"); return; }
  }

  String newSsid = cleanNetworkName(server.arg("wifi_ssid"), 32);
  if (server.arg("wifi_ssid").length() > 32 || (server.arg("wifi_ssid").length() && newSsid.length() == 0)) {
    server.send(400, "application/json", "{\"error\":\"invalid wifi ssid\"}"); return;
  }
  String newWifiPassword = server.hasArg("wifi_password") ? server.arg("wifi_password") : "";
  if (newWifiPassword.length() > 0 && (newWifiPassword.length() < 8 || newWifiPassword.length() > 63)) {
    server.send(400, "application/json", "{\"error\":\"invalid wifi password\"}"); return;
  }

  bool newMqttEnabled = server.arg("mqtt_enabled") == "1";
  String newMqttHost = cleanAscii(server.arg("mqtt_host"), 63);
  long newMqttPort = server.arg("mqtt_port").toInt();
  String newMqttUser = cleanAscii(server.arg("mqtt_user"), 32);
  String newMqttTopic = cleanAscii(server.arg("mqtt_topic"), 48);
  String newMqttPassword = server.hasArg("mqtt_password") ? server.arg("mqtt_password") : "";
  if (newMqttPort < 1 || newMqttPort > 65535 || newMqttPassword.length() > 64
      || (newMqttEnabled && (!validHost(newMqttHost) || !validTopic(newMqttTopic)))) {
    server.send(400, "application/json", "{\"error\":\"invalid mqtt settings\"}"); return;
  }

  float newLatitude = 0, newLongitude = 0;
  if (!parseBoundedFloatArg("weather_lat", -90.0f, 90.0f, newLatitude)
      || !parseBoundedFloatArg("weather_lon", -180.0f, 180.0f, newLongitude)) {
    server.send(400, "application/json", "{\"error\":\"invalid coordinates\"}"); return;
  }
  bool newWeatherEnabled = server.arg("weather_enabled") == "1";

  String newQrText = cleanAscii(server.arg("qr_text"), MAX_QR_TEXT);
  if (newQrText.length() == 0 || newQrText != server.arg("qr_text")) {
    server.send(400, "application/json", "{\"error\":\"invalid qr text\"}"); return;
  }
  String newCalendarTitle = cleanAscii(server.arg("calendar_title"), 20);
  uint64_t newCalendarEpoch = strtoull(server.arg("calendar_epoch").c_str(), nullptr, 10);
  if (newCalendarTitle.length() == 0 || (newCalendarEpoch != 0
      && (newCalendarEpoch < 1577836800ULL || newCalendarEpoch > 4102444800ULL))) {
    server.send(400, "application/json", "{\"error\":\"invalid calendar event\"}"); return;
  }

  bool newMonitorEnabled = server.arg("monitor_enabled") == "1";
  String newMonitorUrl = cleanAscii(server.arg("monitor_url"), MAX_MONITOR_URL);
  if (newMonitorEnabled && !validMonitorUrl(newMonitorUrl)) {
    server.send(400, "application/json", "{\"error\":\"invalid monitor url\"}"); return;
  }

  bool networkChanged = newSsid != staSsid || newWifiPassword.length() || server.arg("clear_wifi_password") == "1";
  staSsid = newSsid;
  if (staSsid.length() == 0 || server.arg("clear_wifi_password") == "1") staPassword = "";
  else if (newWifiPassword.length()) staPassword = newWifiPassword;
  mqttEnabled = newMqttEnabled;
  mqttHost = newMqttHost;
  mqttPort = (uint16_t)newMqttPort;
  mqttUser = newMqttUser;
  mqttBaseTopic = newMqttTopic;
  if (server.arg("clear_mqtt_password") == "1") mqttPassword = "";
  else if (newMqttPassword.length()) mqttPassword = newMqttPassword;
  weatherEnabled = newWeatherEnabled;
  weatherLatitude = newLatitude;
  weatherLongitude = newLongitude;
  qrText = newQrText;
  calendarTitle = newCalendarTitle;
  calendarEpoch = newCalendarEpoch;
  monitorEnabled = newMonitorEnabled;
  monitorUrl = newMonitorUrl;
  saveSettings();

  weatherLastFetch = 0;
  monitorLastCheck = 0;
  mqttClient.disconnect();
  mqttLastAttempt = 0;
  mqttDiscoveryPublished = false;
  if (networkChanged) {
    WiFi.disconnect(false, false);
    staLastAttempt = 0;
    beginStationConnection();
  }
  sendSettings();
}

void updateNotification() {
  if (!mutationAllowed()) return;
  if (!server.hasArg("title") || !server.hasArg("message")) {
    server.send(400, "application/json", "{\"error\":\"missing fields\"}"); return;
  }
  String title = cleanAscii(server.arg("title"), 20);
  String message = cleanAscii(server.arg("message"), 96);
  if (title.length() == 0 || message.length() == 0) {
    server.send(400, "application/json", "{\"error\":\"invalid notification\"}"); return;
  }
  setNotification(title, message);
  server.send(200, "application/json", "{\"ok\":true}");
}

void resetFocusStats() {
  if (!mutationAllowed()) return;
  focusTotalSessions = 0;
  focusTotalMinutes = 0;
  focusTodaySessions = 0;
  focusDayKey = currentLocalDayKey();
  saveFocusStats();
  server.send(200, "application/json", "{\"ok\":true}");
}

void sendConfig() {
  if (!allowManagementRead()) return;
  String json = "{\"version\":\"" + String(VERSION) + "\",\"title\":\"" + jsonEscape(hubTitle) + "\",\"theme\":\"" + menuTheme + "\",\"apps\":[";
  for (int i = 0; i < APP_COUNT; i++) {
    if (i) json += ',';
    json += "{\"id\":\"" + apps[i].id + "\",\"name\":\"" + jsonEscape(apps[i].label) + "\",\"enabled\":" + String(apps[i].enabled ? "true" : "false") + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}

void updateConfig() {
  if (!mutationAllowed()) return;
  if (!server.hasArg("title") || !server.hasArg("theme") || !server.hasArg("order") || !server.hasArg("enabled")) {
    server.send(400, "application/json", "{\"error\":\"missing fields\"}");
    return;
  }
  String newTitle = cleanLabel(server.arg("title"), 12);
  String newTheme = server.arg("theme") == "solid" ? "solid" : "outline";
  String newOrder = server.arg("order");
  if (!applyOrder(newOrder)) {
    server.send(400, "application/json", "{\"error\":\"invalid order\"}");
    return;
  }
  hubTitle = newTitle.length() ? newTitle : "OLED HUB";
  menuTheme = newTheme;
  String enabled = server.arg("enabled");
  for (int i = 0; i < APP_COUNT; i++) {
    apps[i].enabled = csvContains(enabled, apps[i].id);
    String argName = "label_" + apps[i].id;
    String label = server.hasArg(argName) ? cleanLabel(server.arg(argName), 10) : apps[i].label;
    apps[i].label = label.length() ? label : apps[i].id;
  }
  selectedIndex = firstEnabled();
  if (runningIndex >= 0) leaveApp();
  saveConfig();
  menuDirty = true;
  sendConfig();
}

void updateTime() {
  if (!mutationAllowed()) return;
  if (!server.hasArg("epoch") || !server.hasArg("offset")) {
    server.send(400, "application/json", "{\"error\":\"missing fields\"}");
    return;
  }
  uint64_t epoch = strtoull(server.arg("epoch").c_str(), nullptr, 10);
  long offset = server.arg("offset").toInt();
  if (epoch < 1577836800ULL || epoch > 4102444800ULL || offset < -720 || offset > 840) {
    server.send(400, "application/json", "{\"error\":\"invalid time\"}");
    return;
  }
  syncClock(epoch, (int16_t)offset);
  server.send(200, "application/json", "{\"ok\":true}");
}

void setupWebServer() {
  const char* trackedHeaders[] = {"X-OLED-Hub"};
  server.collectHeaders(trackedHeaders, 1);
  server.on("/", HTTP_GET, []() {
    if (!allowManagementRead()) return;
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", HUB_WEB_UI);
  });
  server.on("/api/config", HTTP_GET, sendConfig);
  server.on("/api/config", HTTP_POST, updateConfig);
  server.on("/api/settings", HTTP_GET, sendSettings);
  server.on("/api/settings", HTTP_POST, updateSettings);
  server.on("/api/notification", HTTP_POST, updateNotification);
  server.on("/api/focus/reset", HTTP_POST, resetFocusStats);
  server.on("/api/time", HTTP_POST, updateTime);
  server.on("/api/ota/status", HTTP_GET, sendOtaStatus);
  server.on("/api/ota", HTTP_POST, finishOtaUpload, handleOtaUpload);
  server.on("/generate_204", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.on("/gen_204", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.on("/hotspot-detect.html", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.on("/connecttest.txt", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.on("/ncsi.txt", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.on("/fwlink", HTTP_GET, []() { server.sendHeader("Location", "http://192.168.4.1/", true); server.send(302, "text/plain", ""); });
  server.onNotFound([]() { server.sendHeader("Location", "/"); server.send(302); });
  server.begin();
}

bool setupAccessPoint() {
  uint64_t chip = ESP.getEfuseMac();
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%04X", (uint16_t)(chip & 0xFFFF));
  accessPointName = "OLED-Hub-" + String(suffix);
  accessPointPassword = "hub-" + String(suffix) + "!";
  deviceId = String(suffix);
  deviceId.toLowerCase();
  if (!validTopic(mqttBaseTopic)) mqttBaseTopic = "oledhub/" + deviceId;
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  IPAddress address(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);
  if (!WiFi.softAPConfig(address, gateway, subnet)) return false;
  if (!WiFi.softAP(accessPointName.c_str(), accessPointPassword.c_str(), 6, false, 4)) return false;
  dnsServer.start(53, "*", address);
  return true;
}

void drawBootScreen() {
  display.clearDisplay(); display.setTextColor(SSD1306_WHITE);
  drawCentered("OLED HUB", 4, 2);
  drawCentered(accessPointName, 26, 1);
  drawCentered("PASS " + accessPointPassword, 39, 1);
  drawCentered("192.168.4.1", 52, 1);
  display.display();
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  serialLine.reserve(256);
  randomSeed(micros());
  loadConfig();
  loadSettings();
  loadFocusStats();
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(400000);
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, true, false)) {
    Serial.println("OLED_INIT_FAILED");
    while (true) delay(50);
  }
  bool accessPointReady = setupAccessPoint();
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(768);
  mqttClient.setSocketTimeout(2);
  setupWebServer();
  setupBleNotifications();
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE == 0
  Keyboard.begin();
  USB.begin();
#endif
  beginStationConnection();
  drawBootScreen();
  delay(1200);
  ensureSelection();
  drawMenu();
  Serial.println(accessPointReady ? "OLED_HUB_READY" : "OLED_HUB_AP_FAILED");
  Serial.print("AP "); Serial.println(accessPointName);
  Serial.print("AP_IP "); Serial.println(WiFi.softAPIP());
  Serial.println("WEB http://192.168.4.1");
}

void loop() {
  dnsServer.processNextRequest();
  server.handleClient();
  if (otaRebootAt && (int32_t)(millis() - otaRebootAt) >= 0) ESP.restart();
  readCodexSerial();
  maintainBleNotifications();
  maintainStation();
  maintainMqtt();
  maintainWeather();
  maintainServerMonitor();
  ButtonEvent event = pollButton();
  if (runningIndex < 0) {
    if (event == BUTTON_SHORT) {
      int next = nextEnabled(selectedIndex);
      if (next >= 0) selectedIndex = next;
      menuDirty = true;
    } else if (event == BUTTON_LONG) {
      enterSelectedApp();
    }
    if (menuDirty) drawMenu();
  } else {
    if (event == BUTTON_LONG) {
      if (apps[runningIndex].id == "shortcut") shortcutHandleLong();
      leaveApp();
    }
    else if (event == BUTTON_SHORT) handleAppShort();
    runCurrentApp();
  }
  delay(2);
}
