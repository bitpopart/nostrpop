// Nostr feed screen: the latest notes of the people the connected account follows (falls back to its own notes)
#pragma once
struct FeedItem { uint32_t t = 0; String text; String id; String pk; String who; };
static FeedItem feedTmp[40];
static FeedItem feedItems[20];
static int feedN = 0, feedIdx = 0, feedState = 0;      // 0 nothing yet, 1 loading, 2 ready, 3 message
static uint32_t feedAt = 0;
static String feedMsg;

static int fW(int fn, const String &s) {
  const FontE &f = FONTS[fn]; long adv = 0;
  for (const char *p = s.c_str(); *p;) { uint32_t cp = utf8Next(p); const GlyphE *g = glyphFor(f, cp); if (!g) g = glyphFor(f, '?'); if (g) adv += g->adv16; }
  return (int)(adv / 16);
}
static String fClean(const String &in) {
  String o; bool sp = true; size_t n = in.length() > 700 ? 700 : in.length();
  for (size_t i = 0; i < n;) {
    if (in.startsWith("http", i) || in.startsWith("nostr:", i)) {
      bool url = in.startsWith("http", i);
      while (i < n && in[i] != ' ' && in[i] != '\n') i++;
      if (!sp) o += ' ';
      o += url ? "[link]" : "[nostr]"; sp = false; continue;
    }
    char c = in[i++];
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c == ' ') { if (!sp) o += ' '; sp = true; } else { o += c; sp = false; }
  }
  return o;
}
static int fWrap(const String &t, String *out, int maxl) {
  int n = 0; String cur; int pos = 0; bool cut = false;
  while (pos < (int)t.length() && n < maxl) {
    int e = t.indexOf(' ', pos); if (e < 0) e = t.length();
    String w = t.substring(pos, e); pos = e + 1;
    String trial = cur.length() ? cur + " " + w : w;
    if (fW(FN_COND, trial) <= 392 && trial.length() <= 44) { cur = trial; continue; }
    if (cur.length()) { out[n++] = cur; cur = ""; if (n >= maxl) { cut = true; break; } }
    while (fW(FN_COND, w) > 392 || w.length() > 44) {
      int k = w.length() > 44 ? 44 : w.length();
      while (k > 1 && fW(FN_COND, w.substring(0, k)) > 392) { k--; }
      while (k > 1 && ((uint8_t)w[k] & 0xC0) == 0x80) k--;
      out[n++] = w.substring(0, k); w = w.substring(k);
      if (n >= maxl) { cut = true; break; }
    }
    if (n >= maxl) break;
    cur = w;
  }
  if (cur.length() && n < maxl) out[n++] = cur; else if (cur.length() || pos < (int)t.length()) cut = true;
  if (cut && n > 0) { out[n - 1] += " ..."; }
  return n;
}
static String fAgo(uint32_t t) {
  time_t now = time(nullptr); if (now < 1700000000 || (uint32_t)now < t) return "just now";
  uint32_t s = (uint32_t)now - t;
  if (s < 60) return "just now";
  if (s < 3600) return String(s / 60) + " min ago";
  if (s < 86400) return String(s / 3600) + " h ago";
  return String(s / 86400) + " d ago";
}
static void fLine(int i, const String &t, uint16_t col) {
  Txt x = {FN_COND, t.c_str(), col, 0, (int16_t)ax0(FN_COND, 24), (int16_t)(88 + 28 * i + 20)};
  drawField(FLD_NFEED_L0 + i, &x, 1);
}
static void feedDraw() {
  char b[16]; snprintf(b, sizeof(b), "%d / %d", feedN ? feedIdx + 1 : 0, feedN);
  Txt t[2] = {{FN_GMSG, "Feed", COL_WHITE, 0, (int16_t)ax0(FN_GMSG, 24), 74}, {FN_COND, b, COL_GREY, 2, 424, 72}};
  drawField(FLD_NFEED_T, t, 2);
  for (int i = 0; i < 8; i++) fLine(i, "", COL_WHITE);
  if (feedState == 1) fLine(0, "Loading notes ...", COL_CYAN);
  else if (feedState == 3) fLine(0, feedMsg, COL_RED);
  else if (feedState == 2 && feedN > 0) {
    const FeedItem &it = feedItems[feedIdx];
    fLine(0, it.who + "  " + fAgo(it.t), COL_CYAN);
    String ln[7]; int n = fWrap(fClean(it.text), ln, 7);
    for (int i = 0; i < n; i++) fLine(1 + i, ln[i], COL_WHITE);
    if (n == 0) fLine(1, "(no text)", COL_GREY);
  }
  Txt f = {FN_COND, "tap left: newer, right: older, top: refresh", COL_GREY, 1, 224, 350};
  if (fW(FN_COND, f.s) > 392) f.s = "tap left or right, top to refresh";
  drawField(FLD_NFEED_NF, &f, 1);
}
static char folPk[100][65];
static int folTotal = 0;
static bool isHex64(const char *q) { for (int i = 0; i < 64; i++) if (!isxdigit((uint8_t)q[i])) return false; return q[64] == '"'; }
static void feedSelect(int cnt) {
  for (int i = 0; i < cnt; i++) for (int j = i + 1; j < cnt; j++) if (feedTmp[j].t > feedTmp[i].t) { FeedItem x = feedTmp[i]; feedTmp[i] = feedTmp[j]; feedTmp[j] = x; }
  feedN = cnt > 20 ? 20 : cnt;
  for (int i = 0; i < feedN; i++) { feedItems[i] = feedTmp[i]; feedItems[i].who = feedItems[i].pk.substring(0, 8) + ".."; }
  for (int i = 0; i < cnt; i++) { feedTmp[i].text = ""; feedTmp[i].id = ""; feedTmp[i].pk = ""; feedTmp[i].who = ""; }
}
// mode 0: the notes of the people you follow, mode 1: only your own notes
static int feedRelay(const char *host, int mode) {
  WebSocketsClient ws; int cnt = 0; int stage = mode == 0 ? 0 : 1; bool sent = false, eoseC = false, eoseF = false, eoseP = false;
  folTotal = 0; feedN = 0;
  ws.beginSSL(host, 443, "/");
  ws.onEvent([&](WStype_t type, uint8_t *p, size_t len) {
    if (type != WStype_TEXT || len < 8) return;
    const char *c = (const char *)p;
    if (!strncmp(c, "[\"EOSE\",\"c\"", 11)) { eoseC = true; return; }
    if (!strncmp(c, "[\"EOSE\",\"f\"", 11)) { eoseF = true; return; }
    if (!strncmp(c, "[\"EOSE\",\"p\"", 11)) { eoseP = true; return; }
    if (!strncmp(c, "[\"EVENT\",\"c\"", 12)) {                       // contact list: read the p tags straight from the text
      for (const char *q = strstr(c, "[\"p\",\""); q; q = strstr(q + 6, "[\"p\",\"")) if (isHex64(q + 6)) { memcpy(folPk[folTotal % 100], q + 6, 64); folPk[folTotal % 100][64] = 0; folTotal++; }
      return;
    }
    if (len > 14000 || strncmp(c, "[\"EVENT\"", 8)) return;
    JsonDocument d; if (deserializeJson(d, c, len)) return;
    JsonObject e = d[2]; if (e.isNull()) return;
    int kind = e["kind"] | -1;
    if (kind == 1 && c[10] == 'f') {
      for (JsonArray tg : e["tags"].as<JsonArray>()) { const char *k = tg[0] | ""; if (!strcmp(k, "e")) return; }   // skip replies
      String id = e["id"] | ""; if (!id.length() || cnt >= 40) return;
      for (int i = 0; i < cnt; i++) if (feedTmp[i].id == id) return;
      String tx = String((const char *)(e["content"] | "")); if (tx.length() > 360) tx = tx.substring(0, 360);
      feedTmp[cnt].id = id; feedTmp[cnt].pk = String((const char *)(e["pubkey"] | "")); feedTmp[cnt].t = e["created_at"] | 0; feedTmp[cnt].text = tx; cnt++;
    } else if (kind == 0 && c[10] == 'p') {
      JsonDocument m; if (deserializeJson(m, (const char *)(e["content"] | "{}"))) return;
      String nm = String((const char *)(m["display_name"] | "")); if (!nm.length()) nm = String((const char *)(m["name"] | ""));
      if (!nm.length()) return; if (nm.length() > 20) nm = nm.substring(0, 20);
      String pk = String((const char *)(e["pubkey"] | ""));
      for (int i = 0; i < feedN; i++) if (feedItems[i].pk == pk) feedItems[i].who = nm;
    }
  });
  uint32_t t0 = millis(); bool done = false;
  while (millis() - t0 < 14000 && !done) {
    ws.loop();
    if (ws.isConnected() && !sent) {
      sent = true;
      if (stage == 0) ws.sendTXT(String("[\"REQ\",\"c\",{\"kinds\":[3],\"authors\":[\"") + ZAP_PK + "\"],\"limit\":1}]");
    }
    if (sent && stage == 0 && eoseC) stage = 1;
    if (sent && stage == 1 && (mode == 1 || eoseC || millis() - t0 > 6000)) {
      String au = String("[\"") + ZAP_PK + "\"";
      int n = folTotal > 100 ? 100 : folTotal;
      for (int i = 0; i < n; i++) { au += ",\""; au += folPk[i]; au += "\""; }
      au += "]";
      ws.sendTXT(String("[\"REQ\",\"f\",{\"kinds\":[1],\"authors\":") + au + ",\"limit\":" + (n ? 60 : 40) + "}]"); stage = 2;
    }
    if (stage == 2 && eoseF) {
      feedSelect(cnt); stage = 3;
      if (feedN == 0) done = true;
      else {
        String au = "[";
        for (int i = 0; i < feedN; i++) { bool dup = false; for (int j = 0; j < i; j++) if (feedItems[j].pk == feedItems[i].pk) dup = true; if (dup) continue; if (au.length() > 1) au += ","; au += "\"" + feedItems[i].pk + "\""; }
        au += "]";
        ws.sendTXT(String("[\"REQ\",\"p\",{\"kinds\":[0],\"authors\":") + au + "}]");
      }
    }
    if (stage == 3 && eoseP) done = true;
    esp_task_wdt_reset(); delay(5);
  }
  if (stage < 3 && cnt > 0) feedSelect(cnt);
  ws.disconnect(); ws.loop();
  return feedN;
}
static void feedFetch() {
  if (WiFi.status() != WL_CONNECTED) { feedState = 3; feedMsg = "Connect to Wi-Fi first (menu, Wi-Fi)"; feedDraw(); return; }
  feedState = 1; feedDraw();
  netPause = true; delay(900);
  static const char *RELAYS[2] = {"relay.damus.io", "nos.lol"};
  for (int mode = 0; mode < 2 && feedN == 0; mode++)
    for (int ri = 0; ri < 2 && feedN == 0; ri++) feedRelay(RELAYS[ri], mode);
  netPause = false;
  feedIdx = 0; feedAt = millis();
  if (feedN == 0) { feedState = 3; feedMsg = "No notes found, try again in a moment"; } else feedState = 2;
  feedDraw();
}
static void feedEnter() {
  feedDraw();
  if (feedState != 2 || millis() - feedAt > 300000UL) feedFetch();
}
static void feedTap(int dx, int dy) {
  if (feedState == 1) return;
  if (dy < 90 || feedState != 2) { feedFetch(); return; }
  if (dx < 224) { if (feedIdx > 0) feedIdx--; } else { if (feedIdx < feedN - 1) feedIdx++; }
  feedDraw();
}
