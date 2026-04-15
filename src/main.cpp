#include <M5StickCPlus.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "time.h"
#include <SPIFFS.h>
#include <WebServer.h>
#include <FS.h>
#include <Unit_Sonic.h>

SONIC_I2C sensor;

String cfg_ssid = "";
String cfg_password = "";
String cfg_ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 8 * 3600; // GMT+8
const int daylightOffset_sec = 0;

String cfg_baseUrl = "";
String cfg_deviceId = "device-001"; // no functional use, configurable

WebServer server(80);

String logBuf = "";

unsigned long lastFetch = 0;
const unsigned long fetchInterval = 5000; // fetch every 5s
unsigned long lastTimeUpdate = 0;
const unsigned long timeInterval = 1000; // update time every 1s
bool manualOccupied = false;
unsigned long manualSetMillis = 0;
const unsigned long manualDuration = 10000; // keep red background for 10s after press
uint16_t currentBgColor = BLACK;
bool hasFetched = false;

// fetch task control
volatile bool fetchInProgress = false;
const unsigned long drawInterval = 100; // ms between screen draws
unsigned long lastDraw = 0;

String occupancy = "Unknown";
String reservation = "Unknown";

// forward declarations
void appendLog(const String &s);

// latest sensor reading (mm)
float latestDistanceMm = 0.0f;

// posting control
unsigned long lastPostMillis = 0;
const unsigned long postCooldown = 5000; // ms between posts to avoid spamming
String lastPostedState = "";

// Async POST task: pvParameter is a heap-allocated null-terminated char* with status text
void postTask(void *pvParameter) {
  char *c = (char *)pvParameter;
  String state = String(c);
  free(c);

  if (WiFi.status() != WL_CONNECTED) {
    appendLog("POST skipped: WiFi not connected");
    vTaskDelete(NULL);
    return;
  }

  HTTPClient http;
  String url = String(cfg_baseUrl) + "/api/device/occupancy";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  String body = "{\"occupancyStatus\":\"" + state + "\"}";
  int httpCode = http.POST(body);
  if (httpCode > 0) {
    String resp = http.getString();
    appendLog("POST " + state + " code:" + String(httpCode) + " resp:" + resp);
  } else {
    appendLog("POST " + state + " failed: " + http.errorToString(httpCode));
  }
  http.end();

  vTaskDelete(NULL);
}

// Queue a POST in a background FreeRTOS task (non-blocking)
void postStatusAsync(const String &state) {
  unsigned long now = millis();
  if (now - lastPostMillis < postCooldown) {
    appendLog("Post suppressed due to cooldown: " + state);
    return;
  }
  lastPostMillis = now;
  lastPostedState = state;
  // allocate c-string for task
  char *buf = (char *)malloc(state.length() + 1);
  if (!buf) {
    appendLog("Failed to allocate memory for post task");
    return;
  }
  strcpy(buf, state.c_str());
  BaseType_t ok = xTaskCreate(postTask, "postTask", 4096, buf, 1, NULL);
  if (ok != pdPASS) {
    appendLog("Failed to create post task");
    free(buf);
  }
}

void printLocalTime() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    // clear and show placeholder using current background
    M5.Lcd.fillRect(0, 0, 160, 32, currentBgColor);
    M5.Lcd.setCursor(0, 0, 2);
    M5.Lcd.setTextColor(BLACK);
    M5.Lcd.print("Time: --:--:--");
    return;
  }
  char buf[32];
  strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo); // print only time to avoid wrapping
  M5.Lcd.fillRect(0, 0, 160, 32, currentBgColor);
  M5.Lcd.setCursor(0, 0, 2);
  M5.Lcd.setTextColor(BLACK);
  M5.Lcd.print(buf);
}

void appendLog(const String &s) {
  struct tm timeinfo;
  String prefix;
  if (getLocalTime(&timeinfo)) {
    char tbuf[64];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", &timeinfo);
    prefix = String(tbuf);
  } else {
    prefix = String(millis() / 1000); // seconds since boot
  }
  logBuf += "[" + prefix + "] " + s + "\n";
  if (logBuf.length() > 4000) logBuf = logBuf.substring(logBuf.length() - 4000);
}

// Config persistence
const char *CONFIG_PATH = "/config.json";

String readFileString(const char *path) {
  if (!SPIFFS.exists(path)) return String();
  File f = SPIFFS.open(path, FILE_READ);
  if (!f) return String();
  String s;
  while (f.available()) s += (char)f.read();
  f.close();
  return s;
}

bool writeFileString(const char *path, const String &s) {
  File f = SPIFFS.open(path, FILE_WRITE);
  if (!f) {
    appendLog(String("Failed to open ") + path + " for writing");
    return false;
  }
  size_t written = f.print(s);
  f.close();
  appendLog(String("Wrote ") + String(written) + " bytes to " + path);
  return (written > 0);
}

String extractJsonValue(const String &payload, const char *key);

void loadConfig() {
  // forward-declared helper exists below
  String cfg = readFileString(CONFIG_PATH);
  if (cfg.length() == 0) {
    appendLog("No config found, using defaults");
    return;
  }
  // simple extractor
  auto ext = [&](const char *k){ return extractJsonValue(cfg, k); };
  String s = ext("ssid"); if (s != "<nil>") cfg_ssid = s;
  s = ext("password"); if (s != "<nil>") cfg_password = s;
  s = ext("ntpServer"); if (s != "<nil>") cfg_ntpServer = s;
  s = ext("baseUrl"); if (s != "<nil>") cfg_baseUrl = s;
  s = ext("deviceId"); if (s != "<nil>") cfg_deviceId = s;
  appendLog("Loaded config from SPIFFS");
}

bool saveConfigAndRestart(const String &ssidv, const String &pw, const String &ntp, const String &baseu, const String &did) {
  String j = "{\"ssid\":\"" + ssidv + "\",\"password\":\"" + pw + "\",\"ntpServer\":\"" + ntp + "\",\"baseUrl\":\"" + baseu + "\",\"deviceId\":\"" + did + "\"}";
  bool ok = writeFileString(CONFIG_PATH, j);
  if (ok) appendLog("Saved config to SPIFFS");
  else appendLog("Failed to save config to SPIFFS");
  return ok;
}

// Web handlers
void handleRoot() {
  String page = "<html><head><meta name=viewport content='width=device-width,initial-scale=1'>";
  page += "<title>Seat Setup</title></head><body>";
  page += "<h3>Seat Status Setup</h3>";
  page += "<form method=POST action=/api/save>";
  page += "SSID:<br><input name=ssid value='" + cfg_ssid + "'><br>";
  page += "Password:<br><input name=password value='" + cfg_password + "'><br>";
  page += "NTP Server:<br><input name=ntpServer value='" + cfg_ntpServer + "'><br>";
  page += "Base URL:<br><input name=baseUrl value='" + cfg_baseUrl + "'><br>";
  page += "Device ID:<br><input name=deviceId value='" + cfg_deviceId + "'><br><br>";
  page += "<button type=submit>Save</button>";
  page += "</form>";
  page += "<h4>Log</h4><pre id=logbox style='height:200px;overflow:auto;background:#eee;padding:8px'></pre>";
  page += "<script>function upd(){fetch('/api/log').then(r=>r.text()).then(t=>{document.getElementById('logbox').innerText=t;});}setInterval(upd,1000);upd();</script>";
  page += "</body></html>";
  server.send(200, "text/html", page);
}

void handleSave() {
  String ss = server.arg("ssid");
  String pw = server.arg("password");
  String nt = server.arg("ntpServer");
  String bu = server.arg("baseUrl");
  String did = server.arg("deviceId");
  if (ss.length()>0) cfg_ssid = ss;
  if (pw.length()>0) cfg_password = pw;
  if (nt.length()>0) cfg_ntpServer = nt;
  if (bu.length()>0) cfg_baseUrl = bu;
  if (did.length()>0) cfg_deviceId = did;
  bool ok = saveConfigAndRestart(cfg_ssid, cfg_password, cfg_ntpServer, cfg_baseUrl, cfg_deviceId);
  if (ok) {
    server.send(200, "application/json", "{\"status\":\"ok\"}");
    appendLog("Config saved via web UI; restarting");
    // give client time to receive response
    delay(500);
    ESP.restart();
  } else {
    server.send(500, "application/json", "{\"status\":\"error\"}");
  }
}

void handleLog() {
  server.send(200, "text/plain", logBuf);
}

String extractJsonValue(const String &payload, const char *key) {
  String keyPattern = String("\"") + key + "\"";
  int k = payload.indexOf(keyPattern);
  if (k < 0) return String("<nil>");
  int colon = payload.indexOf(':', k + keyPattern.length());
  if (colon < 0) return String("<nil>");
  // find first quote after colon
  int quote = payload.indexOf('"', colon + 1);
  if (quote < 0) return String("<nil>");
  int end = payload.indexOf('"', quote + 1);
  if (end < 0) return String("<nil>");
  return payload.substring(quote + 1, end);
}

void fetchSeatStatus() {
  HTTPClient http;
  String url = String(cfg_baseUrl) + "/api/device/seat-status";
  http.begin(url);
  int httpCode = http.GET();
  if (httpCode > 0) {
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      occupancy = extractJsonValue(payload, "occupancyStatus");
      reservation = extractJsonValue(payload, "reservationStatus");
      hasFetched = true;
      appendLog("GET ok: " + payload);
    }
  } else {
    Serial.printf("[HTTP] GET failed, err: %s\n", http.errorToString(httpCode).c_str());
    appendLog("GET failed: " + http.errorToString(httpCode));
  }
  http.end();
}

// Background fetch task (non-blocking wrapper)
void fetchTask(void *pvParameter) {
  fetchSeatStatus();
  fetchInProgress = false;
  vTaskDelete(NULL);
}

void postOccupied() {
  HTTPClient http;
  String url = String(cfg_baseUrl) + "/api/device/occupancy";
  http.begin(url);
  // send JSON body as required by the API
  http.addHeader("Content-Type", "application/json");
  String body = "{\"occupancyStatus\":\"Occupied\"}";
  int httpCode = http.POST(body);
  if (httpCode > 0) {
    Serial.printf("POST code: %d\n", httpCode);
    String resp = http.getString();
    Serial.printf("POST resp: %s\n", resp.c_str());
    appendLog("POST code: " + String(httpCode));
    appendLog("POST resp: " + resp);
  } else {
    Serial.printf("POST failed: %s\n", http.errorToString(httpCode).c_str());
    appendLog("POST failed: " + http.errorToString(httpCode));
  }
  http.end();
}

// 添加这个函数在 drawScreen 之前
String getTimeString() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    return "--:--:--";
  }
  char buf[32];
  strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
  return String(buf);
}




void drawScreen() {
  // determine background color
  uint16_t bg;
  unsigned long now = millis();
  if (manualOccupied && now - manualSetMillis < manualDuration) {
    bg = RED;
  } else if (occupancy.equalsIgnoreCase("Occupied")) {
    bg = RED;
  } else if (!hasFetched) {
    bg = GREEN;
  } else if (reservation.equalsIgnoreCase("Reserved")) {
    bg = YELLOW;
  } else {
    bg = GREEN;
  }
  currentBgColor = bg;

  M5.Lcd.fillScreen(bg);
  M5.Lcd.setTextColor(BLACK);

  // Top: time
  M5.Lcd.setTextSize(2);
  M5.Lcd.setCursor(8, 6, 2);
  M5.Lcd.print(getTimeString());

  // Next: distance (same text size)
  M5.Lcd.setTextSize(2);
  String distText;
  if (latestDistanceMm > 20 && latestDistanceMm < 40000) {
    float d_cm = latestDistanceMm / 10.0f;
    char dbuf[32];
    if (d_cm >= 100.0f) snprintf(dbuf, sizeof(dbuf), "%.0f cm", d_cm);
    else snprintf(dbuf, sizeof(dbuf), "%.1f cm", d_cm);
    distText = String(dbuf);
  } else {
    distText = "-- cm";
  }
  M5.Lcd.setCursor(8, 30, 2);
  M5.Lcd.print(distText);

  // Next: occupancy
  M5.Lcd.setTextSize(2);
  M5.Lcd.setCursor(8, 54, 2);
  M5.Lcd.print(String("Occ: ") + occupancy);

  // Next: reservation
  M5.Lcd.setCursor(8, 78, 2);
  M5.Lcd.print(String("Resv: ") + reservation);
}

void setup() {
  Serial.begin(115200);
  M5.begin();
  M5.Lcd.setRotation(3);
  sensor.begin();

  // init SPIFFS and load saved config
  if (!SPIFFS.begin(true)) {
    appendLog("SPIFFS mount failed");
  } else {
    appendLog("SPIFFS mounted");
  }
  loadConfig();

  // clear screen and show connection progress
  M5.Lcd.fillScreen(BLACK);
  M5.Lcd.setTextColor(WHITE);
  M5.Lcd.setTextSize(2);
  M5.Lcd.setCursor(0, 0, 2);
  M5.Lcd.print("Connecting WiFi");

  // try connect to saved wifi
  WiFi.mode(WIFI_STA);
  WiFi.begin(cfg_ssid.c_str(), cfg_password.c_str());
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
    delay(500);
    M5.Lcd.print('.');
  }

  // setup web server routes
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/save", HTTP_POST, handleSave);
  server.on("/api/log", HTTP_GET, handleLog);

  if (WiFi.status() == WL_CONNECTED) {
    M5.Lcd.fillScreen(BLACK);
    M5.Lcd.setCursor(0, 0, 2);
    M5.Lcd.println("CONNECTED");
    appendLog("Connected to WiFi: " + WiFi.SSID());
    // start server in STA mode
    server.begin();
    appendLog("Web server started at " + WiFi.localIP().toString());
    // configure time
    configTime(gmtOffset_sec, daylightOffset_sec, cfg_ntpServer.c_str());
    delay(500);
  } else {
    // start AP mode
    uint64_t mac = ESP.getEfuseMac();
    String chipHex = String((uint32_t)(mac >> 32), HEX) + String((uint32_t)mac, HEX);
    String apName = "SeatStatus-Setup-" + chipHex;
    WiFi.mode(WIFI_AP);
    WiFi.softAP(apName.c_str(), "12345678");
    IPAddress apIP = WiFi.softAPIP();
    M5.Lcd.fillScreen(BLACK);
    M5.Lcd.setCursor(0, 0, 2);
    M5.Lcd.printf("AP:%s\nIP:%s", apName.c_str(), apIP.toString().c_str());
    appendLog("Started AP: " + apName + " IP: " + apIP.toString());
    // start server on AP
    server.begin();
    appendLog("Web server started at " + apIP.toString());
  }

  // initial fetch to populate screen
  fetchSeatStatus();
  drawScreen();
}

void loop() {
  M5.update();

  // handle web server requests
  server.handleClient();
  // update latest sensor reading (non-blocking)
  // latestDistanceMm is global and used by drawScreen()
  latestDistanceMm = sensor.getDistance();
  // sensor-trigger: if measured < 50 cm, post Occupied (non-blocking)
  float d_cm = latestDistanceMm / 10.0f; // sensor returns mm
  if (d_cm > 0 && d_cm < 50.0f) {
    // keep UI showing occupied while sensor detects presence
    manualOccupied = true;
    manualSetMillis = millis();
    // only post when cooldown elapsed and state changed
    if ((millis() - lastPostMillis >= postCooldown) && lastPostedState != "Occupied") {
      appendLog("Sensor: triggering Occupied (" + String(d_cm) + " cm)");
      postStatusAsync("Occupied");
    }
  } else if (d_cm >= 50.0f) {
    // sensor reports no presence: behave like button (post Free) but rate-limited
    manualOccupied = false;
    manualSetMillis = millis();
    if ((millis() - lastPostMillis >= postCooldown) && lastPostedState != "Free") {
      appendLog("Sensor: triggering Free (" + String(d_cm) + " cm)");
      postStatusAsync("Free");
    }
  }

  // Button: post Free (non-blocking clear)
  if (M5.BtnA.wasReleased()) {
    Serial.println("Button pressed: posting Free");
    manualOccupied = false; // clear manual UI
    manualSetMillis = millis();
    postStatusAsync("Free");
    // trigger a fresh fetch soon (non-blocking): reset timer so fetch happens immediately in next loop
    lastFetch = 0;
    drawScreen();
  }

  unsigned long now = millis();
  if (now - lastFetch >= fetchInterval) {
    lastFetch = now;
    if (!fetchInProgress) {
      fetchInProgress = true;
      BaseType_t ok = xTaskCreate(fetchTask, "fetchTask", 4096, NULL, 1, NULL);
      if (ok != pdPASS) {
        appendLog("Failed to create fetch task");
        fetchInProgress = false;
      }
    }
  }

  // redraw screen at a smooth rate
  if (now - lastDraw >= drawInterval) {
    lastDraw = now;
    drawScreen();
  }
  // update time marker (handled by drawScreen which runs every drawInterval)
  if (now - lastTimeUpdate >= timeInterval) {
    lastTimeUpdate = now;
    // only handle manual expiration here; drawing is centralized
    if (manualOccupied && (now - manualSetMillis >= manualDuration)) {
      manualOccupied = false;
      // drawScreen() will run on next draw interval
    }
  }
  delay(50);
}
