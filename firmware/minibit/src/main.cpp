// MiniBit 0.1: pixel-exact screens from the prototype, with tap and swipe navigation.
// Screens are pre-rendered RGB565 images in the "screens" flash partition (see tools/make_assets.py),
// tap targets come from src/hits.h (see tools/make_hits.py). Nothing is live yet (clock, timer, pet are static).
#include <Arduino.h>
#include <Wire.h>
#include <Arduino_GFX_Library.h>
#include <esp_partition.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <esp_task_wdt.h>
#include "hits.h"
#include "version.h"
SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // TLS and signing run in the web handler

#define PW 368            // panel is portrait 368 x 448
#define PH 448
#define STRIPE 16         // rows per transfer (CO5300 wants even-aligned windows)
#define LCD_CS 12
#define LCD_SCLK 11
#define LCD_SDIO0 4
#define LCD_SDIO1 5
#define LCD_SDIO2 6
#define LCD_SDIO3 7
#define I2C_SDA 15
#define I2C_SCL 14
#define EXP_ADDR 0x20     // XCA9554 I/O expander on board revision V2 (powers/reset display and touch)
#define TP_CST816 0x15    // touch on V2
#define TP_FT3168 0x38    // touch on the original revision

// Glass size: this board's panel is 368 x 448 (the image fills it). A larger 410 x 502 panel is selectable on the phone page.
static int PNL_W = 368, PNL_H = 448, GFX_W = 368, GFX_H = 448, OX = 0, OY = 0;
static void setPanel(bool big) {
  if (big) { PNL_W = 410; PNL_H = 502; GFX_W = 480; GFX_H = 520; } else { PNL_W = 368; PNL_H = 448; GFX_W = 368; GFX_H = 448; }
  OX = ((PNL_W - PW) / 2) & ~1; OY = ((PNL_H - PH) / 2) & ~1;      // even-aligned, the CO5300 needs that
}

static Arduino_DataBus *bus = nullptr;
static Arduino_CO5300 *gfx = nullptr;
static uint8_t tpAddr = 0;
static const uint8_t *screens = nullptr;
static uint16_t *stripe = nullptr;
static int cur = -1;
static int8_t stack_[16]; static int sp = 0;

static bool i2cProbe(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }
static void i2cWrite(uint8_t a, uint8_t r, uint8_t v) { Wire.beginTransmission(a); Wire.write(r); Wire.write(v); Wire.endTransmission(); }

static bool FLIP = true;                   // turned 180 degrees: USB-C and buttons below the screen
static void blit(int x, int y, uint16_t *b, int w, int h) {
  if (FLIP) {                                // reversing all pixels of the block turns it 180 degrees
    size_t n = (size_t)w * h;
    for (size_t i = 0; i < n / 2; i++) { uint16_t t = b[i]; b[i] = b[n - 1 - i]; b[n - 1 - i] = t; }
    x = PNL_W - x - w; y = PNL_H - y - h;
  }
  gfx->draw16bitRGBBitmap(x, y, b, w, h);
}
static void drawScreen(int i) {
  const uint16_t *src = (const uint16_t *)(screens + (size_t)i * PW * PH * 2);
  for (int y = 0; y < PH; y += STRIPE) {
    memcpy(stripe, src + (size_t)y * PW, PW * STRIPE * 2);
    blit(OX, OY + y, stripe, PW, STRIPE);
  }
}

static void show(int i);
#include "live.h"
static void go(int i);
#include "games.h"
#include "nostr.h"
// ---- Wi-Fi setup, the same way as POWout: MiniBit opens its own hotspot, the phone joins it by QR code and the
// ---- password is typed on a web page on the phone (not on the tiny screen).
#define AP_NAME "MiniBit-setup"
static Preferences prefs;
static WebServer web(80); static DNSServer dns;
static bool apOn = false, routesSet = false, webOn = false;
static volatile bool credsIn = false;
static char selSsid[33] = "", selPass[65] = "";
static int wifiState = 0;                 // 0 idle, 1 connecting, 2 connected, 3 failed
static uint32_t connT0 = 0;
static String netOptions;                 // <option> list of networks seen before the hotspot opened

static String esc(const char *t) { String o; for (; *t; t++) { if (*t == '&') o += "&amp;"; else if (*t == '<') o += "&lt;"; else if (*t == '"') o += "&quot;"; else o += *t; } return o; }
static void scanForForm() {
  netOptions = "";
  int n = WiFi.scanNetworks(), shown = 0;
  for (int i = 0; i < n && shown < 12; i++) {
    String id = WiFi.SSID(i); if (id.length() == 0) continue;
    String e = esc(id.c_str());
    if (netOptions.indexOf("\"" + e + "\"") >= 0) continue;
    netOptions += "<option value=\"" + e + "\">"; shown++;
  }
  WiFi.scanDelete();
}
// ---- phone pages, styled like the MiniBit screens (dark, cyan, rounded cards)
static String pgHead(const String &sub) {
  String h = F("<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><meta name=theme-color content='#050608'><title>MiniBit</title><style>"
    "*{box-sizing:border-box}body{margin:0;background:#050608;color:#dce9ff;font-family:Inter,system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}"
    ".w{max-width:440px;margin:0 auto;padding:30px 20px 40px}.top{display:flex;align-items:center;gap:16px}"
    ".eyes{display:flex;gap:10px;background:#11161f;border:1px solid #28344a;border-radius:22px;padding:14px 18px}"
    ".eyes i{display:block;width:12px;height:34px;border-radius:7px;background:#46e6ff;box-shadow:0 0 14px #46e6ff88;animation:b 5s infinite}"
    "@keyframes b{0%,92%,100%{transform:scaleY(1)}95%{transform:scaleY(.08)}}"
    "h1{margin:0;font-size:28px;letter-spacing:.2px}.sub{font-family:ui-monospace,Menlo,Consolas,monospace;font-size:12px;color:#7c8ba5;margin:4px 0 0}"
    ".card{background:#11161f;border:1px solid #28344a;border-radius:22px;padding:18px;margin:22px 0 0}"
    ".card h2{margin:0 0 12px;font:500 12px ui-monospace,Menlo,Consolas,monospace;letter-spacing:.12em;text-transform:uppercase;color:#7c8ba5}"
    ".row{display:flex;justify-content:space-between;gap:12px;padding:10px 0;border-top:1px solid #1d2635;font-size:15px}.row:first-of-type{border:0}.row span:first-child{color:#7c8ba5}.row span:last-child{text-align:right;word-break:break-all}"
    "label{display:block;font-size:13px;color:#7c8ba5;margin:0 0 6px}"
    "input{width:100%;background:#0a0e14;border:1px solid #28344a;border-radius:14px;color:#dce9ff;font-size:17px;padding:14px;margin:0 0 14px;outline:0}input:focus{border-color:#46e6ff}"
    "button,.btn{display:block;width:100%;text-align:center;text-decoration:none;border:0;border-radius:999px;background:#46e6ff;color:#050608;font-weight:700;font-size:17px;padding:15px;cursor:pointer}"
    ".ok{color:#5be584}.warn{color:#f9e94e}.hint{font-size:13px;line-height:1.5;color:#7c8ba5;margin:14px 0 0}.hint a{color:#46e6ff}"
    ".big{font-size:44px;text-align:center;margin:4px 0 8px}.c{text-align:center}.foot{margin-top:28px;text-align:center;font:12px ui-monospace,Menlo,Consolas,monospace;color:#3d4a62}"
    ".dots span{display:inline-block;width:10px;height:10px;margin:0 4px;border-radius:50%;background:#f7931a;animation:p 1.2s infinite}.dots span:nth-child(2){animation-delay:.2s}.dots span:nth-child(3){animation-delay:.4s}"
    "@keyframes p{0%,80%,100%{opacity:.25}40%{opacity:1}}</style></head><body><div class=w><div class=top><div class=eyes><i></i><i></i></div><div><h1>MiniBit</h1><div class=sub>");
  h += sub; h += F("</div></div></div>");
  return h;
}
static String pgTail() { return F("<div class=foot>BitPopArt &middot; MiniBit</div></div></body></html>"); }

static const char NOSTR_JS[] PROGMEM = R"JS(
const m=document.getElementById('nmsg');const say=t=>m.textContent=t;
const cb=location.origin+'/npub?r=';
document.getElementById('amber').href='nostrsigner:?compressionType=none&returnType=signature&type=get_public_key&appName=MiniBit&callbackUrl='+encodeURIComponent(cb);
document.getElementById('amber').onclick=()=>say('Approve in Amber, you come back here when done.');
const save=pk=>{location.href='/npub?r='+pk};
const cl=document.getElementById('clave');cl.textContent='Preparing Clave link ...';
(async()=>{
  try{
    let nt=null;const srcs=['https://esm.sh/nostr-tools@2.10.4?bundle','https://cdn.jsdelivr.net/npm/nostr-tools@2.10.4/+esm','https://esm.run/nostr-tools@2.10.4','https://esm.sh/nostr-tools@2.10.4'];
    for(const u of srcs){try{nt=await import(u);if(nt&&nt.nip44)break;nt=null;}catch(_){}}
    if(!nt){cl.textContent='Clave needs internet on your phone';say('Could not load the Nostr library. Use the paste option below, or check your internet connection.');return;}
    const sk=nt.generateSecretKey(),pk=nt.getPublicKey(sk);
    const rel='wss://relay.nsec.app',sec=Math.random().toString(36).slice(2,12);
    let signer=null,want=null,ws=null;
    const send=async(method,params)=>{const ck=nt.nip44.getConversationKey(sk,signer);const id=Math.random().toString(36).slice(2);
      const ev=nt.finalizeEvent({kind:24133,created_at:Math.floor(Date.now()/1000),tags:[['p',signer]],content:nt.nip44.encrypt(JSON.stringify({id,method,params}),ck)},sk);
      ws.send(JSON.stringify(['EVENT',ev]));return id;};
    const open=()=>{
      ws=new WebSocket(rel);
      ws.onopen=()=>ws.send(JSON.stringify(['REQ','c',{kinds:[24133],'#p':[pk],since:Math.floor(Date.now()/1000)-60}]));
      ws.onmessage=async x=>{
        const d=JSON.parse(x.data);if(d[0]!=='EVENT')return;const ev=d[2];
        try{
          const r=JSON.parse(nt.nip44.decrypt(ev.content,nt.nip44.getConversationKey(sk,ev.pubkey)));
          if(!signer&&(r.result===sec||r.result==='ack')){signer=ev.pubkey;want=await send('get_public_key',[]);say('Connected, asking for your public key ...');}
          else if(signer&&r.id===want&&/^[0-9a-f]{64}$/.test(r.result||'')){ws.close();save(r.result);}
        }catch(_){}
      };
      ws.onerror=()=>say('Could not reach the relay. Check your internet connection.');
    };
    open();
    document.addEventListener('visibilitychange',()=>{if(!document.hidden&&(!ws||ws.readyState>1))open();});
    cl.href='nostrconnect://'+pk+'?relay='+encodeURIComponent(rel)+'&secret='+sec+'&name=MiniBit&perms=get_public_key';
    cl.textContent='Connect with Clave (iOS)';
    cl.onclick=()=>say('Approve in Clave, then come back to this page. If nothing happens, use the paste option below.');
  }catch(err){cl.textContent='Clave connect failed';say('Something went wrong: '+err.message);}
})();
)JS";
static int b32v(char c) { const char *cs = "qpzry9x8gf2tvdw0s3jn54khce6mua7l"; const char *p = strchr(cs, c); return (p && c) ? (int)(p - cs) : -1; }
static bool npubToHex(const String &s, char *out) {   // bech32 npub1... -> 64 hex chars
  if (!s.startsWith("npub1") || s.length() != 63) return false;
  uint8_t v[64]; int n = 0;
  for (int i = 5; i < 58; i++) { int x = b32v(s[i]); if (x < 0) return false; v[n++] = x; }
  uint32_t acc = 0; int bits = 0, o = 0; uint8_t by[34];
  for (int i = 0; i < n; i++) { acc = (acc << 5) | v[i]; bits += 5; if (bits >= 8) { bits -= 8; if (o < 34) by[o++] = (acc >> bits) & 255; } }
  if (o < 32) return false;
  for (int i = 0; i < 32; i++) sprintf(out + i * 2, "%02x", by[i]);
  return true;
}
static bool zapRestart = false;
static void handleNostrTest() {
  bool po = web.arg("p") == "1";
  NostrResult r = nostrRun(!po);
  String h = pgHead("nostr test");
  h += F("<div class=card><h2>"); h += po ? F("Profile") : F("Signed note"); h += F("</h2>");
  h += F("<div class=row><span>Name</span><span>"); h += esc(r.name.c_str()); h += F("</span></div>");
  h += F("<div class=row><span>Profile published</span><span class="); h += r.profileOk ? F("ok>yes") : F("warn>no"); h += F("</span></div>");
  h += F("<div class=row><span>Signer check</span><span class="); h += r.selfOk ? F("ok>passed") : F("warn>failed"); h += F("</span></div>");
  h += F("<div class=row><span>Signed on device</span><span class="); h += r.signedOk ? F("ok>yes") : F("warn>no"); h += F("</span></div>");
  if (!po) { h += F("<div class=row><span>Relay verified</span><span class="); h += r.relayOk ? F("ok>yes") : F("warn>no"); h += F("</span></div>"); }
  if (r.relay.length()) { h += F("<div class=row><span>Relay</span><span>"); h += r.relay; h += F("</span></div>"); }
  if (r.npub.length()) { h += F("<p class=hint style='word-break:break-all'><b>Device account</b><br>"); h += r.npub; h += F("</p>"); }
  if (r.id.length()) { h += F("<p class=hint style='word-break:break-all'><b>Event id</b><br>"); h += r.id; h += F("</p>"); }
  if (r.answer.length()) { h += F("<p class=hint style='word-break:break-all'><b>Relay answer</b><br>"); h += r.answer; h += F("</p>"); }
  if (r.note.length()) { h += F("<p class=hint>"); h += r.note; h += F("</p>"); }
  if (r.err) { h += F("<p class=hint>Error code "); h += String(r.err); h += F("</p>"); }
  if (r.npub.length()) { h += F("<p style='margin:14px 0 0'><a class=btn href='https://njump.me/"); h += r.npub; h += F("'>Open the note on njump</a></p>"); }
  h += F("<p style='margin:10px 0 0'><a class=btn href='/' style='background:#28344a;color:#dce9ff'>Back</a></p></div>");
  h += pgTail();
  web.send(200, "text/html", h);
}
static void handlePost() {
  String t = web.arg("t"); t.trim();
  if (t.length() > 600) t = t.substring(0, 600);
  String h = pgHead("post a note");
  h += F("<div class=card><h2>Post a note</h2>");
  if (t.length() == 0) { h += F("<p class=hint>The note was empty.</p>"); }
  else {
    NostrResult r; if (WiFi.status() == WL_CONNECTED) { netPause = true; delay(900); r = nostrPostNote(t); netPause = false; } else r.note = "MiniBit has no Wi-Fi.";
    h += F("<div class=row><span>Posted</span><span class="); h += r.relayOk ? F("ok>yes") : F("warn>no"); h += F("</span></div>");
    if (r.relay.length()) { h += F("<div class=row><span>Relay</span><span>"); h += r.relay; h += F("</span></div>"); }
    if (r.note.length()) { h += F("<p class=hint>"); h += esc(r.note.c_str()); h += F("</p>"); }
    if (r.relayOk && r.npub.length()) { h += F("<p style='margin:14px 0 0'><a class=btn href='https://njump.me/"); h += r.npub; h += F("'>Open on njump</a></p>"); }
  }
  h += F("<p style='margin:10px 0 0'><a class=btn href='/' style='background:#28344a;color:#dce9ff'>Back</a></p></div>");
  h += pgTail();
  web.send(200, "text/html", h);
}
static void handleName() {
  String n = web.arg("n"); n.trim();
  String c; for (size_t i = 0; i < n.length() && c.length() < 24; i++) { char ch = n[i]; if (ch != '"' && ch != '\\' && (uint8_t)ch >= 32) c += ch; }
  if (c.length() == 0) c = "MiniBit";
  prefs.begin("minibit", false); prefs.putString("name", c); prefs.end();
  web.sendHeader("Location", "/nostrtest?p=1"); web.send(303, "text/plain", "");
}
static void handleNpub() {
  String r = web.arg("r"); r.trim(); r.toLowerCase();
  char hx[65]; bool ok = false;
  if (r.length() == 64) { ok = true; for (int i = 0; i < 64; i++) if (!isxdigit(r[i])) ok = false; if (ok) strcpy(hx, r.c_str()); }
  else if (r.startsWith("npub1")) ok = npubToHex(r, hx);
  if (ok) { prefs.begin("minibit", false); prefs.putString("zpk", hx); prefs.end(); }
  String h = pgHead("nostr account");
  h += F("<div class=card><div class=big>"); h += ok ? F("<span class=ok>&#10003;</span>") : F("<span class=warn>!</span>"); h += F("</div><div class=c><b>");
  h += ok ? F("Account connected") : F("Nothing received from the signer");
  h += F("</b></div><p class='hint c'>"); h += ok ? F("MiniBit restarts now and then shows the zaps sent to your account.") : F("Try again. Pick Amber on Android or Clave on iOS.");
  h += F("</p><p style='margin:18px 0 0'><a class=btn href='/'>Back</a></p></div>"); h += pgTail();
  web.send(200, "text/html", h);
  if (ok) zapRestart = true;
}
static void handleLn() {
  String a = web.arg("a"); a.trim(); a.toLowerCase(); if (a.startsWith("lightning:")) a = a.substring(10);
  int at = a.indexOf('@'); bool ok = at > 0 && a.indexOf('@', at + 1) < 0 && a.length() <= 60 && a.indexOf('.', at) > at + 1 && (int)a.length() > at + 4;
  for (size_t i = 0; ok && i < a.length(); i++) { char c = a[i]; if (!(isalnum((uint8_t)c) || c == '.' || c == '_' || c == '-' || c == '+' || c == '@')) ok = false; }
  if (!ok) {
    String h = pgHead("lightning address");
    h += F("<div class=card><div class=big><span class=warn>!</span></div><div class=c><b>That does not look like a Lightning address</b></div><p class='hint c'>It looks like name@domain.com. Copy it from your wallet and try again.</p><p style='margin:18px 0 0'><a class=btn href='/'>Back</a></p></div>"); h += pgTail();
    web.send(200, "text/html", h); return;
  }
  prefs.begin("minibit", false); prefs.putString("ln", a); prefs.end();
  web.sendHeader("Location", "/nostrtest?p=1"); web.send(303, "text/plain", "");     // publishes the profile again, now with the new address
}
static void handleKeyPage() {
  prefs.begin("minibit", true); bool has = prefs.getString("gkey", "").length() > 10; bool hasQ = prefs.getString("qkey", "").length() > 10; prefs.end();
  int rssi = WiFi.RSSI();
  String h = pgHead(String("firmware ") + FW_VERSION + " &middot; minibit.local");
  h += F("<div class=card><h2>Status</h2><div class=row><span>Wi-Fi</span><span>"); h += esc(WiFi.SSID().c_str());
  h += F("</span></div><div class=row><span>Signal</span><span>"); h += rssi > -60 ? "strong" : (rssi > -75 ? "good" : "weak");
  h += F("</span></div><div class=row><span>Address</span><span>"); h += WiFi.localIP().toString();
  h += F("</span></div><div class=row><span>Speech to text</span><span>"); h += (has || hasQ) ? (hasQ ? F("<b class=ok>Groq key saved</b>") : F("<b class=ok>Gemini key saved</b>")) : F("<b class=warn>key needed</b>");
  h += F("</span></div></div><div class=card><h2>Voice notes</h2><form method=POST action=/setkey><label>Groq API key (Whisper, fastest, used first)</label>"
         "<input name=gq type=password autocapitalize=none autocorrect=off autocomplete=off placeholder='gsk_...'>"
         "<label>Gemini API key (backup)</label>"
         "<input name=key type=password autocapitalize=none autocorrect=off autocomplete=off placeholder='AIza...'>"
         "<button>Save</button></form><p class=hint>Free keys: <a href='https://console.groq.com/keys'>console.groq.com/keys</a> and <a href='https://aistudio.google.com/apikey'>aistudio.google.com/apikey</a>. One of them is enough, leave a field empty to keep what is saved. "
         "Then hold the button on the MiniBit Note screen and say your note. Notes are posted from the MiniBit account.</p></div>");
  h += F("<div class=card><h2>Lightning address</h2><form method=GET action=/ln><label>Used for the Pay QR on MiniBit and as the zap address on the Nostr profile</label>"
         "<input name=a autocapitalize=none autocorrect=off autocomplete=off value='"); h += esc(lnAddr().c_str());
  h += F("'><button>Save address</button></form><p class=hint>For zaps on Nostr the address must support Nostr zaps (for example Wallet of Satoshi, Alby, Coinos or Strike). Saving also updates the MiniBit Nostr profile.</p></div>");
  prefs.begin("minibit", true); String np = prefs.getString("zpk", ""); prefs.end();
  h += F("<div class=card><h2>Nostr account</h2>");
  if (np.length() == 64) { h += F("<div class=row><span>Zaps for</span><span class=ok>"); h += np.substring(0, 8); h += F("...</span></div>"); }
  else h += F("<div class=row><span>Zaps for</span><span class=warn>bitpopart (default)</span></div>");
  h += F("<p class=hint style='margin:0 0 14px'>Connect with a signer app. MiniBit only reads your public key and shows your incoming zaps. Your private key never leaves the signer.</p>"
         "<a class=btn id=amber href='#'>Connect with Amber (Android)</a><div style='height:10px'></div>"
         "<a class=btn id=clave href='#' style='background:#a77bff'>Connect with Clave (iOS)</a>"
         "<p class=hint id=nmsg></p><form method=GET action=/npub style='margin-top:16px'><label>Or paste your npub</label><input name=r placeholder='npub1...' autocapitalize=none autocorrect=off><button style='background:#28344a;color:#dce9ff'>Use this account</button></form></div><script type=module>");
  h += FPSTR(NOSTR_JS);
  h += F("</script>");
  h += F("<div class=card><h2>Post a note</h2><form method=GET action=/post><label>Type or dictate with your phone keyboard</label><textarea name=t rows=4 maxlength=600 style='width:100%;box-sizing:border-box;padding:12px;border-radius:12px;border:1px solid #28344a;background:#0f1620;color:#dce9ff;font:inherit'></textarea>"
         "<button>Post from MiniBit</button></form><p class=hint>Posted from the MiniBit account, signed on the device. Works without the Gemini key.</p></div>");
  h += F("<div class=card><h2>Name your MiniBit</h2><form method=GET action=/name><label>Name</label><input name=n maxlength=24 autocapitalize=words value='"); h += esc(nName().c_str());
  h += F("'><button>Save and publish profile</button></form><p class=hint>The name and the MiniBit picture become the profile of the MiniBit's own Nostr account. Your own Nostr profile stays as it is.</p></div>");
  h += F("<div class=card><h2>Nostr on MiniBit</h2><p class=hint style='margin:0 0 14px'>MiniBit holds its own Nostr key. This test signs a note on the device, publishes it to a relay over a WebSocket and checks that the relay accepts the signature.</p>"
         "<a class=btn href='/nostrtest'>Sign and publish a test note</a></div>");
  h += F("<div class=card><h2>Screen size</h2><div class=row><span>Now</span><span>"); h += String(PNL_W) + "x" + PNL_H;
  h += F("</span></div><p class=hint style='margin:0 0 14px'>If the picture looks sheared or cut off, pick the size of your glass. MiniBit restarts after you choose.</p>"
         "<a class=btn href='/pnl?m=0'>368 x 448 (standard)</a><div style='height:10px'></div><a class=btn href='/pnl?m=1' style='background:#28344a;color:#dce9ff'>410 x 502 (larger glass)</a></div>");
  h += F("<div class=card><h2>Orientation</h2><div class=row><span>Now</span><span>"); h += FLIP ? F("USB-C and buttons below") : F("USB-C and buttons above");
  h += F("</span></div><p class=hint style='margin:0 0 14px'>Turn the picture 180 degrees. MiniBit restarts after you choose.</p>"
         "<a class=btn href='/rot?m=1'>Buttons below the screen</a><div style='height:10px'></div><a class=btn href='/rot?m=0' style='background:#28344a;color:#dce9ff'>Buttons above the screen</a></div>");
  h += pgTail();
  web.send(200, "text/html", h);
}
static void handleRot() {
  prefs.begin("minibit", false); prefs.putUChar("flip", web.arg("m") == "0" ? 0 : 1); prefs.end();
  String h = pgHead("orientation");
  h += F("<div class=card><div class=big><span class=ok>&#10003;</span></div><div class=c><b>Saved</b></div><p class='hint c'>MiniBit restarts now.</p><p style='margin:18px 0 0'><a class=btn href='/'>Back</a></p></div>"); h += pgTail();
  web.send(200, "text/html", h);
  zapRestart = true;
}
static void handlePanel() {
  prefs.begin("minibit", false); prefs.putUChar("pnl", web.arg("m") == "1" ? 1 : 0); prefs.end();
  String h = pgHead("screen size");
  h += F("<div class=card><div class=big><span class=ok>&#10003;</span></div><div class=c><b>Saved</b></div><p class='hint c'>MiniBit restarts now.</p><p style='margin:18px 0 0'><a class=btn href='/'>Back</a></p></div>"); h += pgTail();
  web.send(200, "text/html", h);
  zapRestart = true;
}
static void handleSetKey() {
  String k = web.arg("key"), q = web.arg("gq"); k.trim(); q.trim();
  bool okG = k.length() > 10 && k.length() < 120, okQ = q.length() > 10 && q.length() < 160;
  bool ok = okG || okQ;
  if (ok) { prefs.begin("minibit", false); if (okG) prefs.putString("gkey", k); if (okQ) prefs.putString("qkey", q); prefs.end(); }
  String h = pgHead("voice setup");
  h += F("<div class=card><div class=big>"); h += ok ? F("<span class=ok>&#10003;</span>") : F("<span class=warn>!</span>"); h += F("</div><div class=c><b>");
  h += ok ? F("Key saved") : F("That does not look like a key");
  h += F("</b></div><p class='hint c'>"); h += ok ? F("Now hold the button on the MiniBit Note screen and say your note.") : F("Copy the whole key and try again.");
  h += F("</p><p style='margin:18px 0 0'><a class=btn href='/'>Back</a></p></div>"); h += pgTail();
  web.send(200, "text/html", h);
}
static void handleRoot() {
  if (!apOn) { handleKeyPage(); return; }
  String h = pgHead("Wi-Fi setup");
  h += F("<div class=card><h2>Connect to Wi-Fi</h2><form method=POST action=/save><label>Network name</label>"
         "<input name=ssid list=nets autocapitalize=none autocorrect=off placeholder='your Wi-Fi'><datalist id=nets>");
  h += netOptions;
  h += F("</datalist><label>Password</label><input name=pass type=password placeholder='Wi-Fi password'><button>Connect MiniBit</button></form>"
         "<p class=hint>Your password only goes to the MiniBit, nowhere else.</p></div>");
  h += pgTail();
  web.send(200, "text/html", h);
}
static void handleSave() {
  strncpy(selSsid, web.arg("ssid").c_str(), 32); selSsid[32] = 0;
  strncpy(selPass, web.arg("pass").c_str(), 64); selPass[64] = 0;
  String h = pgHead("Wi-Fi setup");
  h += F("<div class=card><div class='dots c' style='margin:10px 0 18px'><span></span><span></span><span></span></div><div class=c><b>Connecting ...</b></div>"
         "<p class='hint c'>Look at your MiniBit. When it says connected, open <b>minibit.local</b> on this phone (same Wi-Fi) to set up voice.</p></div>");
  h += pgTail();
  web.send(200, "text/html", h);
  credsIn = true;
}
static void setRoutes() {
  if (routesSet) return;
  web.on("/", HTTP_GET, handleRoot); web.on("/save", HTTP_POST, handleSave); web.on("/setkey", HTTP_POST, handleSetKey); web.on("/npub", HTTP_GET, handleNpub); web.on("/pnl", HTTP_GET, handlePanel); web.on("/rot", HTTP_GET, handleRot); web.on("/nostrtest", HTTP_GET, handleNostrTest); web.on("/name", HTTP_GET, handleName); web.on("/ln", HTTP_GET, handleLn); web.on("/post", HTTP_GET, handlePost); web.onNotFound(handleRoot); routesSet = true;
}
static void startPortal() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA); WiFi.disconnect();
  scanForForm();
  WiFi.softAP(AP_NAME);
  dns.start(53, "*", WiFi.softAPIP());
  if (webOn) { web.stop(); webOn = false; }
  setRoutes();
  web.begin(); apOn = true; credsIn = false; wifiState = 0;
  Serial.printf("Setup portal on, ip %s\n", WiFi.softAPIP().toString().c_str());
}
static void stopPortal() {
  if (!apOn) return;
  web.stop(); dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); apOn = false;
}
static void wifiLoop() {
  static uint32_t lastTry = 0;
  if (!apOn && wifiState != 1 && WiFi.status() != WL_CONNECTED && millis() - lastTry > 30000) {      // saved network: keep trying to reconnect
    lastTry = millis(); prefs.begin("minibit", true); String a = prefs.getString("ssid", ""), b = prefs.getString("pass", ""); prefs.end();
    if (a.length()) { WiFi.mode(WIFI_STA); WiFi.begin(a.c_str(), b.c_str()); }
  }
  if (apOn) { dns.processNextRequest(); web.handleClient(); }
  if (!apOn && WiFi.status() == WL_CONNECTED && !webOn) { setRoutes(); web.begin(); MDNS.begin("minibit"); MDNS.addService("http", "tcp", 80); webOn = true; }
  if (webOn && WiFi.status() != WL_CONNECTED) { web.stop(); webOn = false; }
  if (webOn) web.handleClient();
  if (zapRestart) { delay(1200); ESP.restart(); }
  if (credsIn) {
    credsIn = false; Serial.printf("Connecting to %s\n", selSsid);
    WiFi.begin(selSsid, selPass); wifiState = 1; connT0 = millis(); show(SCR_WIFIWAIT);
  }
  if (wifiState == 1) {
    if (WiFi.status() == WL_CONNECTED) {
      wifiState = 2; prefs.begin("minibit", false); prefs.putString("ssid", selSsid); prefs.putString("pass", selPass); prefs.end();
      delay(800); stopPortal(); show(SCR_WIFIOK);
    } else if (millis() - connT0 > 20000) { wifiState = 3; WiFi.disconnect(); show(SCR_WIFIFAIL); }
  }
}
static void wifiBoot() {                  // reconnect with the saved network, in the background
  prefs.begin("minibit", true); String a = prefs.getString("ssid", ""), b = prefs.getString("pass", ""); prefs.end();
  if (a.length()) { WiFi.mode(WIFI_STA); WiFi.begin(a.c_str(), b.c_str()); Serial.printf("Wi-Fi: reconnecting to %s\n", a.c_str()); }
}

// ---- scrolling menu: fixed header from the menu screen image, the list is a tall bitmap in the extras blob.
static int menuS = 0;                      // scroll offset in design pixels, 0 .. MENU_LIST_H - 320
#define MENU_VIEW 320
static void drawMenuHeader() {
  const uint16_t *src = (const uint16_t *)(screens + (size_t)SCR_MENU * PW * PH * 2);
  for (int y = 0; y < PH; y += STRIPE) {
    for (int r = 0; r < STRIPE; r++) memcpy(stripe + r * 48, src + (size_t)(y + r) * PW + MENU_VIEW, 48 * 2);
    blit(OX + MENU_VIEW, OY + y, stripe, 48, STRIPE);
  }
}
static void drawMenuList() {
  const uint16_t *lst = (const uint16_t *)(extrasBase + MENU_LIST_OFF);
  int start = MENU_LIST_H - MENU_VIEW - menuS;
  for (int y = 0; y < PH; y += STRIPE) {
    for (int r = 0; r < STRIPE; r++) memcpy(stripe + r * MENU_VIEW, lst + (size_t)(y + r) * MENU_LIST_H + start, MENU_VIEW * 2);
    blit(OX, OY + y, stripe, MENU_VIEW, STRIPE);
  }
}
static void go(int i);
static void menuTap(int dx, int dy) {
  int yc = dy - MENU_HDR_H + menuS, best = -1, bd = 1 << 30;
  for (int k = 0; k < N_MENU_ITEMS; k++) {
    const MItem &it = MENU_ITEMS[k];
    int ex = dx < it.x ? it.x - dx : (dx > it.x + it.w - 1 ? dx - (it.x + it.w - 1) : 0);
    int ey = yc < it.y ? it.y - yc : (yc > it.y + it.h - 1 ? yc - (it.y + it.h - 1) : 0);
    int d = ex * ex + ey * ey;
    if (d < bd) { bd = d; best = k; }
  }
  if (best >= 0 && bd <= 64 && MENU_ITEMS[best].to >= 0) go(MENU_ITEMS[best].to);
}

#include "zap.h"
#include "feed.h"
#include "voice.h"
#include "write.h"
#include "pay.h"
static void show(int i) {
  cur = i;
  if (i == SCR_MENU) { menuS = 0; drawMenuHeader(); drawMenuList(); } else drawScreen(i);
  liveOnShow(i);
  if (i == SCR_ZAP) drawZapNum();
  if (i == SCR_VOICE) voiceEnter(); else if (vBuf) { free(vBuf); vBuf = nullptr; vMode = 0; }
  if (i == SCR_NOSTR) nostrEnter();
  if (i == SCR_NFEED) feedEnter();
  if (i == SCR_NOTE) noteEnter();
  if (i == SCR_QR) payEnter();
  if (i >= SCR_WRITE && i <= SCR_WRITEE) writeEnter();
  if (i == SCR_FACE) faceDraw(); else if (i == SCR_GAME || i == SCR_GAME2) gameEnter();
  Serial.printf("screen %s\n", SCR_NAMES[i]);
  if (i == SCR_WIFIJOIN) startPortal();
  else if (i != SCR_WIFIWAIT && i != SCR_WIFIOK && apOn) stopPortal();
}
static bool wantJoin = false;
static void go(int i) { if (i == SCR_WIFIJOIN && !wantJoin && WiFi.status() == WL_CONNECTED) i = SCR_WIFIOK; if (i == cur) return; if (sp < 16) stack_[sp++] = cur; show(i); }
static void goBack() {
  int t = BACKS[cur];
  if (t >= 0) { sp = 0; show(t); return; }
  if (sp > 0) { show(stack_[--sp]); return; }
  show(SCR_HOME);
}
static void goHome() { sp = 0; show(SCR_HOME); }

// Touch: both controllers share the register layout (0x02 = touch count, then X/Y high+low).
static bool touchRead(int &x, int &y) {
  Wire.beginTransmission(tpAddr); Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)tpAddr, 5) != 5) return false;
  uint8_t n = Wire.read() & 0x0F, xh = Wire.read(), xl = Wire.read(), yh = Wire.read(), yl = Wire.read();
  if (n == 0 || n > 2) return false;
  x = ((xh & 0x0F) << 8) | xl; y = ((yh & 0x0F) << 8) | yl;
  return true;
}
// Panel pixel (px,py) to design coordinates (448 x 368 landscape).
static void toDesign(int px, int py, int &dx, int &dy) {
  if (FLIP) { px = (PW - 1) - px; py = (PH - 1) - py; }
#ifdef MB_FLIP
  dx = (PH - 1) - py; dy = px;           // USB-C on the left
#else
  dx = py; dy = (PW - 1) - px;           // USB-C on the right (default)
#endif
}

static bool hitAt(int dx, int dy, int pad) {
  for (int k = NHITS[cur] - 1; k >= 0; k--) {          // last one drawn wins
    const Hit &h = HITS[cur][k];
    if (dx >= h.x - pad && dx < h.x + h.w + pad && dy >= h.y - pad && dy < h.y + h.h + pad) {
      if (h.to == S_BACK) goBack(); else if (h.to == S_HOME) goHome(); else if (h.to >= 0) go(h.to);
      return true;
    }
  }
  return false;
}
static void tap(int dx, int dy) {
  if ((cur == SCR_GAME || cur == SCR_GAME2) && dy >= 44) { gameTap(dx, dy); return; }
  if (cur == SCR_MOODS && dy >= 44) { moodTap(dx, dy); return; }
  if (cur == SCR_MENU && dy >= MENU_HDR_H) { menuTap(dx, dy); return; }
  if (cur >= SCR_WRITE && cur <= SCR_WRITEE && dy >= 134) { writeTap(dx, dy); return; }
  if (cur == SCR_NOTE && dy >= 284) { notePress(dx >= 224); return; }
  if (cur == SCR_NFEED && dy >= 44) { feedTap(dx, dy); return; }
  if (cur == SCR_NOSTR && dy >= 270 && dy <= 340 && dx >= 100 && dx <= 348) { nostrPress(); return; }
  if (hitAt(dx, dy, 0)) return;
  // near miss: take the closest button within reach (a little more room along the top bar)
  int reach = dy < 48 ? 18 : 12, best = -1, bd = 1 << 30;
  for (int k = 0; k < NHITS[cur]; k++) {
    const Hit &h = HITS[cur][k];
    int ex = dx < h.x ? h.x - dx : (dx > h.x + h.w - 1 ? dx - (h.x + h.w - 1) : 0);
    int ey = dy < h.y ? h.y - dy : (dy > h.y + h.h - 1 ? dy - (h.y + h.h - 1) : 0);
    int d = ex * ex + ey * ey;
    if (d <= reach * reach && d < bd) { bd = d; best = k; }
  }
  if (best >= 0) { int to = HITS[cur][best].to; if (to == S_BACK) goBack(); else if (to == S_HOME) goHome(); else if (to >= 0) go(to); }
}

static void message(const char *l1, const char *l2) {
  gfx->fillScreen(0x0000); gfx->setTextColor(0xFFFF); gfx->setTextSize(2);
  gfx->setCursor(16, 180); gfx->println(l1); gfx->setCursor(16, 220); gfx->println(l2);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  { esp_task_wdt_config_t wc; wc.timeout_ms = 20000; wc.idle_core_mask = 0; wc.trigger_panic = true; esp_task_wdt_reconfigure(&wc); esp_task_wdt_add(NULL); }   // a hang restarts the device and the reason is shown
  Serial.printf("MiniBit firmware %s\n", FW_VERSION);
  Wire.begin(I2C_SDA, I2C_SCL); Wire.setClock(400000);
  bool warm = esp_reset_reason() != ESP_RST_POWERON;         // after a restart the display needs a longer reset pulse
  if (i2cProbe(EXP_ADDR)) {                 // V2: pulse display and touch reset through the expander
    i2cWrite(EXP_ADDR, 0x03, 0xF8);         // pins 0-2 as outputs
    i2cWrite(EXP_ADDR, 0x01, 0x00); delay(20);
    i2cWrite(EXP_ADDR, 0x01, 0x07); delay(60);
  }
  bool v2 = i2cProbe(TP_CST816);
  tpAddr = v2 ? TP_CST816 : (i2cProbe(TP_FT3168) ? TP_FT3168 : 0);
  Serial.printf("board %s, touch 0x%02X\n", v2 ? "V2" : "original", tpAddr);

  { prefs.begin("minibit", true); setPanel(prefs.getUChar("pnl", 0) == 1); FLIP = prefs.getUChar("flip", 1) == 1; prefs.end(); }
  bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
  gfx = new Arduino_CO5300(bus, GFX_NOT_DEFINED, 0, false /* ips */, GFX_W, GFX_H, v2 ? 16 : 0, 0, 0, 0);
  if (!gfx->begin()) { Serial.println("display init failed"); delay(300); ESP.restart(); }
  gfx->setBrightness(220);
  gfx->fillScreen(0x0000);

  stripe = (uint16_t *)heap_caps_malloc(PW * STRIPE * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "screens");
  const void *ptr = nullptr; esp_partition_mmap_handle_t hnd;
  size_t need = (size_t)SCR_COUNT * PW * PH * 2 + EXTRAS_SIZE + (size_t)EMO_FRAMES * EMO_W * EMO_W * 2 * (sizeof(EMOJIS) / sizeof(EMOJIS[0]));
  if (!p || need > p->size || esp_partition_mmap(p, 0, need, ESP_PARTITION_MMAP_DATA, &ptr, &hnd) != ESP_OK) {
    message("Screens missing.", "Flash with New install.");
    while (true) delay(1000);
  }
  screens = (const uint8_t *)ptr;
  extrasBase = screens + (size_t)SCR_COUNT * PW * PH * 2;
  liveBegin();
  { prefs.begin("minibit", true); String z = prefs.getString("zpk", ""); prefs.end(); if (z.length() == 64) strcpy(ZAP_PK, z.c_str()); }
  zapBegin();
  wifiBoot();
  {                                          // after a crash or brown-out, say so (with the last step) before the boot screen
    esp_reset_reason_t rr = esp_reset_reason();
    if (dbgMagic == 0xB17B17u && (rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT)) {
      drawShapes(0, 0, 448, 184, C_BG, nullptr, 0); drawShapes(0, 184, 448, 184, C_BG, nullptr, 0);
      char a[40], b[40];
      snprintf(a, sizeof(a), "last step %u", (unsigned)dbgStep); snprintf(b, sizeof(b), "reset reason %d (4 crash, 9 power)", (int)rr);
      Txt t0 = {FN_GMSG, "Restarted after a problem", COL_WHITE, 1, 224, 74}; drawField(FLD_VOICE_T, &t0, 1);
      Txt t1 = {FN_COND, a, COL_GREY, 1, 224, 130}; drawField(FLD_VOICE_L0, &t1, 1);
      Txt t2 = {FN_COND, b, COL_GREY, 1, 224, 158}; drawField(FLD_VOICE_L1, &t2, 1);
      delay(6000);
    }
    dbgMagic = 0;
  }
  show(SCR_BOOT);
  {                                          // the Nostr ostrich face blinks twice while starting up
    auto face = [](float f) {
      Shp e[3]; nostrichShapes(e, 224, 137, 4.0f, f);
      drawShapes(112, 48, 224, 180, C_BG, e, 3);
    };
    face(1.0f);
    static const float seq[] = {0.55f, 0.18f, 0.08f, 0.25f, 0.65f, 1.0f};
    uint32_t t0 = millis();
    for (int blinks = 0; blinks < 2; blinks++) {
      while (millis() - t0 < (uint32_t)(900 + blinks * 1300)) delay(20);
      for (float f : seq) { face(f); delay(45); }
    }
    while (millis() - t0 < 3300) delay(20);
  }
  show(SCR_HOME);
}


// Hidden calibration mode (hold a finger 3 s on any screen): panel border, grid, corner markers and raw touch values.
static void calibrate() {
  gfx->fillScreen(0xF800); delay(1500);                       // solid red over the whole drawing area
  gfx->fillScreen(0x0000);
  for (int x = 0; x < GFX_W; x += 50) gfx->drawFastVLine(x, 0, GFX_H, 0x4208);
  for (int y = 0; y < GFX_H; y += 50) gfx->drawFastHLine(0, y, GFX_W, 0x4208);
  gfx->setTextSize(1); gfx->setTextColor(0xFFE0, 0x0000);
  for (int x = 50; x < GFX_W; x += 50) { gfx->setCursor(x + 2, 4); gfx->print(x); gfx->setCursor(x + 2, 300); gfx->print(x); }
  for (int y = 50; y < GFX_H; y += 50) { gfx->setCursor(4, y + 2); gfx->print(y); gfx->setCursor(300, y + 2); gfx->print(y); }
  gfx->drawRect(OX, OY, PW, PH, 0xFFFF);                      // where the screen image goes
  gfx->drawRect(0, 0, PNL_W, PNL_H, 0x07E0);                  // assumed glass size
  gfx->setTextSize(2); gfx->setTextColor(0xFFFF, 0x0000);
  gfx->setCursor(30, 30); gfx->printf("img %d,%d", OX, OY);
  gfx->setCursor(30, 54); gfx->printf("glass %dx%d", PNL_W, PNL_H);
  uint32_t idle = millis();
  while (true) {
    int px, py;
    if (tpAddr && touchRead(px, py)) {
      idle = millis();
      gfx->fillRect(30, 380, 250, 50, 0x0000);
      gfx->setCursor(30, 384); gfx->printf("raw %d,%d", px, py);
      gfx->drawFastHLine(px - 12, py, 25, 0xFFFF); gfx->drawFastVLine(px, py - 12, 25, 0xFFFF);
      Serial.printf("cal raw %d,%d\n", px, py);
    }
    if (millis() - idle > 30000) ESP.restart();
    esp_task_wdt_reset();
    delay(20);
  }
}

static bool down = false; static int sx, sy, lx, ly; static uint32_t t0; static bool longDone = false;
static bool dragging = false; static int menuS0 = 0;

void loop() {
  esp_task_wdt_reset();
  wifiLoop();
  liveLoop(cur);
  gameTick();
  faceTick();
  zapLoop();
  voiceTick();
  emoTick();
  int px, py;
  bool t = tpAddr && touchRead(px, py);
  if (t) {
    px -= OX; py -= OY;
    if (px < 0) px = 0; if (py < 0) py = 0; if (px >= PW) px = PW - 1; if (py >= PH) py = PH - 1;
    int dx, dy; toDesign(px, py, dx, dy);
    if (!down) { down = true; sx = lx = dx; sy = ly = dy; t0 = millis(); longDone = false; dragging = false; menuS0 = menuS; vArm = true; }
    lx = dx; ly = dy;
    if (cur >= SCR_WRITE && cur <= SCR_WRITEE && sy >= 134) writePreview(lx, ly);   // magnified key while the finger is down
    if (cur == SCR_VOICE) {                                // hold to ask
      if (vArm && !vHolding && sy >= 262 && millis() - t0 > 120) { vArm = false; vHolding = true; voiceStart(); }
      if (vHolding && vFull) { vHolding = false; voiceStop(); }
    }
    if (cur == SCR_MENU && sy >= MENU_HDR_H) {            // drag the list
      if (!dragging && abs(ly - sy) > 12 && abs(ly - sy) > abs(lx - sx)) dragging = true;
      if (dragging) {
        int ns = menuS0 + (sy - ly);
        if (ns < 0) ns = 0; if (ns > MENU_LIST_H - MENU_VIEW) ns = MENU_LIST_H - MENU_VIEW;
        if (ns != menuS) { menuS = ns; drawMenuList(); }
      }
    }
    if (!dragging && cur != SCR_VOICE && millis() - t0 > 3000 && abs(lx - sx) < 20 && abs(ly - sy) < 20) calibrate();
    if (!longDone && cur == SCR_WIFIOK && millis() - t0 > 900 && abs(lx - sx) < 20 && abs(ly - sy) < 20) { longDone = true; wantJoin = true; go(SCR_WIFIJOIN); wantJoin = false; }
    if (!longDone && cur == SCR_HOME && millis() - t0 > 700 && abs(lx - sx) < 20 && abs(ly - sy) < 20) { longDone = true; go(SCR_MENU); }
  } else if (down) {
    down = false;
    int mx = lx - sx, my = ly - sy;
    if (vHolding) { vHolding = false; voiceStop(); }
    else if (dragging) dragging = false;
    else if (cur >= SCR_WRITE && cur <= SCR_WRITEE && sy >= 134) { wClearPreview(); writeTap(lx, ly); }   // the key under the finger when it lifts
    else if (!longDone) {
      if (cur == SCR_HOME || cur == SCR_HOME2) {
        if (abs(mx) > 35 && abs(mx) > abs(my)) show(cur == SCR_HOME ? SCR_HOME2 : SCR_HOME);
        else if (my < -40) go(SCR_MENU);
        else if (abs(mx) < 24 && abs(my) < 24) tap(sx, sy);
      } else if (mx > 45 && abs(mx) > abs(my)) goBack();
      else if (abs(mx) < 24 && abs(my) < 24) tap(sx, sy);
    }
  }
  delay(8);
}
