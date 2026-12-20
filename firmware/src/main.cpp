#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <SPI.h>
#include <WiFi.h>

#include "index_html.h"
#include "lamp.h"
#include "secrets.h"
#include "touch.h"

// The web server runs in its own task; everything else runs in loop().
static LampState state;
static uint32_t version = 0;  // bumped on every change
static SemaphoreHandle_t lock;

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static Preferences prefs;
static uint8_t frame[FRAME_BYTES];

template <typename F>
static auto withState(F f) -> decltype(f(state)) {
  xSemaphoreTake(lock, portMAX_DELAY);
  auto result = f(state);
  xSemaphoreGive(lock);
  return result;
}

static LampState snapshot() {
  return withState([](LampState& s) { return s; });
}

static bool command(const char* cmd) {
  return withState([&](LampState& s) {
    if (!applyCommand(s, cmd)) return false;
    version++;
    return true;
  });
}

static String stateJson() {
  LampState s = snapshot();
  char buf[192];
  snprintf(buf, sizeof(buf),
           "{\"on\":%s,\"mode\":\"%s\",\"white\":%s,\"colors\":[%u,%u,%u,%u],"
           "\"cmap\":\"%s\",\"nmaps\":%u,\"speed\":%u}",
           s.on ? "true" : "false", s.cmapMode ? "cmap" : "rgb", s.white ? "true" : "false", s.r, s.g, s.b, s.a,
           CMAP_NAMES[s.cmap], s.nmaps, s.speed);
  return buf;
}

static void sendPage(AsyncWebServerRequest* req) {
  req->send(200, "text/html", INDEX_HTML);
}

// [["hot","#0b0000",...],...] - name plus 9 colours for the preview gradient
static void sendCmaps(AsyncWebServerRequest* req) {
  AsyncResponseStream* res = req->beginResponseStream("application/json");
  res->print("[");
  for (int i = 0; i < NUM_CMAPS; i++) {
    res->printf("%s[\"%s\"", i ? "," : "", CMAP_NAMES[i]);
    for (int k = 0; k < 9; k++) {
      const uint8_t* c = CMAP_DATA[i][k * 255 / 8];
      res->printf(",\"#%02x%02x%02x\"", c[0], c[1], c[2]);
    }
    res->print("]");
  }
  res->print("]");
  req->send(res);
}

static void onWsEvent(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg,
                      uint8_t* data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    client->text(stateJson());
  } else if (type == WS_EVT_DATA) {
    auto* info = (AwsFrameInfo*)arg;
    char cmd[96];
    if (!info->final || info->index || info->len != len || info->opcode != WS_TEXT ||
        len >= sizeof(cmd))
      return;
    memcpy(cmd, data, len);
    cmd[len] = 0;
    command(cmd);
  }
}

static void startNetwork() {
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  server.on("/api/cmaps", HTTP_GET, sendCmaps);
  server.on("/api/state", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", stateJson());
  });
  // Everything else: the page, or the Django app's URLs (/rgb/R/G/B/A, /cmap/...).
  server.onNotFound([](AsyncWebServerRequest* req) {
    const String& url = req->url();
    if (url == "/" || url == "/rgb" || url == "/rgb/" || url == "/cmap" || url == "/cmap/")
      sendPage(req);
    else if (url == "/rgb/get_lamp_colors" || command(url.c_str()))
      req->send(200, "application/json", stateJson());
    else
      req->send(404, "text/plain", "unknown command");
  });
  server.begin();

  // Firmware updates over wifi. The strip holds its last frame meanwhile.
  static_assert(sizeof(OTA_PASS) > 8, "set OTA_PASS (min. 8 characters) in secrets.h");
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.setMdnsEnabled(false);  // networkTick() runs mDNS
  ArduinoOTA.onStart([] { Serial.println("ota: start"); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("ota: error %u\n", e); });
}

static void networkTick(uint32_t now) {
  static bool online = false, ap = false;
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !online) {
    Serial.printf("wifi: http://%s  http://%s.local\n", WiFi.localIP().toString().c_str(),
                  HOSTNAME);
    MDNS.end();
    if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
    ArduinoOTA.begin();
    if (ap) {
      WiFi.softAPdisconnect(true);
      ap = false;
    }
  }
  static bool everOnline = false;
  everOnline |= connected;
  if (!everOnline && !ap && now > 20000) {
    Serial.println("wifi: not reachable, opening access point \"lamp\" at 192.168.4.1");
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(HOSTNAME, AP_PASS);
    ap = true;
  }
  online = connected;
}

static uint32_t blinkStart = 0;  // 0: not blinking

// LEDs are off in the 1st and 3rd BLINK_MS after blinkStart.
static bool blinkDark(uint32_t now) {
  if (!blinkStart) return false;
  uint32_t step = (now - blinkStart) / BLINK_MS;
  if (step >= 4) blinkStart = 0;
  return step == 0 || step == 2;
}

static void touchTick(uint32_t now) {
  static TouchPad pad;
  static bool brighter = false, blinked = false;
  static float level;
  static uint32_t last;

  switch (pad.update(touchRead(PIN_TOUCH), now)) {
    case TouchPad::TAPS:
      withState([](LampState& s) {
        s.test = false;
        if (pad.taps == 1) {
          s.on = !s.on;
        } else if (pad.taps == 2) {  // colormaps: enter, then step through
          if (s.cmapMode && s.on) s.cmap = (s.cmap + 1) % NUM_CMAPS;
          s.cmapMode = s.on = true;
        } else {  // three or more: from colormaps back to the colour, else colour <-> white
          s.white = !s.cmapMode && s.on && !s.white;
          s.cmapMode = false;
          s.on = true;
        }
        return ++version;
      });
      break;
    case TouchPad::HOLD_START:
      withState([](LampState& s) {
        if (!s.on) s.a = 1;
        s.on = true;
        s.test = false;
        brighter = s.a < 16 ? true : s.a > 240 ? false : !brighter;
        level = s.a;
        return ++version;
      });
      last = now;
      blinked = false;
      break;
    case TouchPad::HOLDING: {
      level += (brighter ? 255.f : -255.f) * (now - last) / DIM_FULL_MS;
      level = constrain(level, 1.f, 255.f);
      last = now;
      if (!blinked && (level == 1.f || level == 255.f)) {  // reached the end: tell the finger
        blinked = true;
        blinkStart = now ? now : 1;
      }
      withState([](LampState& s) {
        if (s.a != (uint8_t)level) {
          s.a = level;
          version++;
        }
        return true;
      });
      break;
    }
    default:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  lock = xSemaphoreCreateMutex();
  SPI.begin(PIN_CLOCK, -1, PIN_DATA, -1);
  SPI.beginTransaction(SPISettings(SPI_HZ, MSBFIRST, SPI_MODE0));

  prefs.begin("lamp");
  // Restored through the command parser, so stale or invalid data is ignored.
  command(prefs.getString("rgb", "").c_str());
  command(prefs.getString("cmap", "").c_str());
  command(prefs.getString("mode", "").c_str());
  command(prefs.getString("power", "").c_str());

  startNetwork();
}

// Write to flash only once things have been quiet for a while.
static void saveTick(uint32_t now) {
  static uint32_t seen = 0, saved = 0, changedAt = 0;
  uint32_t v = withState([](LampState&) { return version; });
  static bool first = true;
  if (first) {
    seen = saved = v;
    first = false;
  }
  if (v != seen) {
    seen = v;
    changedAt = now;
  }
  if (seen == saved || now - changedAt < 3000) return;
  saved = seen;
  LampState s = snapshot();
  char rgb[32], cmap[64], white[24];
  snprintf(rgb, sizeof(rgb), "rgb/%u/%u/%u/%u", s.r, s.g, s.b, s.a);
  snprintf(cmap, sizeof(cmap), "cmap/%s/%u/%u/%u", CMAP_NAMES[s.cmap], s.a, s.nmaps, s.speed);
  prefs.putString("rgb", rgb);
  prefs.putString("cmap", cmap);
  snprintf(white, sizeof(white), "white/1/%u", s.a);
  prefs.putString("mode", s.cmapMode ? cmap : s.white ? white : rgb);
  prefs.putString("power", s.on ? "power/1" : "power/0");
}

void loop() {
  static uint32_t lastFrame = 0, lastPush = 0, pushed = 0, phase = 0;
  uint32_t now = millis();
  if (now - lastFrame < FRAME_MS) {
    delay(1);
    return;
  }
  lastFrame = now;

  touchTick(now);

  LampState s = snapshot();
  if (blinkDark(now)) s.on = false;
  phase = (phase + s.speed) % CMAP_CYCLE;
  renderFrame(s, phase, frame);
  SPI.writeBytes(frame, sizeof(frame));

  uint32_t v = withState([](LampState&) { return version; });
  if (v != pushed && now - lastPush >= 50) {
    pushed = v;
    lastPush = now;
    ws.textAll(stateJson());
    ws.cleanupClients();
  }
  saveTick(now);
  networkTick(now);
  ArduinoOTA.handle();
}
