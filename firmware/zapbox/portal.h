// Wi-Fi by phone: a small access point with a captive portal. Styled like the BlockBot page.
#pragma once
#include <WebServer.h>
#include <DNSServer.h>

static const char PORTAL_HTML[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>ZapBox setup</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#000;color:#dff0ff;font:16px/1.4 system-ui,sans-serif;padding:20px;max-width:480px;margin:auto}
h1{display:flex;align-items:center;gap:12px;font:700 28px/1 system-ui,sans-serif;color:#f97316;margin:8px 0 6px}h1 svg{width:36px;height:36px;shape-rendering:crispEdges}
p{color:#94928c;margin:0 0 18px}label{display:block;font:600 12px system-ui,sans-serif;color:#f97316;letter-spacing:.08em;margin:14px 0 5px}
input,select{width:100%;padding:12px;background:#111;border:1px solid #28282d;border-radius:6px;color:#dff0ff;font:16px system-ui,sans-serif}
input:focus,select:focus{outline:none;border-color:#f97316}
button{width:100%;margin-top:22px;padding:14px;background:#f97316;border:0;border-radius:6px;color:#000;font:700 16px system-ui,sans-serif;letter-spacing:.06em}
small{display:block;color:#94928c;margin-top:4px}.err{color:#ff3b30;margin-top:12px}
</style></head><body>
<h1><svg viewBox="0 0 26 26"><rect x="0" y="0" width="26" height="26" fill="#f97316"/><rect x="6" y="6" width="3" height="5" fill="#000"/><rect x="17" y="6" width="3" height="5" fill="#000"/><rect x="6" y="16" width="2" height="2" fill="#000"/><rect x="8" y="18" width="10" height="2" fill="#000"/><rect x="18" y="16" width="2" height="2" fill="#000"/></svg>ZapBox</h1><p>Set up your zap box. Takes one minute.</p>
<form method="post" action="/save">
<label>WI-FI NETWORK (2.4 GHZ)</label>
<select id="s" onchange="document.getElementById('n').value=this.value"><option value="">scanning...</option></select>
<input id="n" name="ssid" placeholder="or type the network name" required maxlength="32">
<label>WI-FI PASSWORD</label><input name="pass" type="password" maxlength="64">
<label>YOUR NOSTR NPUB</label><input name="npub" placeholder="npub1..." required maxlength="70" value="%NPUB%">
<small>Zaps sent to this key light up the box.</small>
<label>LIGHTNING ADDRESS</label><input name="addr" placeholder="you@wallet.com" required maxlength="78" value="%ADDR%">
<small>Shown as a QR code so people can zap you.</small>
%ERR%
<button>SAVE AND START</button></form>
<script>fetch('/scan').then(r=>r.json()).then(l=>{var s=document.getElementById('s');s.innerHTML='<option value="">pick a network</option>';
l.forEach(function(x){var o=document.createElement('option');o.value=x;o.textContent=x;s.appendChild(o)})}).catch(function(){})</script>
</body></html>)HTML";

static WebServer portalServer(80);
static DNSServer portalDns;
static bool portalActive = false;
static bool portalSaved = false;

static String portalPage(const char *err) {
  String h = FPSTR(PORTAL_HTML);
  h.replace("%NPUB%", settings.npub);
  h.replace("%ADDR%", settings.addr);
  h.replace("%ERR%", err && err[0] ? String("<div class=\"err\">") + err + "</div>" : String(""));
  return h;
}

static void portalStart(const char *apName) {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apName);
  delay(100);
  portalDns.start(53, "*", WiFi.softAPIP());
  portalSaved = false;
  portalServer.on("/", HTTP_GET, []() { portalServer.send(200, "text/html", portalPage("")); });
  portalServer.on("/scan", HTTP_GET, []() {
    int n = WiFi.scanNetworks();
    String j = "[";
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i);
      if (!s.length()) continue;
      s.replace("\\", "\\\\"); s.replace("\"", "\\\"");
      if (j.length() > 1) j += ",";
      j += "\"" + s + "\"";
    }
    j += "]";
    portalServer.send(200, "application/json", j);
  });
  portalServer.on("/save", HTTP_POST, []() {
    String ssid = portalServer.arg("ssid"), pass = portalServer.arg("pass");
    String npub = portalServer.arg("npub"), addr = portalServer.arg("addr");
    npub.trim(); addr.trim();
    char hex[65];
    if (!ssid.length() || ssid.length() > 32) { portalServer.send(200, "text/html", portalPage("Enter the Wi-Fi network name.")); return; }
    if (!npub_to_hex(npub.c_str(), hex)) { portalServer.send(200, "text/html", portalPage("That npub does not look right. It starts with npub1.")); return; }
    if (addr.length() < 3) { portalServer.send(200, "text/html", portalPage("Enter a lightning address.")); return; }
    strlcpy(settings.ssid, ssid.c_str(), sizeof settings.ssid);
    strlcpy(settings.pass, pass.c_str(), sizeof settings.pass);
    strlcpy(settings.npub, npub.c_str(), sizeof settings.npub);
    strlcpy(settings.addr, addr.c_str(), sizeof settings.addr);
    portalServer.send(200, "text/html",
      "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><body style='background:#000;color:#dff0ff;font:18px system-ui;padding:30px'>"
      "<h2 style='color:#f97316;font-family:monospace'>SAVED</h2>Look at your ZapBox. It is joining your Wi-Fi now.</body>");
    portalSaved = true;
  });
  portalServer.onNotFound([]() {  // captive portal redirect
    portalServer.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
    portalServer.send(302, "text/plain", "");
  });
  portalServer.begin();
  portalActive = true;
}

static void portalLoop() {
  if (!portalActive) return;
  portalDns.processNextRequest();
  portalServer.handleClient();
}

static void portalStop() {
  if (!portalActive) return;
  portalServer.stop();
  portalDns.stop();
  WiFi.softAPdisconnect(true);
  portalActive = false;
}
