// Settings page on the local network: scan the QR code on the box and change everything from the phone.
#pragma once
#include <WebServer.h>
#include <ESPmDNS.h>

static WebServer webServer(80);
static bool webActive = false;
static volatile bool webWantWifi = false, webWantReset = false, webWantRestart = false, webChanged = false, webWantTest = false;
static uint32_t webRestartAt = 0;

static const char WEB_HTML[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>ZapBox settings</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#000;color:#dff0ff;font:16px/1.4 system-ui,sans-serif;padding:20px;max-width:480px;margin:auto}
h1{font:700 28px/1 system-ui,sans-serif;color:#f97316;margin:8px 0 6px}p{color:#94928c;margin:0 0 14px}
label{display:block;font:600 12px system-ui,sans-serif;color:#f97316;letter-spacing:.08em;margin:16px 0 5px}
input,select{width:100%;padding:12px;background:#111;border:1px solid #28282d;border-radius:6px;color:#dff0ff;font:16px system-ui,sans-serif}
input[type=range]{padding:0;height:34px}input:focus,select:focus{outline:none;border-color:#f97316}
button{width:100%;margin-top:14px;padding:14px;background:#f97316;border:0;border-radius:6px;color:#000;font:700 16px system-ui,sans-serif;letter-spacing:.06em}
button.g{background:#111;color:#dff0ff;border:1px solid #28282d}button.r{background:#111;color:#ff3b30;border:1px solid #ff3b30}
small{display:block;color:#94928c;margin-top:4px}.err{color:#ff3b30;margin-top:12px}.ok{color:#22c55e;margin-top:12px}
.stats{display:flex;gap:10px;margin:10px 0 4px}.stats div{flex:1;background:#111;border:1px solid #28282d;border-radius:6px;padding:10px}.stats b{display:block;color:#f97316;font-size:20px}
form{margin:0}hr{border:0;border-top:1px solid #28282d;margin:22px 0 4px}
</style></head><body>
<h1>ZapBox</h1><p>Settings for your zap box. Version %VER%.</p>
%MSG%
<div class="stats"><div><b>%SATS%</b>sats</div><div><b>%ZAPS%</b>zaps</div></div>
<form method="post" action="/save">
<label>NOSTR NPUB</label><input name="npub" value="%NPUB%" maxlength="70" required>
<small>Zaps sent to this key light up the box. Changing it restarts the box.</small>
<label>LIGHTNING ADDRESS</label><input name="addr" value="%ADDR%" maxlength="78" required>
<label>CHARACTER</label><select name="icon">%ICONS%</select>
<label>BRIGHTNESS</label><input type="range" name="bri" min="10" max="255" value="%BRI%">
<label>VOLUME</label><input type="range" name="vol" min="0" max="100" value="%VOL%">
<label>SCREEN SLEEP</label><select name="slp">%SLP%</select>
<button>SAVE</button></form>
<hr>
<label>SAVED WI-FI NETWORKS</label>
%NETS%
<form method="post" action="/wifi-add">
<input name="ssid" placeholder="Network name, or your phone hotspot" maxlength="32" required style="margin-top:12px">
<input name="pass" type="password" placeholder="Password" maxlength="64" style="margin-top:8px">
<button class="g">ADD NETWORK</button></form>
<small>The box remembers up to 5 networks. It joins the first one it can find, the one used last comes first. A network you add is kept, the old ones stay saved.</small>
<small>To use your phone as a hotspot: switch on the hotspot on your phone, choose 2.4 GHz (on an iPhone turn on Maximize Compatibility), then add its name and password here. The box has internet through your phone when the other networks are out of reach.</small>
<hr>
<form method="post" action="/test"><button class="g">SEND A TEST ZAP</button></form>
<form method="post" action="/wifi" onsubmit="return confirm('Change the Wi-Fi network? The box opens its setup page.')"><button class="g">CHANGE WI-FI NETWORK</button></form>
<form method="post" action="/reset" onsubmit="return confirm('Erase all settings on the box?')"><button class="r">FACTORY RESET</button></form>
</body></html>)HTML";

static String htmlEsc(const char *s) {
  String o;
  for (; *s; s++) {
    if (*s == '<') o += "&lt;"; else if (*s == '>') o += "&gt;"; else if (*s == '&') o += "&amp;"; else if (*s == '"') o += "&quot;"; else o += *s;
  }
  return o;
}

static String webPage(const char *msg, bool good) {
  String h = FPSTR(WEB_HTML);
  h.replace("%VER%", FW_VERSION);
  h.replace("%MSG%", msg && msg[0] ? String(good ? "<div class=\"ok\">" : "<div class=\"err\">") + msg + "</div>" : String(""));
  h.replace("%SATS%", String((unsigned long)totalSats));
  h.replace("%ZAPS%", String((unsigned long)zapCount));
  h.replace("%NPUB%", settings.npub);
  h.replace("%ADDR%", settings.addr);
  String ic;
  for (int i = 0; i < PX_CHAR_N; i++) ic += String("<option value=\"") + i + "\"" + (i == settings.icon ? " selected" : "") + ">" + PX_CHAR_NAMES[i] + "</option>";
  h.replace("%ICONS%", ic);
  h.replace("%BRI%", String(settings.bright));
  h.replace("%VOL%", String(settings.vol));
  static const uint8_t opts[] = {0, 5, 15, 30, 60};
  String sl;
  for (uint8_t o : opts) sl += String("<option value=\"") + o + "\"" + (o == settings.sleepMin ? " selected" : "") + ">" + (o ? String(o) + " minutes" : String("Never")) + "</option>";
  h.replace("%SLP%", sl);
  String nets;
  String cur = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
  for (int i = 0; i < wnetN; i++) {
    nets += String("<form method=\"post\" style=\"display:flex;gap:8px;align-items:center;margin-top:8px\"><input type=\"hidden\" name=\"i\" value=\"") + i +
            "\"><span style=\"flex:1;word-break:break-all\">" + htmlEsc(wnets[i].ssid) + (cur == wnets[i].ssid ? "<small>connected</small>" : "") +
            "</span><button class=\"g\" style=\"width:auto;margin:0;padding:10px 12px\" formaction=\"/wifi-use\">USE</button>" +
            (wnetN > 1 ? "<button class=\"r\" style=\"width:auto;margin:0;padding:10px 12px\" formaction=\"/wifi-forget\">FORGET</button>" : "") + "</form>";
  }
  h.replace("%NETS%", nets);
  return h;
}

static void webStart() {
  if (webActive) return;
  MDNS.begin("zapbox");
  MDNS.addService("http", "tcp", 80);
  webServer.on("/", HTTP_GET, []() { webServer.send(200, "text/html", webPage("", true)); });
  webServer.on("/save", HTTP_POST, []() {
    String npub = webServer.arg("npub"), addr = webServer.arg("addr");
    npub.trim(); addr.trim();
    char hex[65];
    if (!npub_to_hex(npub.c_str(), hex)) { webServer.send(200, "text/html", webPage("That npub does not look right. It starts with npub1.", false)); return; }
    if (addr.length() < 3) { webServer.send(200, "text/html", webPage("Enter a lightning address.", false)); return; }
    bool npubChanged = strcmp(npub.c_str(), settings.npub) != 0;
    strlcpy(settings.npub, npub.c_str(), sizeof settings.npub);
    strlcpy(settings.addr, addr.c_str(), sizeof settings.addr);
    int ic = webServer.arg("icon").toInt();
    settings.icon = (uint8_t)((ic < 0 ? 0 : ic) % PX_CHAR_N);
    int b = webServer.arg("bri").toInt(), v = webServer.arg("vol").toInt(), sl = webServer.arg("slp").toInt();
    settings.bright = (uint8_t)(b < 10 ? 10 : (b > 255 ? 255 : b));
    settings.vol = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v));
    settings.sleepMin = (uint8_t)(sl < 0 ? 0 : (sl > 240 ? 240 : sl));
    webChanged = true;
    if (npubChanged) {
      webWantRestart = true;
      webRestartAt = millis() + 1500;
      webServer.send(200, "text/html", webPage("Saved. The box restarts to follow the new npub.", true));
    } else webServer.send(200, "text/html", webPage("Saved.", true));
  });
  webServer.on("/wifi-add", HTTP_POST, []() {
    String ssid = webServer.arg("ssid"), pass = webServer.arg("pass");
    if (!ssid.length() || ssid.length() > 32) { webServer.send(200, "text/html", webPage("Enter the network name.", false)); return; }
    wifiAdd(ssid.c_str(), pass.c_str());
    webServer.send(200, "text/html", webPage("Network saved. The box uses it when the other networks are out of reach. Tap USE to join it now.", true));
  });
  webServer.on("/wifi-use", HTTP_POST, []() {
    int i = webServer.arg("i").toInt();
    if (i < 0 || i >= wnetN) { webServer.send(200, "text/html", webPage("Unknown network.", false)); return; }
    String n = wnets[i].ssid;
    webServer.send(200, "text/html", "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><body style='background:#000;color:#dff0ff;font:18px system-ui;padding:30px'>"
      "<h2 style='color:#f97316'>Joining " + htmlEsc(n.c_str()) + "</h2>The box switches Wi-Fi now. This page stops working until your phone is on the same network. Look at the box.</body>");
    webJoinIdx = i;
  });
  webServer.on("/wifi-forget", HTTP_POST, []() {
    int i = webServer.arg("i").toInt();
    if (wnetN <= 1) { webServer.send(200, "text/html", webPage("The last network cannot be forgotten.", false)); return; }
    wifiForget(i);
    webServer.send(200, "text/html", webPage("Network forgotten.", true));
  });
  webServer.on("/test", HTTP_POST, []() { webWantTest = true; webServer.send(200, "text/html", webPage("Test zap sent. Look at the box.", true)); });
  webServer.on("/wifi", HTTP_POST, []() {
    webServer.send(200, "text/html", "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><body style='background:#000;color:#dff0ff;font:18px system-ui;padding:30px'>"
      "<h2 style='color:#f97316'>Wi-Fi setup</h2>Join the ZapBox network shown on the box, then open the page it offers.</body>");
    webWantWifi = true;
  });
  webServer.on("/reset", HTTP_POST, []() {
    webServer.send(200, "text/html", "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><body style='background:#000;color:#dff0ff;font:18px system-ui;padding:30px'>"
      "<h2 style='color:#f97316'>Reset</h2>The box is erasing its settings and restarting.</body>");
    webWantReset = true;
  });
  webServer.begin();
  webActive = true;
}

static void webLoop() { if (webActive) webServer.handleClient(); }

static void webStop() {
  if (!webActive) return;
  webServer.stop();
  MDNS.end();
  webActive = false;
}
