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
#include "hwdraw.h"
#include "touch.h"
#include "lnpay.h"
#include "payqr.h"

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
#define HOME_PAGES 6
#define FW_VERSION "1.0.22"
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
  uint8_t bright;    // idle brightness 10 to 255
  uint8_t vol;       // 0 to 100
  uint8_t sleepMin;  // screen off in minutes, 0 = never
  uint8_t dimTen;    // dim the screen after this many tens of seconds of no touch, 0 = never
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
  settings.bright = prefs.getUChar("bri", IDLE_BRIGHTNESS);
  settings.vol = prefs.getUChar("vol", VOLUME);
  settings.sleepMin = prefs.getUChar("slp", SCREEN_SLEEP_MIN);
  settings.dimTen = prefs.getUChar("dim", 6);
  TouchCal tc;
  if (prefs.getBytesLength("tcal") == sizeof tc && prefs.getBytes("tcal", &tc, sizeof tc) == sizeof tc && tc.valid == 1 && tc.ax <= 1 && tc.ay <= 1 && tc.ax != tc.ay) tcal = tc;
}
static void settingsSave() {
  prefs.putString("ssid", settings.ssid);
  prefs.putString("pass", settings.pass);
  prefs.putString("npub", settings.npub);
  prefs.putString("addr", settings.addr);
  prefs.putUChar("icon", settings.icon);
  prefs.putBool("done", settings.onboarded);
  prefs.putUChar("bri", settings.bright);
  prefs.putUChar("vol", settings.vol);
  prefs.putUChar("slp", settings.sleepMin);
  prefs.putUChar("dim", settings.dimTen);
}

// ------------------------------------------------------------------ state
enum State { S_BOOT, S_SETUP, S_CONNECTING, S_ACCOUNT, S_CHARACTER, S_TRYZAP, S_HOME, S_ZAP, S_MENU, S_PAY, S_TOUCHCAL };
static State state = S_BOOT;
static State returnState = S_HOME;
static uint8_t menuSel = 0;
static bool charFromMenu = false;
static uint32_t resetArmedUntil = 0;
static char myHex[65];
static bool relayUp[NUM_RELAYS];
static uint8_t relayNext = 0;
static uint32_t lastEventTs = 0;  // newest zap receipt seen, kept over restarts so zaps from an offline period are fetched
static uint32_t sinceBoot = 0;    // lastEventTs when the relays were started
static bool relayAsked[8];        // a relay has had its first REQ since the start
static uint32_t reqSince = 0;
static uint32_t missedCount = 0, missedAt = 0;
static uint64_t missedSats = 0;
static uint32_t bootTs = 0;
static uint64_t totalSats = 0;
static uint32_t zapCount = 0;
static uint64_t lastSats = 0;
static uint8_t page = 0;
static uint8_t qrMode = 0;  // home QR page: 0 lightning address for wallets, 1 zap page for the camera
static uint32_t lastActivity = 0;
static bool screenAsleep = false;
static bool screenDim = false;  // dimmed but still showing, the box keeps listening for zaps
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
  char pk[65];
  bool catchup;  // summary of zaps that came in while the box was offline, totals are already counted
};

// The last zaps with their senders. The sender is the key inside the zap request; the name comes from that key's
// profile (kind 0), asked from the relays when a zap arrives, and is remembered in a small cache.
struct ZapLog { uint64_t sats; uint32_t ts; char name[24]; char note[40]; char pk[65]; };
#define ZLOG_N 6
static ZapLog zlog[ZLOG_N];
static int zlogN = 0;  // newest first
struct NameCache { char pk[65]; char name[24]; };
static NameCache nameCache[12];
static int nameCacheN = 0;
static void zlogLoad() {
  zlogN = prefs.getUChar("zln", 0);
  if (zlogN > ZLOG_N || prefs.getBytesLength("zlog") != sizeof zlog) zlogN = 0;
  else prefs.getBytes("zlog", zlog, sizeof zlog);
}
static void zlogSave() { prefs.putBytes("zlog", zlog, sizeof zlog); prefs.putUChar("zln", (uint8_t)zlogN); }
static const char *nameFor(const char *pk) {
  for (int k = 0; k < 12 && k < nameCacheN; k++) if (!strcmp(nameCache[k].pk, pk)) return nameCache[k].name;
  return nullptr;
}
static void shortKey(const char *pk, char *out, size_t cap) { snprintf(out, cap, "nostr:%.6s", pk); }
static void zlogFillNames() {
  for (int k = 0; k < zlogN; k++) {
    const char *n = zlog[k].pk[0] ? nameFor(zlog[k].pk) : nullptr;
    if (n) strlcpy(zlog[k].name, n, sizeof zlog[k].name);
  }
}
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

#include "wifilist.h"
#include "portal.h"
#include "websettings.h"

// ================================================================== audio
static volatile int chimeReq = 0;
static float masterGain = VOLUME / 100.0f;
static void applySettings() { masterGain = settings.vol / 100.0f; }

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
  // the first request of a relay goes back to the newest zap known at the start, a reconnect continues from the newest one seen since
  uint32_t since = (i < 8 && relayAsked[i]) ? lastEventTs : sinceBoot;
  if (i < 8) relayAsked[i] = true;
  if (since < reqSince || !reqSince) reqSince = since;
  snprintf(req, sizeof req, "[\"REQ\",\"zapbox\",{\"kinds\":[9735],\"#p\":[\"%s\"],\"since\":%lu}]", myHex, (unsigned long)(since + 1));
  ws[i].sendTXT(req);
  Serial.printf("relay %u asked for zaps since %lu\n", (unsigned)i, (unsigned long)(since + 1));
}

static void handleMessage(size_t i, const char *payload, size_t length) {
  if (length < 12 || strncmp(payload, "[\"EVENT\"", 8) != 0) return;
  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;
  JsonObject ev = doc[2];
  if (!ev) return;
  if ((int)ev["kind"] == 0) {  // a sender profile we asked for
    const char *pk = ev["pubkey"] | "";
    JsonDocument prof;
    if (strlen(pk) != 64 || deserializeJson(prof, (const char *)(ev["content"] | ""))) return;
    char nm[24];
    ascii_only(prof["display_name"] | (prof["name"] | ""), nm, sizeof nm);
    if (!nm[0]) ascii_only(prof["name"] | "", nm, sizeof nm);
    if (!nm[0]) return;
    NameCache &c = nameCache[nameCacheN % 12];
    nameCacheN++;
    strlcpy(c.pk, pk, sizeof c.pk);
    strlcpy(c.name, nm, sizeof c.name);
    zlogFillNames();
    zlogSave();
    return;
  }
  if ((int)ev["kind"] != 9735) return;
  const char *id = ev["id"];
  if (!id) return;
  if (seenBefore(hex16_key(id))) return;
  Serial.printf("zap receipt from relay %u\n", (unsigned)i);
  uint32_t created = ev["created_at"] | 0;
  if (!reqSince || created <= reqSince) { Serial.printf("zap receipt ignored: older than the newest zap on the box (%lu)\n", (unsigned long)created); return; }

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
  if (!forMe && desc) {  // profile zaps: the zap request inside the receipt names the target too
    JsonDocument zr;
    if (!deserializeJson(zr, desc)) for (JsonVariant tv : zr["tags"].as<JsonArray>()) { JsonArray t = tv.as<JsonArray>(); if (t[0] && t[1] && !strcmp(t[0], "p") && !strcmp(t[1], myHex)) forMe = true; }
  }
  if (!forMe) { Serial.println("zap receipt ignored: not tagged with your npub"); return; }

  uint64_t msat = bolt11_msat(bolt11);
  char note[80] = {0};
  char senderPk[65] = {0};
  if (desc) {
    JsonDocument req;
    if (!deserializeJson(req, desc)) {
      ascii_only(req["content"] | "", note, sizeof note);
      strlcpy(senderPk, req["pubkey"] | "", sizeof senderPk);
      if (!msat) {
        for (JsonVariant tv : req["tags"].as<JsonArray>()) {
          JsonArray tag = tv.as<JsonArray>();
          const char *k = tag[0];
          if (k && !strcmp(k, "amount")) msat = strtoull(tag[1] | "0", nullptr, 10);
        }
      }
    }
  }
  if (created > lastEventTs) { lastEventTs = created; prefs.putUInt("lastz", lastEventTs); }
  uint32_t nowTs = (uint32_t)time(nullptr);
  bool missed = created + 90 < nowTs;  // the zap happened while the box was offline
  Zap z;
  z.catchup = false;
  z.sats = msat / 1000;
  if (z.sats == 0 && msat > 0) z.sats = 1;
  strncpy(z.note, note, sizeof z.note - 1);
  z.note[sizeof z.note - 1] = 0;
  strlcpy(z.pk, senderPk, sizeof z.pk);
  // add to the list of recent zaps and ask the relays who the sender is
  int pos = 0;  // newest first, by the time the zap was made
  while (pos < zlogN && zlog[pos].ts >= created) pos++;
  if (pos >= ZLOG_N) pos = ZLOG_N - 1;
  for (int k = ZLOG_N - 1; k > pos; k--) zlog[k] = zlog[k - 1];
  zlog[pos] = ZapLog{};
  zlog[pos].sats = z.sats;
  zlog[pos].ts = created;
  strlcpy(zlog[pos].note, note, sizeof zlog[pos].note);
  strlcpy(zlog[pos].pk, senderPk, sizeof zlog[pos].pk);
  if (zlogN < ZLOG_N) zlogN++;
  const char *known = senderPk[0] ? nameFor(senderPk) : nullptr;
  if (known) strlcpy(zlog[pos].name, known, sizeof zlog[pos].name);
  else if (senderPk[0]) {
    static uint8_t reqId = 0;
    char preq[160];
    snprintf(preq, sizeof preq, "[\"REQ\",\"p%u\",{\"kinds\":[0],\"authors\":[\"%s\"],\"limit\":1}]", (unsigned)(reqId++ & 3), senderPk);
    for (size_t r = 0; r < relayNext; r++) if (relayUp[r]) ws[r].sendTXT(preq);
  }
  zlogSave();
  if (missed) {  // counted now, shown together as one summary a moment after the last one arrived
    totalSats += z.sats;
    zapCount++;
    prefs.putULong64("sats", totalSats);
    prefs.putUInt("zaps", zapCount);
    missedCount++;
    missedSats += z.sats;
    missedAt = millis();
    Serial.printf("missed zap while offline: %llu sats\n", (unsigned long long)z.sats);
    return;
  }
  if (!pushZap(z)) {  // queue full: still count it
    totalSats += z.sats;
    zapCount++;
    prefs.putULong64("sats", totalSats);
    prefs.putUInt("zaps", zapCount);
  }
  Serial.printf("zap via relay %u: %llu sats, bolt11 %s, request %s, note '%s'\n", (unsigned)i, (unsigned long long)z.sats, bolt11 ? "yes" : "NO", desc ? "yes" : "NO", z.note);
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
// Every drawing call goes through hwdraw.h, because the panel only takes even-aligned windows.
static void hwFill(int x, int y, int w, int h, uint16_t c) { gfx->fillRect(x, y, w, h, c); }
static void hwBlit(int x, int y, const uint16_t *buf, int w, int h) { gfx->draw16bitRGBBitmap(x, y, (uint16_t *)buf, w, h); }
static void fillCb(int x, int y, int w, int h, uint16_t c) { hw_fill(x, y, w, h, c); }
static void iconDraw(const PxIcon &ic) { hw_icon(ic); }
static void faceDraw(const PxFace &f, const PxRect *clip, int nclip) { hw_face(f, clip, nclip); }
static void bgDraw(int phase, int x, int y, int w, int h) { hw_bg(phase, x, y, w, h); }
static void partDraw(const PxPart &p) { hw_part(p); }

// Text is drawn with real fonts at full resolution on top of the dot grid. size 0 big, 1 small, 2 mid.
// The letters go into a one bit picture first, which is then sent as even-aligned blocks with the dots and glow around them.
static void textDraw(const PxText &t, PxRect *r) {
  static const GFXfont *fonts[3] = {&FreeSansBold24pt7b, &FreeSansBold12pt7b, &FreeSansBold18pt7b};
  gfx->setFont(fonts[t.size]);
  int16_t bx, by;
  uint16_t bw, bh;
  gfx->getTextBounds(t.s, 0, 0, &bx, &by, &bw, &bh);
  int x = t.align == TA_CENTER ? t.x - (int)bw / 2 - bx : (t.align == TA_RIGHT ? t.x - (int)bw - bx : t.x);
  int rx0 = (x + bx - 2) & ~1, ry0 = (t.y + by - 2) & ~1;
  int rx1 = (x + bx + (int)bw + 2 + 1) & ~1, ry1 = (t.y + by + (int)bh + 2 + 1) & ~1;
  if (rx0 < 0) rx0 = 0;
  if (ry0 < 0) ry0 = 0;
  if (rx1 > SCREEN_W) rx1 = SCREEN_W;
  if (ry1 > SCREEN_H) ry1 = SCREEN_H;
  int rw = rx1 - rx0, rh = ry1 - ry0;
  *r = PxRect{(int16_t)rx0, (int16_t)ry0, (int16_t)(rw > 0 ? rw : 0), (int16_t)(rh > 0 ? rh : 0)};
  if (rw <= 0 || rh <= 0) return;
  GFXcanvas1 cv(rw, rh);
  if (!cv.getBuffer()) return;
  cv.setFont(fonts[t.size]);
  cv.setTextColor(1);
  cv.setTextWrap(false);
  cv.setCursor(x - rx0, t.y - ry0);
  cv.print(t.s);
  const uint16_t col = PX_PAL[t.col];
  static uint16_t tb[8 * SCREEN_W];
  for (int yy = 0; yy < rh; yy += 8) {
    int bh2 = rh - yy < 8 ? rh - yy : 8;
    for (int j = 0; j < bh2; j++)
      for (int i = 0; i < rw; i++) tb[j * rw + i] = cv.getPixel(i, yy + j) ? col : hw_under(rx0 + i, ry0 + yy + j);
    hwBlit(rx0, ry0 + yy, tb, rw, bh2);
  }
}
static void setBrightnessSafe(uint8_t b) { gfx->setBrightness(b); }
static uint8_t dimLevel() {
  int b = settings.bright / 5;
  return (uint8_t)(b < 6 ? 6 : (b > 40 ? 40 : b));
}
// brings the screen back from dim or off. Returns true only when it was off (black): that touch or key press is
// used up by waking. A dimmed screen is still readable, so the touch counts as a normal one.
static bool wakeScreen() {
  bool wasOff = screenAsleep, wasDim = screenDim;
  screenAsleep = false;
  screenDim = false;
  if (wasOff || wasDim) setBrightnessSafe(settings.bright);
  if (wasOff) px_full();
  return wasOff;
}

struct QrCtx { QRCode qr; uint8_t buf[330]; };
static QrCtx qrc;
static bool qrModule(void *ctx, int x, int y) { return qrcode_getModule(&((QrCtx *)ctx)->qr, x, y); }
// smallest version that holds the text
static int qrBuildAuto(const char *text, uint8_t ecc, uint8_t vmin, uint8_t vmax) {
  // the library does not check the length against the version, so it is checked here (byte mode, level L)
  static const uint16_t CAP[8] = {17, 32, 53, 78, 106, 134, 154, 192};
  size_t len = strlen(text);
  for (uint8_t v = vmin; v <= vmax && v <= 8; v++)
    if (len <= CAP[v - 1] * (ecc == ECC_LOW ? 10 : 7) / 10 && qrcode_initText(&qrc.qr, qrc.buf, v, ecc, text) == 0) return qrc.qr.size;
  return 0;
}
// the page the QR code on the box opens, it only carries the address and npub when they differ from the defaults
static void zapPageUrl(char *out, size_t cap) {
  snprintf(out, cap, "https://bitpopart.com/zapbox-app/zap/");
  bool a = strcmp(settings.addr, LIGHTNING_ADDRESS) != 0, n = strcmp(settings.npub, NPUB) != 0;
  size_t l = strlen(out);
  if (a || n) snprintf(out + l, cap - l, "?%s%s%s%s%s", a ? "a=" : "", a ? settings.addr : "", (a && n) ? "&" : "", n ? "n=" : "", n ? settings.npub : "");
}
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

// While an invoice is open, two relay connections are closed, so the box has memory for the HTTPS requests
static bool relayHeld[8];
static void relaysHold(bool hold) {
  if (hold) {
    int freed = 0;
    for (int i = (int)relayNext - 1; i >= 0 && freed < 2; i--) {
      if (!relayUp[i]) continue;
      ws[i].setReconnectInterval(0xFFFFFFFFUL);
      ws[i].disconnect();
      relayUp[i] = false;
      if (i < 8) relayHeld[i] = true;
      freed++;
    }
  } else {
    for (int i = 0; i < 8; i++) if (relayHeld[i]) { ws[i].setReconnectInterval(8000); relayHeld[i] = false; }
  }
}
static int payStage = 0;  // 0 choose an amount, 1 getting the invoice, 2 invoice on screen, 3 failed
static bool payQrDrawn = false;
static uint32_t payStageAt = 0;  // when the pay stage last changed
static const uint32_t PAY_AMOUNTS[4] = {21, 100, 1000, 5000};
static void payClose() {
  payCancel = true;
  relaysHold(false);
}

static void enter(State s) {
  if (state == S_PAY && s != S_PAY) payClose();
  state = s;
  stateSince = millis();
  frame = 0;
  lastFrame = 0;
  px_full();
}

// The relays are only contacted once the clock is set. Without a clock the box cannot tell new zaps from old ones,
// and the relays would replay the whole history. The clock is asked for here and checked in relaysTick().
static bool timeAsked = false;
static void startRelays() {
  if (timeAsked) return;
  timeAsked = true;
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
}
static uint32_t relayAt = 0;
static void relaysTick() {
  if (!timeAsked || time(nullptr) < 1700000000) return;
  if (!relaysStarted) {
    relaysStarted = true;
    bootTs = (uint32_t)time(nullptr);
    if (!lastEventTs) { lastEventTs = bootTs; prefs.putUInt("lastz", lastEventTs); }  // first start: only zaps from now on
    sinceBoot = lastEventTs;
    Serial.printf("newest zap on the box: %lu, now %lu\n", (unsigned long)lastEventTs, (unsigned long)bootTs);
    relayAt = 0;
  }
  // one TLS handshake at a time, four seconds apart, so the memory is not used up by connecting all relays at once
  if (relayNext < NUM_RELAYS && millis() >= relayAt) {
    size_t i = relayNext++;
    relayAt = millis() + 4000;
    ws[i].onEvent([i](WStype_t t, uint8_t *p, size_t l) { onWs(i, t, p, l); });
    ws[i].beginSSL(RELAYS[i], 443, "/");
    ws[i].setReconnectInterval(8000);
    ws[i].enableHeartbeat(20000, 5000, 2);
  }
}

static void beginJoin() {
  portalStop();
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  wifiStart();
  connState = 0;
  enter(S_CONNECTING);
}

static void testZap() {
  Zap z;
  z.catchup = false;
  z.pk[0] = 0;
  z.sats = 21;
  strcpy(z.note, "Test zap from the ZapBox");
  pushZap(z);
}

static void startZap() {
  curZap = zapQueue[qTail];
  qTail = (qTail + 1) % 8;
  if (!curZap.catchup) {
    totalSats += curZap.sats;
    zapCount++;
    lastSats = curZap.sats;
    prefs.putULong64("sats", totalSats);
    prefs.putUInt("zaps", zapCount);
  }
  if (state == S_HOME) returnState = S_HOME;
  else if (state == S_TRYZAP) returnState = S_HOME;
  else if (state == S_MENU) returnState = S_MENU;
  else if (state == S_PAY) returnState = S_HOME;
  screenAsleep = false;
  screenDim = false;
  setBrightnessSafe(ACTIVE_BRIGHTNESS);
  startSound(settings.icon);
  lastActivity = millis();
  enter(S_ZAP);
}

static void payOpen() {
  payStage = 0;
  enter(S_PAY);
}
static void payChoose(uint32_t sats) {
  for (int i = 0; i < 30 && payBusy; i++) delay(100);  // an earlier request is still finishing
  relaysHold(true);
  if (!payBegin(settings.addr, sats)) { strlcpy(payErr, "Busy, try again", sizeof payErr); payStage = 3; }
  else payStage = 1;
  payStageAt = millis();
  px_full();
}
static void payBack() {  // from the waiting, invoice and error screens back to the amounts
  payCancel = true;
  payStage = 0;
  px_full();
}

static int calStep = 0;  // touch setup: which of the three targets is shown
static int calRaw[3][2];
static char calMsg[40];
static void enterWifiSetup() {
  webStop();
  WiFi.disconnect();
  enter(S_SETUP);
  portalStart(apName);
}

static const int MENU_N = 10;
static const char *const MENU_LABELS[MENU_N] = {"Character", "Brightness", "Volume", "Dim screen", "Screen off", "Phone settings", "Wi-Fi setup", "Touch setup", "Factory reset", "Back"};
static const uint8_t BRI_STEPS[] = {20, 40, 70, 110, 160, 255};
static const uint8_t VOL_STEPS[] = {0, 25, 50, 70, 100};
static const uint8_t SLP_STEPS[] = {0, 5, 15, 30, 60};
static const uint8_t DIM_STEPS[] = {0, 3, 6, 30};  // tens of seconds: never, 30 s, 1 min, 5 min
template <size_t N> static uint8_t nextStep(const uint8_t (&a)[N], uint8_t cur) {
  for (size_t i = 0; i < N; i++) if (a[i] > cur) return a[i];
  return a[0];
}

static void drawMenu() {
  static char vals[MENU_N][24];
  const char *vp[MENU_N];
  strlcpy(vals[0], PX_CHAR_NAMES[settings.icon], sizeof vals[0]);
  snprintf(vals[1], sizeof vals[1], "%d%%", settings.bright * 100 / 255);
  snprintf(vals[2], sizeof vals[2], settings.vol ? "%d%%" : "Off", settings.vol);
  if (!settings.dimTen) strcpy(vals[3], "Never");
  else if (settings.dimTen < 6) snprintf(vals[3], sizeof vals[3], "%d s", settings.dimTen * 10);
  else snprintf(vals[3], sizeof vals[3], "%d min", settings.dimTen / 6);
  if (settings.sleepMin) snprintf(vals[4], sizeof vals[4], "%d min", settings.sleepMin); else strcpy(vals[4], "Never");
  strcpy(vals[5], "QR code");
  strcpy(vals[6], "Change");
  strcpy(vals[7], tcal.valid ? "Measured" : "Default");
  strcpy(vals[8], millis() < resetArmedUntil ? "Tap again" : "Erase all");
  strcpy(vals[9], "Home");
  for (int i = 0; i < MENU_N; i++) vp[i] = vals[i];
  ui_menu(MENU_LABELS, vp, MENU_N, menuSel);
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
        static char zu[180], lab[40];
        int n = 0;
        if (qrMode == 1) {
          if (!zu[0]) zapPageUrl(zu, sizeof zu);
          n = qrBuildAuto(zu, ECC_LOW, 5, 8);
        }
        if (!n) { qrMode = 0; n = qrBuild(settings.addr, 5, ECC_MEDIUM); }
        if (qrMode == 0) px_trunc(settings.addr, 30, lab); else strcpy(lab, "Scan with the camera");
        ui_home_qr(lab, qrMode == 0 ? "Wallet QR, tap: zap page" : "Zap page, tap: wallet QR", qrModule, &qrc, n, frame / 2, st, 1, HOME_PAGES);
      } else if (page == 2) ui_home_pay(st, 2, HOME_PAGES, (touchHeld && touchY >= 116 && (touchY - 116) / 48 < 4) ? (touchY - 116) / 48 : -1);
      else if (page == 3) ui_home_stats(totalSats, zapCount, lastSats, st, 3, HOME_PAGES);
      else if (page == 4) {
        static char nm[ZLOG_N][28], am[ZLOG_N][20];
        const char *np[ZLOG_N], *ap[ZLOG_N], *tp[ZLOG_N];
        uint32_t nowT = (uint32_t)time(nullptr);
        for (int k = 0; k < zlogN; k++) {
          if (zlog[k].name[0]) strlcpy(nm[k], zlog[k].name, sizeof nm[k]);
          else if (zlog[k].pk[0]) shortKey(zlog[k].pk, nm[k], sizeof nm[k]);
          else strcpy(nm[k], "Anonymous");
          uint32_t ago = nowT > zlog[k].ts ? nowT - zlog[k].ts : 0;
          char t[8];
          if (nowT < 1700000000) t[0] = 0;
          else if (ago < 60) strcpy(t, "now");
          else if (ago < 3600) snprintf(t, sizeof t, "%um", (unsigned)(ago / 60));
          else if (ago < 86400) snprintf(t, sizeof t, "%uh", (unsigned)(ago / 3600));
          else snprintf(t, sizeof t, "%ud", (unsigned)(ago / 86400));
          snprintf(am[k], sizeof am[k], "+%lu  %s", (unsigned long)zlog[k].sats, t);
          np[k] = nm[k]; ap[k] = am[k]; tp[k] = zlog[k].note;
        }
        ui_recent(np, ap, tp, zlogN, st, 4, HOME_PAGES);
      } else {
        bool on = WiFi.status() == WL_CONNECTED;
        char ip[24] = "", u[40] = "";
        int n = 0;
        if (on) {
          strlcpy(ip, WiFi.localIP().toString().c_str(), sizeof ip);
          snprintf(u, sizeof u, "http://%s/", ip);
          n = qrBuild(u, 3, ECC_LOW);
        }
        ui_home_phone(qrModule, &qrc, n, ip, st, 5, HOME_PAGES);
      }
      break;
    case S_TOUCHCAL: ui_touchcal(calStep, calMsg); break;
    case S_ZAP: ui_zap(settings.icon, curZap.sats, curZap.note, frame, frame / 2); break;
    case S_MENU: drawMenu(); break;
    case S_PAY:
      if (payStage == 0) {
        static const char *const L[5] = {"21 sats", "100 sats", "1,000 sats", "5,000 sats", "Cancel"};
        static const char *const V[5] = {"", "", "", "", ""};
        ui_list("Pay me", L, V, 5, (touchHeld && touchY >= 52 && (touchY - 52) / 40 < 5) ? (touchY - 52) / 40 : -1, "Tap an amount");
      } else if (payStage == 1) {
        static char amt[32];
        snprintf(amt, sizeof amt, "%lu sats, please wait", (unsigned long)paySats);
        ui_pay_msg("Getting invoice", amt, C_LED, "Tap to cancel");
      }
      else if (payStage == 2) ui_pay_qr(paySats, payCanVerify ? "Waiting for payment, tap to cancel" : "Tap to close when paid", payCanVerify ? C_LED : C_ORANGE);
      else ui_pay_msg(payErr, "Check the address and Wi-Fi", C_RED, "Tap to go back");
      break;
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
  if (wakeScreen()) return;
  switch (state) {
    case S_CONNECTING:
      if (connState == 2) enterWifiSetup();
      break;
    case S_ACCOUNT: enter(S_CHARACTER); break;
    case S_PAY: enter(S_HOME); break;
    case S_TOUCHCAL: enter(S_MENU); break;
    case S_MENU:
      if (longPress) { settingsSave(); page = 5; enter(S_HOME); }
      else { menuSel = (menuSel + 1) % MENU_N; resetArmedUntil = 0; }
      break;
    case S_CHARACTER: settings.icon = longPress ? (settings.icon + PX_CHAR_N - 1) % PX_CHAR_N : (settings.icon + 1) % PX_CHAR_N; break;
    case S_TRYZAP: settings.onboarded = true; settingsSave(); enter(S_HOME); break;
    case S_HOME:
      if (longPress) testZap();
      else { page = (page + 1) % HOME_PAGES; px_full(); }
      break;
    default: break;
  }
}

static void menuActivate() {
  switch (menuSel) {
    case 0: charFromMenu = true; enter(S_CHARACTER); break;
    case 1: settings.bright = nextStep(BRI_STEPS, settings.bright); setBrightnessSafe(settings.bright); settingsSave(); break;
    case 2: settings.vol = nextStep(VOL_STEPS, settings.vol); applySettings(); settingsSave(); startSound(settings.icon); break;
    case 3: settings.dimTen = nextStep(DIM_STEPS, settings.dimTen); settingsSave(); break;
    case 4: settings.sleepMin = nextStep(SLP_STEPS, settings.sleepMin); settingsSave(); break;
    case 5: page = 5; enter(S_HOME); break;
    case 6: enterWifiSetup(); break;
    case 7: calStep = 0; calMsg[0] = 0; enter(S_TOUCHCAL); break;
    case 8:
      if (millis() < resetArmedUntil) factoryReset();
      else resetArmedUntil = millis() + 4000;
      break;
    case 9: settingsSave(); enter(S_HOME); break;
  }
}

static void onBoot() {
  lastActivity = millis();
  if (wakeScreen()) return;
  switch (state) {
    case S_ACCOUNT: enter(S_CHARACTER); break;
    case S_CHARACTER:
      settingsSave();
      if (charFromMenu) { charFromMenu = false; enter(S_MENU); } else enter(S_TRYZAP);
      break;
    case S_TRYZAP: settings.onboarded = true; settingsSave(); testZap(); break;
    case S_HOME:
      if (page == 5) enter(S_MENU); else if (page == 2) {} else testZap();
      break;
    case S_MENU: menuActivate();       break;
    default: break;
  }
}


// ================================================================== setup and loop
void setup() {
  Serial.begin(115200);
  Serial.printf("\nZapBox 1.0.22 boot, reset reason %d, free heap %u\n", (int)esp_reset_reason(), (unsigned)ESP.getFreeHeap());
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
  touchBegin();

  bool gfxOk = gfx->begin(40000000);
  if (!gfxOk) {
    Serial.println("display init failed, retrying after a power cycle of the display rail");
    PMU.disableALDO3(); delay(200); PMU.enableALDO3(); delay(200);
    gfxOk = gfx->begin(40000000);
  }
  Serial.printf("panel %dx%d, pmu aldo3 %d %d mV, vbus %d mV, display %s\n", (int)gfx->width(), (int)gfx->height(), (int)PMU.isEnableALDO3(), (int)PMU.getALDO3Voltage(), (int)PMU.getVbusVoltage(), gfxOk ? "ok" : "FAILED");
  delay(20);
  hw.fill = hwFill;
  hw.blit = hwBlit;
  gfx->fillScreen(0);
  setBrightnessSafe(ACTIVE_BRIGHTNESS);
  px_begin(fillCb, textDraw, iconDraw, faceDraw, bgDraw, partDraw);

  bool codec = es8311_begin_playback();
  i2s.setPins(I2S_BCLK, I2S_WS, I2S_DOUT, -1, I2S_MCLK);
  bool i2sOk = i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
  Serial.printf("codec %d i2s %d\n", codec, i2sOk);
  xTaskCreate(audioTask, "audio", 6144, nullptr, 2, nullptr);

  settingsLoad();
  wifiListLoad();
  zlogLoad();
  applySettings();
  totalSats = prefs.getULong64("sats", 0);
  zapCount = prefs.getUInt("zaps", 0);
  lastEventTs = prefs.getUInt("lastz", 0);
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
    Serial.printf("[%lu s] ZapBox 1.0.22 alive, state %d, heap %u, wifi %d, frame draw avg %u ms max %u ms (%u frames)\n", (unsigned long)(millis() / 1000), (int)state, (unsigned)ESP.getFreeHeap(), (int)WiFi.status(), (unsigned)(drawN ? drawSumMs / drawN : 0), (unsigned)drawMaxMs, (unsigned)drawN);
    drawSumMs = 0; drawN = 0; drawMaxMs = 0;
  }
  for (size_t i = 0; i < relayNext; i++) ws[i].loop();
  portalLoop();
  webLoop();
  relaysTick();
  if (webChanged) { webChanged = false; npub_to_hex(settings.npub, myHex); settingsSave(); applySettings(); if (!screenAsleep && !screenDim) setBrightnessSafe(state == S_ZAP ? ACTIVE_BRIGHTNESS : settings.bright); px_full(); }
  wifiTick();
  wifiNoteConnected();
  if (webJoinIdx >= 0) { int j = webJoinIdx; webJoinIdx = -1; wifiUseNow(j); }
  if (webWantTest) { webWantTest = false; testZap(); }
  if (webWantWifi) { webWantWifi = false; delay(300); enterWifiSetup(); }
  if (webWantReset) { webWantReset = false; delay(300); factoryReset(); }
  if (webWantRestart && millis() > webRestartAt) ESP.restart();

  // touch: swipe left for the next screen, swipe right for the previous one
  {
    TouchGesture tg = touchPoll();
    static bool wasHeld = false;
    static bool woke = false;
    if (touchHeld && !wasHeld) {  // finger just landed
      lastActivity = millis();
      woke = false;
      if (wakeScreen()) woke = true;
    }
    wasHeld = touchHeld;
    if (touchHeld && state == S_MENU && touchY >= 52 && (touchY - 52) / 40 < MENU_N) menuSel = (touchY - 52) / 40;  // the row under the finger lights up
    if (tg != TG_NONE) lastActivity = millis();
    if (tg != TG_NONE && woke) { woke = false; tg = TG_NONE; }  // the touch that woke the screen does nothing else
    if (tg == TG_SWIPE_LEFT || tg == TG_SWIPE_RIGHT) {
      int dir = (tg == TG_SWIPE_LEFT) ? 1 : -1;
      if (state == S_HOME) { page = (page + HOME_PAGES + dir) % HOME_PAGES; px_full(); }
      else if (state == S_CHARACTER) settings.icon = (settings.icon + PX_CHAR_N + dir) % PX_CHAR_N;
    }
    // vertical swipes toggle Settings: up or down opens it from a home screen, and closes it again
    if (tg == TG_SWIPE_DOWN || tg == TG_SWIPE_UP) {
      if (state == S_HOME) enter(S_MENU);
      else if (state == S_MENU) { settingsSave(); enter(S_HOME); }
      else if (state == S_PAY) enter(S_HOME);
    }
    if (tg == TG_TAP) {
      int tx = touchTapX, ty = touchTapY;
      Serial.printf("tap %d,%d in state %d page %d\n", tx, ty, (int)state, (int)page);
      switch (state) {
        case S_HOME:
          if (ty < 72 && tx > 170 && tx < 310) enter(S_MENU);  // the menu sign
          else if (ty >= 416 && tx >= 144 && tx < 144 + 32 * HOME_PAGES) { page = (tx - 144) / 32; px_full(); }  // page dots
          else if (ty > 72 && ty < 416 && page == 0) testZap();
          else if (ty > 72 && ty < 416 && page == 1) qrMode ^= 1;
          else if (ty > 72 && ty < 416 && page == 2) {  // the amount rows of the Pay me page
            int row = (ty - 116) / 48;
            if (ty >= 116 && row >= 0 && row < 4) { payOpen(); payChoose(PAY_AMOUNTS[row]); }
          }
          break;
        case S_TOUCHCAL:
          calRaw[calStep][0] = touchTapRawX; calRaw[calStep][1] = touchTapRawY;
          Serial.printf("touch setup: target %d raw %d,%d\n", calStep, touchTapRawX, touchTapRawY);
          if (++calStep >= 3) {
            if (touchCalibrate(calRaw)) {
              prefs.putBytes("tcal", &tcal, sizeof tcal);
              Serial.printf("touch setup: x from raw%c *%.3f %+.1f, y from raw%c *%.3f %+.1f\n", tcal.ax ? 'Y' : 'X', tcal.xa, tcal.xb, tcal.ay ? 'Y' : 'X', tcal.ya, tcal.yb);
              strcpy(calMsg, "Saved");
              enter(S_MENU);
            } else { calStep = 0; strcpy(calMsg, "Not clear, try again"); px_full(); }
          } else px_full();
          break;
        case S_MENU:
          if (ty >= 52 && (ty - 52) / 40 < MENU_N) { menuSel = (ty - 52) / 40; menuActivate(); }
          break;
        case S_PAY:
          if (payStage == 0) {
            int row = ty >= 52 ? (ty - 52) / 40 : -1;
            if (row >= 0 && row < 4) payChoose(PAY_AMOUNTS[row]);
            else if (row == 4) enter(S_HOME);
          } else if (millis() - payStageAt > 1000) payBack();  // a touch right after choosing must not cancel it
          break;
        case S_CHARACTER:
          if (tx < 120) settings.icon = (settings.icon + PX_CHAR_N - 1) % PX_CHAR_N;
          else if (tx > 360) settings.icon = (settings.icon + 1) % PX_CHAR_N;
          else onBoot();  // the middle chooses
          break;
        case S_TRYZAP: if (ty < 360) onBoot(); else onKey(false); break;
        case S_ACCOUNT:
        case S_CONNECTING: onKey(false); break;
        default: break;
      }
    }
  }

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
  static uint32_t bootDown = 0;
  static bool bootWas = false, bootLongDone = false;
  bool bootKey = digitalRead(PIN_BOOT) == LOW;
  if (bootKey && !bootWas) { bootDown = millis(); bootLongDone = false; }
  if (bootKey && !bootLongDone && millis() - bootDown > 900) {  // hold BOOT: settings from any home page
    bootLongDone = true;
    lastActivity = millis();
    if (wakeScreen()) {}
    else if (state == S_HOME) enter(S_MENU);
  }
  if (!bootKey && bootWas && !bootLongDone && millis() - bootDown > 30 && millis() - lastBoot > 300) {
    lastBoot = millis();
    onBoot();
  }
  bootWas = bootKey;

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
      if ((connState == 0 || connState == 2) && WiFi.status() == WL_CONNECTED) { connState = 1; stateSince = now; webStart(); startRelays(); }
      else if (connState == 0 && now - stateSince > 25000) connState = 2;
      else if ((connState == 0 || connState == 2) && !wifiScanning && now - lastWifiTry > 10000) wifiStart();  // next saved network, also when it was switched on later (a phone hotspot)
      else if (connState == 1 && now - stateSince > 2500) {
        setBrightnessSafe(settings.onboarded ? settings.bright : ACTIVE_BRIGHTNESS);
        enter(settings.onboarded ? S_HOME : S_ACCOUNT);
        lastActivity = now;
      }
      break;
    case S_ZAP:
      if (now - stateSince > (uint32_t)ZAP_SECONDS * 1000UL) {
        if (qTail != qHead) { startZap(); break; }
        mood = 0;
        moodUntil = now + 8000;
        setBrightnessSafe(settings.bright);
        enter(returnState);
      }
      break;
    default: break;
  }
  if (state == S_PAY && (payStage == 1 || payStage == 2)) {
    if (payRes == 3) {  // the invoice was paid
      payRes = 0;
      Zap z;
      z.catchup = false;
      z.pk[0] = 0;
      z.sats = paySats;
      strcpy(z.note, "Paid by invoice");
      pushZap(z);
    } else if (payStage == 1 && payRes == 1) {
      if (payqr_build(payInvoice)) { payStage = 2; payQrDrawn = false; px_full(); }
      else { strlcpy(payErr, "Invoice too large", sizeof payErr); payCancel = true; payStage = 3; px_full(); }
    } else if (payStage == 1 && payRes == 2) { payStage = 3; px_full(); }
  }
  if (missedCount && millis() - missedAt > 3000) {  // all missed zaps have arrived: show one summary
    Zap z;
    z.catchup = true;
    z.sats = missedSats;
    z.pk[0] = 0;
    snprintf(z.note, sizeof z.note, missedCount == 1 ? "1 zap while offline" : "%u zaps while offline", (unsigned)missedCount);
    if (pushZap(z)) { lastSats = missedSats; missedCount = 0; missedSats = 0; }
  }
  if ((state == S_HOME || state == S_TRYZAP || state == S_MENU || state == S_PAY) && qTail != qHead) startZap();

  // Wi-Fi watchdog once running
  if ((relaysStarted || timeAsked) && state != S_SETUP && WiFi.status() != WL_CONNECTED && now - lastWifiTry > 15000) {
    if (!wifiScanning) wifiStart();
  }

  // let the AMOLED rest when nobody is around
  if (state == S_HOME && settings.dimTen > 0 && !screenAsleep && !screenDim && now - lastActivity > (uint32_t)settings.dimTen * 10000UL) {
    screenDim = true;  // lower brightness, slower frames, everything else keeps running
    setBrightnessSafe(dimLevel());
  }
  if (state == S_HOME && settings.sleepMin > 0 && !screenAsleep && now - lastActivity > (uint32_t)settings.sleepMin * 60000UL) {
    screenAsleep = true;
    screenDim = false;
    setBrightnessSafe(0);
  }

  // draw at a steady pace
  if (!screenAsleep && now - lastFrame >= (screenDim ? 250UL : (uint32_t)FRAME_MS)) {
    lastFrame = now;
    uint32_t t0 = millis();
    drawFrame();
    if (state == S_PAY && payStage == 2 && !payQrDrawn) { payqr_draw(&payQr); payQrDrawn = true; }
    uint32_t dt = millis() - t0;
    drawSumMs += dt; drawN++;
    if (dt > drawMaxMs) drawMaxMs = dt;
    frame++;
  }
  delay(2);
}
