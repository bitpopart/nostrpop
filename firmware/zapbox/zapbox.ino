/*
  ZapBox: a Nostr zap box for the Waveshare ESP32-C6-Touch-AMOLED-2.16

  Needs Tools > Partition Scheme > Huge APP (3MB No OTA/1MB SPIFFS), the Zapicon images take about 1.4 MB.
  Pixel UI in the BlockBot style (60 x 60 orange pixel grid, see pixelui.h).
  First run: boot, Wi-Fi by phone (QR), connecting, your account, pick a character, try a zap.
  After that: idle face, QR page, stats page, and a pop art celebration on every zap.

  Controls
    KEY short    next page, or next option in setup
    KEY 1-5 s    send a test zap
    KEY 5 s+     factory reset (forget Wi-Fi and account)
    BOOT         select / confirm, or test zap on the home screens

  Board settings in the Arduino IDE
    Board: ESP32C6 Dev Module, USB CDC On Boot: Enabled, Flash Size: 16MB.
  Libraries (Library Manager)
    GFX Library for Arduino (moononournation), XPowersLib (lewisxhe), WebSockets (Markus Sattler),
    ArduinoJson (v7), QRCode (Richard Moore). ESP32 Arduino core 3.x.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <time.h>
#include <math.h>
#include <Preferences.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#define XPOWERS_CHIP_AXP2101
#include <XPowersLib.h>
#include "rm_qrcode.h"  // QRCode by Richard Moore (MIT), copied in because the ESP32 core also ships a qrcode.h
#include <Adafruit_GFX.h>  // pulls the Adafruit GFX Library onto the include path so the Fonts below are found
#include <Fonts/FreeSansBold12pt7b.h>  // from the Adafruit GFX Library
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "ESP_I2S.h"

#include "config.h"
#include "nostr_utils.h"
#include "es8311_mini.h"
#include "pixelui.h"

// ------------------------------------------------------------------ pins (from the Waveshare pin map)
#define PIN_SDA 8
#define PIN_SCL 7
#define LCD_CS 15
#define LCD_SCK 0
#define LCD_D0 1
#define LCD_D1 2
#define LCD_D2 3
#define LCD_D3 4
#define I2S_MCLK 19
#define I2S_BCLK 20
#define I2S_WS 22
#define I2S_DOUT 23
#define PIN_BOOT 9
#define PIN_KEY 10

#define SCREEN_W 480
#define SCREEN_H 480
#define SAMPLE_RATE 16000
#define NUM_RELAYS (sizeof(RELAYS) / sizeof(RELAYS[0]))
#define ONBOARD_STEPS 6
#define HOME_PAGES 3
#define FRAME_MS 70

// ------------------------------------------------------------------ hardware objects
Arduino_DataBus *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCK, LCD_D0, LCD_D1, LCD_D2, LCD_D3);
// The 2.16" panel needs the same extra start commands and orientation as in the Waveshare examples.
class ZapPanel : public Arduino_CO5300 {
 public:
  using Arduino_CO5300::Arduino_CO5300;
  void setRotation(uint8_t r) override {
    Arduino_CO5300::setRotation(r);
    _bus->beginWrite();
    _bus->writeC8D8(0x36, 0x30);
    _bus->endWrite();
  }
 protected:
  void tftInit() override {
    Arduino_CO5300::tftInit();
    _bus->beginWrite();
    _bus->writeC8D8(0xFE, 0x20);
    _bus->writeC8D8(0x19, 0x10);
    _bus->writeC8D8(0x1C, 0xA0);
    _bus->writeC8D8(0xFE, 0x00);
    _bus->endWrite();
  }
};
// Arguments: bus, reset (none, it is the PMIC rail), rotation, ips (false), width, height, offsets.
// Older drafts left out the ips argument, which made the panel 480 x 0 and kept it black.
Arduino_CO5300 *gfx = new ZapPanel(bus, GFX_NOT_DEFINED, 0, false, SCREEN_W, SCREEN_H, 0, 0, 0, 0);
XPowersPMU PMU;
I2SClass i2s;
Preferences prefs;
WebSocketsClient ws[NUM_RELAYS];

// ------------------------------------------------------------------ settings (NVS, defaults from config.h)
struct Settings {
  char ssid[33];
  char pass[65];
  char npub[70];
  char addr[80];
  uint8_t icon;
  bool onboarded;
};
static Settings settings;

static bool wifiSaved = false;  // true once the setup page stored a network name
static void settingsLoad() {
  prefs.begin("zapbox", false);
  wifiSaved = prefs.getString("ssid", "").length() > 0;
  strlcpy(settings.ssid, prefs.getString("ssid", WIFI_SSID).c_str(), sizeof settings.ssid);
  strlcpy(settings.pass, prefs.getString("pass", WIFI_PASS).c_str(), sizeof settings.pass);
  strlcpy(settings.npub, prefs.getString("npub", NPUB).c_str(), sizeof settings.npub);
  strlcpy(settings.addr, prefs.getString("addr", LIGHTNING_ADDRESS).c_str(), sizeof settings.addr);
  settings.icon = prefs.getUChar("icon", ZAPBOX_ICON) % PX_CHAR_N;
  settings.onboarded = prefs.getBool("done", false);
}
static void settingsSave() {
  prefs.putString("ssid", settings.ssid);
  prefs.putString("pass", settings.pass);
  prefs.putString("npub", settings.npub);
  prefs.putString("addr", settings.addr);
  prefs.putUChar("icon", settings.icon);
  prefs.putBool("done", settings.onboarded);
}

// ------------------------------------------------------------------ state
enum State { S_BOOT, S_SETUP, S_CONNECTING, S_ACCOUNT, S_CHARACTER, S_TRYZAP, S_HOME, S_ZAP };
static State state = S_BOOT;
static State returnState = S_HOME;
static char myHex[65];
static bool relayUp[NUM_RELAYS];
static uint32_t lastEventTs = 0;
static uint32_t bootTs = 0;
static uint64_t totalSats = 0;
static uint32_t zapCount = 0;
static uint64_t lastSats = 0;
static uint8_t page = 0;
static uint32_t lastActivity = 0;
static bool screenAsleep = false;
static uint32_t lastWifiTry = 0;
static bool relaysStarted = false;
static uint32_t stateSince = 0;
static uint32_t frame = 0;
static uint32_t lastFrame = 0;
static char apName[16];
static int connState = 0;  // 0 joining, 1 online, 2 failed
static int mood = 0;
static uint32_t moodUntil = 0;

struct Zap {
  uint64_t sats;
  char note[80];
};
static Zap zapQueue[8];
static uint8_t qHead = 0, qTail = 0;
static Zap curZap;
static uint64_t seenIds[24];
static uint8_t seenPos = 0;

static bool pushZap(const Zap &z) {
  uint8_t n = (qHead + 1) % 8;
  if (n == qTail) return false;
  zapQueue[qHead] = z;
  qHead = n;
  return true;
}

#include "portal.h"

// ================================================================== audio
static volatile int chimeReq = 0;
static float masterGain = VOLUME / 100.0f;

static void i2sSilence(int ms) {
  int16_t buf[128 * 2] = {0};
  int total = SAMPLE_RATE * ms / 1000;
  while (total > 0) {
    int c = total > 128 ? 128 : total;
    i2s.write((uint8_t *)buf, c * 4);
    total -= c;
  }
}

// wave: 0 bell, 1 sine, 2 square.  env: 0 decay, 1 hump, 2 flat with short release
static void i2sTone(float f0, float f1, int ms, float vol, int wave, int env, float vib = 0) {
  const int N = 128;
  int16_t buf[N * 2];
  int total = SAMPLE_RATE * ms / 1000;
  float phase = 0;
  int n = 0;
  while (n < total) {
    int c = (total - n) > N ? N : (total - n);
    for (int i = 0; i < c; i++, n++) {
      float t = (float)n / (float)total;
      float f = f0 + (f1 - f0) * t;
      if (vib > 0) f *= 1.0f + vib * sinf(2.0f * PI * 6.0f * (float)n / SAMPLE_RATE);
      phase += 2.0f * PI * f / SAMPLE_RATE;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
      float s;
      if (wave == 0) s = 0.7f * sinf(phase) + 0.25f * sinf(2 * phase) + 0.08f * sinf(3 * phase);
      else if (wave == 1) s = sinf(phase);
      else s = (phase < PI) ? 0.5f : -0.5f;
      float e;
      if (env == 0) e = expf(-4.0f * t);
      else if (env == 1) e = sinf(PI * t);
      else e = (t > 0.85f) ? (1.0f - t) / 0.15f : 1.0f;
      if (n < 40) e *= (float)n / 40.0f;  // click free attack
      int16_t v = (int16_t)(s * e * vol * masterGain * 26000.0f);
      buf[i * 2] = v;
      buf[i * 2 + 1] = v;
    }
    i2s.write((uint8_t *)buf, c * 4);
  }
}

static void chimeArpeggio() {
  i2sTone(659.3f, 659.3f, 90, 0.9f, 0, 0);
  i2sTone(784.0f, 784.0f, 90, 0.9f, 0, 0);
  i2sTone(1046.5f, 1046.5f, 90, 0.9f, 0, 0);
  i2sTone(1318.5f, 1318.5f, 520, 1.0f, 0, 0);
}

// each family of characters has its own voice: cat ears meow, bunny chirps, bear and poo wah, bolt eyes beep, the rest chime
static int voiceFor(int icon) {
  if (icon == 22) return 1;
  if (icon == 45) return 2;
  if (icon == 46 || icon >= 53) return 3;
  if (icon == 23) return 4;
  return 0;
}
static void playZapSound(int voice) {
  switch (voice) {
    case 1:  // cat: meow, then sparkle
      i2sTone(600, 950, 170, 0.9f, 1, 1, 0.02f);
      i2sTone(950, 520, 280, 0.9f, 1, 1, 0.03f);
      i2sSilence(60);
      i2sTone(1046.5f, 1046.5f, 80, 0.8f, 0, 0);
      i2sTone(1318.5f, 1318.5f, 380, 0.9f, 0, 0);
      break;
    case 2:  // bunny: three chirps
      for (int i = 0; i < 3; i++) {
        i2sTone(1200, 2000, 70, 0.8f, 1, 1);
        i2sSilence(50);
      }
      i2sTone(1318.5f, 1318.5f, 420, 0.9f, 0, 0);
      break;
    case 3:  // bear: low friendly wah wah, then chime
      i2sTone(260, 420, 200, 1.0f, 1, 1, 0.01f);
      i2sTone(420, 260, 260, 1.0f, 1, 1, 0.01f);
      i2sSilence(40);
      chimeArpeggio();
      break;
    case 4:  // robot: beep boop
      i2sTone(900, 900, 80, 0.7f, 2, 2);
      i2sSilence(30);
      i2sTone(1400, 1400, 80, 0.7f, 2, 2);
      i2sSilence(30);
      i2sTone(2100, 2100, 160, 0.7f, 2, 2);
      break;
    default:
      chimeArpeggio();
  }
  i2sSilence(60);
}

static void audioTask(void *) {
  for (;;) {
    if (chimeReq) {
      int s = chimeReq - 1;
      chimeReq = 0;
      playZapSound(s);
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static void startSound(int icon) { chimeReq = voiceFor(icon) + 1; }


// ================================================================== nostr
static bool seenBefore(uint64_t k) {
  for (uint8_t i = 0; i < 24; i++) if (seenIds[i] == k) return true;
  seenIds[seenPos] = k;
  seenPos = (seenPos + 1) % 24;
  return false;
}

static void sendReq(size_t i) {
  char req[220];
  uint32_t since = lastEventTs ? lastEventTs + 1 : (bootTs ? bootTs : (uint32_t)time(nullptr));
  snprintf(req, sizeof req, "[\"REQ\",\"zapbox\",{\"kinds\":[9735],\"#p\":[\"%s\"],\"since\":%lu}]", myHex, (unsigned long)since);
  ws[i].sendTXT(req);
}

static void handleMessage(size_t i, const char *payload, size_t length) {
  if (length < 12 || strncmp(payload, "[\"EVENT\"", 8) != 0) return;
  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;
  JsonObject ev = doc[2];
  if (!ev || (int)ev["kind"] != 9735) return;
  const char *id = ev["id"];
  if (!id || seenBefore(hex16_key(id))) return;
  uint32_t created = ev["created_at"] | 0;
  if (bootTs && created + 120 < bootTs) return;  // ignore replays from before we started

  const char *bolt11 = nullptr, *desc = nullptr;
  bool forMe = false;
  for (JsonVariant tv : ev["tags"].as<JsonArray>()) {
    JsonArray tag = tv.as<JsonArray>();
    const char *k = tag[0];
    const char *v = tag[1];
    if (!k || !v) continue;
    if (!strcmp(k, "bolt11")) bolt11 = v;
    else if (!strcmp(k, "description")) desc = v;
    else if (!strcmp(k, "p") && !strcmp(v, myHex)) forMe = true;
  }
  if (!forMe) return;

  uint64_t msat = bolt11_msat(bolt11);
  char note[80] = {0};
  if (desc) {
    JsonDocument req;
    if (!deserializeJson(req, desc)) {
      ascii_only(req["content"] | "", note, sizeof note);
      if (!msat) {
        for (JsonVariant tv : req["tags"].as<JsonArray>()) {
          JsonArray tag = tv.as<JsonArray>();
          const char *k = tag[0];
          if (k && !strcmp(k, "amount")) msat = strtoull(tag[1] | "0", nullptr, 10);
        }
      }
    }
  }
  if (created > lastEventTs) lastEventTs = created;
  Zap z;
  z.sats = msat / 1000;
  if (z.sats == 0 && msat > 0) z.sats = 1;
  strncpy(z.note, note, sizeof z.note - 1);
  z.note[sizeof z.note - 1] = 0;
  pushZap(z);
  Serial.printf("zap via relay %u: %llu sats '%s'\n", (unsigned)i, (unsigned long long)z.sats, z.note);
}

static void onWs(size_t i, WStype_t type, uint8_t *payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      relayUp[i] = true;
      sendReq(i);
      break;
    case WStype_DISCONNECTED:
      relayUp[i] = false;
      break;
    case WStype_TEXT:
      handleMessage(i, (const char *)payload, length);
      break;
    default:
      break;
  }
}


// ================================================================== screens and flow
static void fillCb(int x, int y, int w, int h, uint16_t c) { gfx->fillRect(x, y, w, h, c); }

// The two functional icons (signal bars, battery) are vector shapes built from three drawing calls.
static void cvRR(int x, int y, int w, int h, int r, uint16_t c) { if (w > 0 && h > 0) gfx->fillRoundRect(x, y, w, h, r < 0 ? 0 : r, c); }
static void cvCirc(int x, int y, int r, uint16_t c) { gfx->fillCircle(x, y, r, c); }
static void cvTri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) { gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c); }
static void iconDraw(const PxIcon &ic) {
  static const PxCanvas cv = {cvRR, cvCirc, cvTri};
  px_icon_render(ic, cv);
}
// The Zapicons are drawn as horizontal runs of opaque pixels, so the dots behind them stay visible.
static void runDraw(int x, int y, const uint16_t *buf, int w) { gfx->draw16bitRGBBitmap(x, y, (uint16_t *)buf, w, 1); }
static void faceDraw(const PxFace &f, const PxRect *clip, int nclip) { px_face_render(f, runDraw, clip, nclip); }
// The round orange to black glow behind every screen, pushed one row at a time for the region asked for.
static void bgDraw(int phase, int x, int y, int w, int h) {
  static uint16_t row[480];
  for (int yy = y; yy < y + h; yy++) {
    px_glow_row(yy, x, w, phase, row);
    gfx->draw16bitRGBBitmap(x, yy, row, w, 1);
  }
}

// Confetti pieces: small rectangles and discs.
static void partDraw(const PxPart &p) {
  if (p.kind) gfx->fillCircle(p.x + p.w / 2, p.y + p.h / 2, p.w / 2, p.col);
  else gfx->fillRect(p.x, p.y, p.w, p.h, p.col);
}

// Text is drawn with real fonts at full resolution on top of the dot grid. size 0 big, 1 small, 2 mid.
static void textDraw(const PxText &t, PxRect *r) {
  static const GFXfont *fonts[3] = {&FreeSansBold24pt7b, &FreeSansBold12pt7b, &FreeSansBold18pt7b};
  gfx->setFont(fonts[t.size]);
  gfx->setTextColor(PX_PAL[t.col]);
  int16_t bx, by;
  uint16_t bw, bh;
  gfx->getTextBounds(t.s, 0, 0, &bx, &by, &bw, &bh);
  int x = t.align == TA_CENTER ? t.x - (int)bw / 2 - bx : (t.align == TA_RIGHT ? t.x - (int)bw - bx : t.x);
  gfx->setCursor(x, t.y);
  gfx->print(t.s);
  *r = PxRect{(int16_t)(x + bx - 2), (int16_t)(t.y + by - 2), (int16_t)(bw + 4), (int16_t)(bh + 4)};
}
static void setBrightnessSafe(uint8_t b) { gfx->setBrightness(b); }

struct QrCtx { QRCode qr; uint8_t buf[256]; };
static QrCtx qrc;
static bool qrModule(void *ctx, int x, int y) { return qrcode_getModule(&((QrCtx *)ctx)->qr, x, y); }
static int qrBuild(const char *text, uint8_t version, uint8_t ecc) {
  qrcode_initText(&qrc.qr, qrc.buf, version, ecc, text);
  return qrc.qr.size;
}

static int wifiBars() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  int r = WiFi.RSSI();
  return r > -55 ? 4 : (r > -65 ? 3 : (r > -75 ? 2 : 1));
}
static int relaysUpCount() {
  int n = 0;
  for (size_t i = 0; i < NUM_RELAYS; i++) n += relayUp[i];
  return n;
}
static PxStatus statusNow() {
  PxStatus s;
  s.wifiBars = wifiBars();
  s.relaysUp = relaysUpCount();
  s.relaysTotal = (int)NUM_RELAYS;
  int p = PMU.isBatteryConnect() ? PMU.getBatteryPercent() : 100;
  s.batPct = p < 0 ? 0 : (p > 100 ? 100 : p);
  s.charging = PMU.isCharging();
  return s;
}

static void enter(State s) {
  state = s;
  stateSince = millis();
  frame = 0;
  lastFrame = 0;
  px_full();
}

static void startRelays() {
  if (relaysStarted) return;
  relaysStarted = true;
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
  for (int i = 0; i < 40 && time(nullptr) < 1700000000; i++) delay(250);
  bootTs = (time(nullptr) > 1700000000) ? (uint32_t)time(nullptr) : 0;
  for (size_t i = 0; i < NUM_RELAYS; i++) {
    ws[i].onEvent([i](WStype_t t, uint8_t *p, size_t l) { onWs(i, t, p, l); });
    ws[i].beginSSL(RELAYS[i], 443, "/");
    ws[i].setReconnectInterval(5000);
    ws[i].enableHeartbeat(25000, 8000, 2);
  }
}

static void beginJoin() {
  portalStop();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.ssid, settings.pass);
  connState = 0;
  enter(S_CONNECTING);
}

static void testZap() {
  Zap z;
  z.sats = 21;
  strcpy(z.note, "Test zap from the ZapBox");
  pushZap(z);
}

static void startZap() {
  curZap = zapQueue[qTail];
  qTail = (qTail + 1) % 8;
  totalSats += curZap.sats;
  zapCount++;
  lastSats = curZap.sats;
  prefs.putULong64("sats", totalSats);
  prefs.putUInt("zaps", zapCount);
  if (state == S_HOME) returnState = S_HOME;
  else if (state == S_TRYZAP) returnState = S_HOME;
  screenAsleep = false;
  setBrightnessSafe(ACTIVE_BRIGHTNESS);
  startSound(settings.icon);
  lastActivity = millis();
  enter(S_ZAP);
}

static void drawFrame() {
  PxStatus st = statusNow();
  switch (state) {
    case S_BOOT: ui_boot(frame); break;
    case S_SETUP: {
      char t[48];
      snprintf(t, sizeof t, "WIFI:T:nopass;S:%s;;", apName);
      int n = qrBuild(t, 3, ECC_LOW);
      ui_wifi_setup(apName, qrModule, &qrc, n, frame, 0, ONBOARD_STEPS);
      break;
    }
    case S_CONNECTING: ui_connecting(settings.ssid, connState, relaysUpCount(), (int)NUM_RELAYS, frame, 1, ONBOARD_STEPS); break;
    case S_ACCOUNT: ui_account(myHex, settings.npub, settings.addr, frame / 2, 2, ONBOARD_STEPS); break;
    case S_CHARACTER: ui_character(settings.icon, frame, 3, ONBOARD_STEPS); break;
    case S_TRYZAP: ui_tryzap(frame, 4, ONBOARD_STEPS); break;
    case S_HOME:
      if (page == 0) ui_home_face(settings.icon, (millis() < moodUntil) ? 1 : mood, frame, st, 0, HOME_PAGES);
      else if (page == 1) {
        int n = qrBuild(settings.addr, 5, ECC_MEDIUM);
        ui_home_qr(settings.addr, qrModule, &qrc, n, frame / 2, st, 1, HOME_PAGES);
      } else ui_home_stats(totalSats, zapCount, lastSats, st, 2, HOME_PAGES);
      break;
    case S_ZAP: ui_zap(settings.icon, curZap.sats, curZap.note, frame, frame / 2); break;
  }
  px_flush();
}

static void factoryReset() {
  prefs.clear();
  px_clear();
  px_text_c(27, "Reset", TS_BIG, C_RED);
  px_flush();
  delay(1200);
  ESP.restart();
}

static void onKey(bool longPress) {
  lastActivity = millis();
  if (screenAsleep) { screenAsleep = false; setBrightnessSafe(IDLE_BRIGHTNESS); px_full(); return; }
  switch (state) {
    case S_CONNECTING:
      if (connState == 2) { WiFi.disconnect(); enter(S_SETUP); portalStart(apName); }
      break;
    case S_ACCOUNT: enter(S_CHARACTER); break;
    case S_CHARACTER: settings.icon = longPress ? (settings.icon + PX_CHAR_N - 1) % PX_CHAR_N : (settings.icon + 1) % PX_CHAR_N; break;
    case S_TRYZAP: settings.onboarded = true; settingsSave(); enter(S_HOME); break;
    case S_HOME:
      if (longPress) testZap();
      else { page = (page + 1) % HOME_PAGES; px_full(); }
      break;
    default: break;
  }
}

static void onBoot() {
  lastActivity = millis();
  if (screenAsleep) { screenAsleep = false; setBrightnessSafe(IDLE_BRIGHTNESS); px_full(); return; }
  switch (state) {
    case S_ACCOUNT: enter(S_CHARACTER); break;
    case S_CHARACTER: settingsSave(); enter(S_TRYZAP); break;
    case S_TRYZAP: settings.onboarded = true; settingsSave(); testZap(); break;
    case S_HOME: testZap(); break;
    default: break;
  }
}


// ------------------------------------------------------------------ display test card (diagnostic build)
static void testCard() {
  static uint16_t row[200], blk[200 * 40];
  for (int i = 0; i < 200; i++) row[i] = gfx->color565(255, (uint8_t)(i * 255 / 199), 0);  // red to yellow
  for (int y = 0; y < 40; y++) for (int x = 0; x < 200; x++) blk[y * 200 + x] = gfx->color565(0, (uint8_t)(x * 255 / 199), 255);  // green to cyan
  uint32_t t0 = micros();
  gfx->fillScreen(0);
  uint32_t tFill = micros() - t0;
  // 1 plain fills (the part that works)
  gfx->fillRect(20, 20, 60, 60, gfx->color565(255, 0, 0));
  gfx->fillRect(100, 20, 60, 60, gfx->color565(0, 255, 0));
  gfx->fillRect(180, 20, 60, 60, gfx->color565(0, 0, 255));
  // 2 one-row bitmaps, 40 of them (how the glow and the faces are drawn)
  t0 = micros();
  for (int y = 0; y < 40; y++) gfx->draw16bitRGBBitmap(20, 100 + y, row, 200, 1);
  uint32_t tRows = micros() - t0;
  // 3 one bitmap of 200 x 40
  t0 = micros();
  gfx->draw16bitRGBBitmap(20, 160, blk, 200, 40);
  uint32_t tBlk = micros() - t0;
  // 4 big endian bitmap
  t0 = micros();
  gfx->draw16bitBeRGBBitmap(20, 220, blk, 200, 40);
  uint32_t tBe = micros() - t0;
  // 5 single pixels
  t0 = micros();
  for (int y = 0; y < 40; y++) for (int x = 0; x < 40; x++) gfx->drawPixel(300 + x, 100 + y, ((x / 5 + y / 5) & 1) ? 0xFFFF : gfx->color565(255, 0, 255));
  uint32_t tPix = micros() - t0;
  // 6 text with a font and with the built-in font
  t0 = micros();
  gfx->setFont(&FreeSansBold24pt7b);
  gfx->setTextColor(0xFFFF);
  gfx->setCursor(20, 330);
  gfx->print("FONT");
  gfx->setFont(nullptr);
  gfx->setTextSize(4);
  gfx->setCursor(20, 380);
  gfx->print("BUILTIN");
  uint32_t tTxt = micros() - t0;
  // 7 shapes
  gfx->fillCircle(380, 300, 40, gfx->color565(255, 160, 0));
  gfx->fillRoundRect(320, 360, 120, 60, 20, gfx->color565(0, 200, 120));
  Serial.printf("testcard us: fillScreen %u, 40 row bitmaps %u, bitmap 200x40 %u, BE bitmap %u, 1600 pixels %u, text %u\n", (unsigned)tFill, (unsigned)tRows, (unsigned)tBlk, (unsigned)tBe, (unsigned)tPix, (unsigned)tTxt);
  gfx->setFont(nullptr);
  gfx->setTextSize(1);
}

// ================================================================== setup and loop
void setup() {
  Serial.begin(115200);
  Serial.printf("\nZapBox 1.0.5 boot, reset reason %d, free heap %u\n", (int)esp_reset_reason(), (unsigned)ESP.getFreeHeap());
  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_KEY, INPUT_PULLUP);

  if (!PMU.begin(Wire, AXP2101_SLAVE_ADDRESS, PIN_SDA, PIN_SCL)) Serial.println("AXP2101 not found");
  PMU.disableTSPinMeasure();
  PMU.enableBattVoltageMeasure();
  PMU.enableVbusVoltageMeasure();
  PMU.setVbusCurrentLimit(XPOWERS_AXP2101_VBUS_CUR_LIM_2000MA);
  PMU.setDC1Voltage(3300);  // same rail voltages as the Waveshare examples
  PMU.setALDO1Voltage(3300);
  PMU.setALDO4Voltage(3300);
  PMU.setALDO2Voltage(3300);  // speaker amplifier enable
  PMU.enableALDO2();
  // ALDO3 powers the display and is also its reset line. The PMIC keeps its state over a restart,
  // so the rail has to be switched off and on again, otherwise the panel is never reset and stays black.
  PMU.setALDO3Voltage(3300);
  PMU.enableALDO3();
  delay(100);
  PMU.disableALDO3();
  delay(100);
  PMU.enableALDO3();
  delay(100);

  bool gfxOk = gfx->begin(40000000);
  if (!gfxOk) {
    Serial.println("display init failed, retrying after a power cycle of the display rail");
    PMU.disableALDO3(); delay(200); PMU.enableALDO3(); delay(200);
    gfxOk = gfx->begin(40000000);
  }
  Serial.printf("panel %dx%d, pmu aldo3 %d %d mV, vbus %d mV, display %s\n", (int)gfx->width(), (int)gfx->height(), (int)PMU.isEnableALDO3(), (int)PMU.getALDO3Voltage(), (int)PMU.getVbusVoltage(), gfxOk ? "ok" : "FAILED");
  delay(20);
  gfx->fillScreen(0);
  setBrightnessSafe(ACTIVE_BRIGHTNESS);
  testCard();
  delay(5000);
  gfx->fillScreen(0);
  px_begin(fillCb, textDraw, iconDraw, faceDraw, bgDraw, partDraw);

  bool codec = es8311_begin_playback();
  i2s.setPins(I2S_BCLK, I2S_WS, I2S_DOUT, -1, I2S_MCLK);
  bool i2sOk = i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
  Serial.printf("codec %d i2s %d\n", codec, i2sOk);
  xTaskCreate(audioTask, "audio", 6144, nullptr, 2, nullptr);

  settingsLoad();
  totalSats = prefs.getULong64("sats", 0);
  zapCount = prefs.getUInt("zaps", 0);
  if (!npub_to_hex(settings.npub, myHex)) {
    strlcpy(settings.npub, NPUB, sizeof settings.npub);
    npub_to_hex(settings.npub, myHex);
    settings.onboarded = false;
  }
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(apName, sizeof apName, "ZapBox-%02X%02X", mac[4], mac[5]);

  startSound(settings.icon);
  enter(S_BOOT);
}

static uint32_t drawSumMs = 0, drawN = 0, drawMaxMs = 0;
void loop() {
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat > 2000) {
    lastBeat = millis();
    Serial.printf("[%lu s] ZapBox 1.0.5 alive, state %d, heap %u, wifi %d, frame draw avg %u ms max %u ms (%u frames)\n", (unsigned long)(millis() / 1000), (int)state, (unsigned)ESP.getFreeHeap(), (int)WiFi.status(), (unsigned)(drawN ? drawSumMs / drawN : 0), (unsigned)drawMaxMs, (unsigned)drawN);
    drawSumMs = 0; drawN = 0; drawMaxMs = 0;
  }
  for (size_t i = 0; i < NUM_RELAYS && relaysStarted; i++) ws[i].loop();
  portalLoop();

  // buttons
  static uint32_t keyDown = 0, lastBoot = 0;
  static bool keyWas = false, resetDone = false;
  bool key = digitalRead(PIN_KEY) == LOW;
  if (key && !keyWas) { keyDown = millis(); resetDone = false; }
  if (key && !resetDone && millis() - keyDown > 5000) { resetDone = true; factoryReset(); }
  if (!key && keyWas && !resetDone) {
    uint32_t held = millis() - keyDown;
    if (held > 1000) onKey(true);
    else if (held > 30) onKey(false);
  }
  keyWas = key;
  if (digitalRead(PIN_BOOT) == LOW && millis() - lastBoot > 400) {
    lastBoot = millis();
    onBoot();
  }

  // state logic
  uint32_t now = millis();
  switch (state) {
    case S_BOOT:
      if (now - stateSince > 2200) {
        // once a Wi-Fi network has been saved, always join it again, also when the first run screens were not finished
        if (settings.onboarded || wifiSaved) beginJoin();
        else { enter(S_SETUP); portalStart(apName); }
      }
      break;
    case S_SETUP:
      if (portalSaved) {
        portalSaved = false;
        npub_to_hex(settings.npub, myHex);
        settingsSave();
        beginJoin();
      }
      break;
    case S_CONNECTING:
      if (connState == 0 && WiFi.status() == WL_CONNECTED) { connState = 1; stateSince = now; startRelays(); }
      else if (connState == 0 && now - stateSince > 25000) connState = 2;
      else if (connState == 1 && now - stateSince > 2500) {
        setBrightnessSafe(settings.onboarded ? IDLE_BRIGHTNESS : ACTIVE_BRIGHTNESS);
        enter(settings.onboarded ? S_HOME : S_ACCOUNT);
        lastActivity = now;
      }
      break;
    case S_ZAP:
      if (now - stateSince > (uint32_t)ZAP_SECONDS * 1000UL) {
        if (qTail != qHead) { startZap(); break; }
        mood = 0;
        moodUntil = now + 8000;
        setBrightnessSafe(IDLE_BRIGHTNESS);
        enter(returnState);
      }
      break;
    default: break;
  }
  if ((state == S_HOME || state == S_TRYZAP) && qTail != qHead) startZap();

  // Wi-Fi watchdog once running
  if (relaysStarted && WiFi.status() != WL_CONNECTED && now - lastWifiTry > 15000) {
    lastWifiTry = now;
    WiFi.disconnect();
    WiFi.begin(settings.ssid, settings.pass);
  }

  // let the AMOLED rest when nobody is around
  if (state == S_HOME && SCREEN_SLEEP_MIN > 0 && !screenAsleep && now - lastActivity > (uint32_t)SCREEN_SLEEP_MIN * 60000UL) {
    screenAsleep = true;
    setBrightnessSafe(0);
  }

  // draw at a steady pace
  if (!screenAsleep && now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    uint32_t t0 = millis();
    drawFrame();
    uint32_t dt = millis() - t0;
    drawSumMs += dt; drawN++;
    if (dt > drawMaxMs) drawMaxMs = dt;
    frame++;
  }
  delay(2);
}
