// MiniBit's own Nostr identity: a key made and kept on the device, BIP-340 Schnorr signing (secp256k1 through mbedTLS),
// and a test that signs a note, publishes it to a relay over a WebSocket and waits for the relay's verdict.
#pragma once
#include <mbedtls/ecp.h>
#include <mbedtls/bignum.h>
#include <mbedtls/sha256.h>
#include <esp_random.h>
#include <WebSocketsClient.h>
#include <Preferences.h>

static int nRng(void *, unsigned char *b, size_t n) { esp_fill_random(b, n); return 0; }
static void nSha(const uint8_t *d, size_t n, uint8_t out[32]) { mbedtls_sha256(d, n, out, 0); }
static void nTagged(const char *tag, const uint8_t *a, size_t an, const uint8_t *b, size_t bn, const uint8_t *c, size_t cn, uint8_t out[32]) {
  uint8_t th[32]; nSha((const uint8_t *)tag, strlen(tag), th);
  mbedtls_sha256_context x; mbedtls_sha256_init(&x); mbedtls_sha256_starts(&x, 0);
  mbedtls_sha256_update(&x, th, 32); mbedtls_sha256_update(&x, th, 32);
  if (a) mbedtls_sha256_update(&x, a, an);
  if (b) mbedtls_sha256_update(&x, b, bn);
  if (c) mbedtls_sha256_update(&x, c, cn);
  mbedtls_sha256_finish(&x, out); mbedtls_sha256_free(&x);
}
static String nHex(const uint8_t *b, size_t n) { String s; s.reserve(n * 2); char t[3]; for (size_t i = 0; i < n; i++) { sprintf(t, "%02x", b[i]); s += t; } return s; }

// x coordinate and parity of y of a curve point (through the public export, the members themselves are private).
static int nPoint(const mbedtls_ecp_group *g, const mbedtls_ecp_point *p, uint8_t x[32], bool &odd) {
  uint8_t b[65]; size_t ol = 0;
  int r = mbedtls_ecp_point_write_binary(g, p, MBEDTLS_ECP_PF_UNCOMPRESSED, &ol, b, sizeof(b));
  if (r == 0) { memcpy(x, b + 1, 32); odd = b[64] & 1; }
  return r;
}

// BIP-340 signature. Returns 0 on success, otherwise an mbedTLS error code (or -1 for a bad key).
static int nSign(const uint8_t sk[32], const uint8_t msg[32], const uint8_t aux[32], uint8_t pub[32], uint8_t sig[64]) {
  mbedtls_ecp_group grp; mbedtls_ecp_point P, R; mbedtls_mpi d0, d, k, e, s;
  mbedtls_ecp_group_init(&grp); mbedtls_ecp_point_init(&P); mbedtls_ecp_point_init(&R);
  mbedtls_mpi_init(&d0); mbedtls_mpi_init(&d); mbedtls_mpi_init(&k); mbedtls_mpi_init(&e); mbedtls_mpi_init(&s);
  int r = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256K1);
  uint8_t buf[32], t[32], ta[32], rnd[32], rx[32];
  if (r == 0) r = mbedtls_mpi_read_binary(&d0, sk, 32);
  if (r == 0 && (mbedtls_mpi_cmp_int(&d0, 0) == 0 || mbedtls_mpi_cmp_mpi(&d0, &grp.N) >= 0)) r = -1;
  if (r == 0) r = mbedtls_ecp_mul(&grp, &P, &d0, &grp.G, nRng, nullptr);
  bool odd = false;
  if (r == 0) r = nPoint(&grp, &P, pub, odd);
  if (r == 0) { r = mbedtls_mpi_copy(&d, &d0); if (r == 0 && odd) r = mbedtls_mpi_sub_mpi(&d, &grp.N, &d0); }
  if (r == 0) r = mbedtls_mpi_write_binary(&d, buf, 32);
  if (r == 0) {
    nTagged("BIP0340/aux", aux, 32, nullptr, 0, nullptr, 0, ta);
    for (int i = 0; i < 32; i++) t[i] = buf[i] ^ ta[i];
    nTagged("BIP0340/nonce", t, 32, pub, 32, msg, 32, rnd);
    r = mbedtls_mpi_read_binary(&k, rnd, 32);
  }
  if (r == 0) r = mbedtls_mpi_mod_mpi(&k, &k, &grp.N);
  if (r == 0 && mbedtls_mpi_cmp_int(&k, 0) == 0) r = -1;
  if (r == 0) r = mbedtls_ecp_mul(&grp, &R, &k, &grp.G, nRng, nullptr);
  if (r == 0) r = nPoint(&grp, &R, rx, odd);
  if (r == 0 && odd) r = mbedtls_mpi_sub_mpi(&k, &grp.N, &k);
  if (r == 0) {
    memcpy(sig, rx, 32);
    nTagged("BIP0340/challenge", rx, 32, pub, 32, msg, 32, buf);
    r = mbedtls_mpi_read_binary(&e, buf, 32);
  }
  if (r == 0) r = mbedtls_mpi_mod_mpi(&e, &e, &grp.N);
  if (r == 0) r = mbedtls_mpi_mul_mpi(&s, &e, &d);
  if (r == 0) r = mbedtls_mpi_add_mpi(&s, &s, &k);
  if (r == 0) r = mbedtls_mpi_mod_mpi(&s, &s, &grp.N);
  if (r == 0) r = mbedtls_mpi_write_binary(&s, sig + 32, 32);
  mbedtls_mpi_free(&d0); mbedtls_mpi_free(&d); mbedtls_mpi_free(&k); mbedtls_mpi_free(&e); mbedtls_mpi_free(&s);
  mbedtls_ecp_point_free(&P); mbedtls_ecp_point_free(&R); mbedtls_ecp_group_free(&grp);
  return r;
}

// Official BIP-340 test vector 0 (secret key 3): proves the signer is exact before anything is published.
static bool nSelfCheck() {
  uint8_t sk[32] = {0}, aux[32] = {0}, msg[32] = {0}, pub[32], sig[64]; sk[31] = 3;
  if (nSign(sk, msg, aux, pub, sig) != 0) return false;
  return nHex(pub, 32) == "f9308a019258c31049344f85f89d5229b531c845836f99b08601f113bce036f9" &&
         nHex(sig, 64) == "e907831f80848d1069a5371b402410364bdf1c5f8307b0084c55f1ce2dca821525f66a4a85ea8b71e482a74f382d2ce5ebeee8fdb2172f477df4900d310536c0";
}

// Key kept in NVS: made on the first use, never shown.
static bool nKey(uint8_t sk[32]) {
  Preferences p; p.begin("minibit", false);
  String h = p.getString("nsec", "");
  bool ok = h.length() == 64;
  if (ok) for (int i = 0; i < 32; i++) sk[i] = (uint8_t)strtoul(h.substring(i * 2, i * 2 + 2).c_str(), nullptr, 16);
  else {
    esp_fill_random(sk, 32); sk[0] &= 0x7F;                    // far below the curve order
    p.putString("nsec", nHex(sk, 32)); ok = true;
  }
  p.end(); return ok;
}

static String nBech32(const char *hrp, const uint8_t *data, size_t n) {
  static const char *CS = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
  uint8_t v[64]; int vn = 0; uint32_t acc = 0; int bits = 0;
  for (size_t i = 0; i < n; i++) { acc = (acc << 8) | data[i]; bits += 8; while (bits >= 5) { bits -= 5; v[vn++] = (acc >> bits) & 31; } }
  if (bits) v[vn++] = (acc << (5 - bits)) & 31;
  auto pm = [](uint32_t chk, uint8_t x) { static const uint32_t G[5] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3};
    uint8_t b = chk >> 25; chk = ((chk & 0x1ffffff) << 5) ^ x; for (int i = 0; i < 5; i++) if ((b >> i) & 1) chk ^= G[i]; return chk; };
  uint32_t chk = 1; size_t hl = strlen(hrp);
  for (size_t i = 0; i < hl; i++) chk = pm(chk, hrp[i] >> 5);
  chk = pm(chk, 0);
  for (size_t i = 0; i < hl; i++) chk = pm(chk, hrp[i] & 31);
  for (int i = 0; i < vn; i++) chk = pm(chk, v[i]);
  for (int i = 0; i < 6; i++) chk = pm(chk, 0);
  chk ^= 1;
  String s = hrp; s += '1';
  for (int i = 0; i < vn; i++) s += CS[v[i]];
  for (int i = 0; i < 6; i++) s += CS[(chk >> (5 * (5 - i))) & 31];
  return s;
}

struct NostrResult { bool selfOk = false, signedOk = false, relayOk = false, profileOk = false, withNote = true; int err = 0; String npub, id, sig, relay, answer, note, name; };

#define NOSTR_AVATAR "https://bitpopart.com/bitbot/minibit/avatar.png"
#include "emoji.h"
// the emojis in a note, in the order they were typed (:name: codes); returns how many, at most max
static int emoList(const String &t, int *out, int max) {
  int n = 0, i = 0;
  while (n < max) {
    int a = t.indexOf(':', i); if (a < 0) break;
    int b = t.indexOf(':', a + 1); if (b < 0) break;
    String nm = t.substring(a + 1, b); int hit = -1;
    for (int k = 0; k < (int)(sizeof(EMOJIS) / sizeof(EMOJIS[0])); k++) if (nm == EMOJIS[k].name) { hit = k; break; }
    if (hit >= 0) { out[n++] = hit; i = b + 1; } else i = b;
  }
  return n;
}
#define LN_DEFAULT "bitpopart@walletofsatoshi.com"
static String lnAddr() { Preferences p; p.begin("minibit", true); String a = p.getString("ln", LN_DEFAULT); p.end(); return a; }   // Lightning address: Pay QR and Nostr profile (lud16)
static String nName() {
  Preferences p; p.begin("minibit", true); String s = p.getString("name", "MiniBit"); p.end();
  s.trim(); return s.length() ? s : String("MiniBit");
}
static String nJsonEsc(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) { char c = s[i]; if (c == '"') o += "\\\""; else if (c == '\\') o += "\\\\"; else if ((uint8_t)c < 32) o += ' '; else o += c; }
  return o;
}
// signs one event; content must already be JSON-escaped
static int nEvent(const uint8_t *sk, const uint8_t *pub, uint32_t now, int kind, const String &tags, const String &content, String &idHex, String &json) {
  uint8_t aux[32], id[32], sig[64], pk2[32]; esp_fill_random(aux, 32);
  String ser = "[0,\"" + nHex(pub, 32) + "\"," + String((unsigned long)now) + "," + String(kind) + "," + tags + ",\"" + content + "\"]";
  nSha((const uint8_t *)ser.c_str(), ser.length(), id);
  int e = nSign(sk, id, aux, pk2, sig);
  if (e != 0) return e;
  idHex = nHex(id, 32);
  json = "[\"EVENT\",{\"id\":\"" + idHex + "\",\"pubkey\":\"" + nHex(pub, 32) + "\",\"created_at\":" + String((unsigned long)now) + ",\"kind\":" + String(kind) +
         ",\"tags\":" + tags + ",\"content\":\"" + content + "\",\"sig\":\"" + nHex(sig, 64) + "\"}]";
  return 0;
}

// withNote false: only publish the profile (name and picture)
static NostrResult nostrTest(bool withNote = true) {
  NostrResult R; R.withNote = withNote;
  R.selfOk = nSelfCheck();
  uint8_t sk[32], pub[32], aux[32];
  nKey(sk);
  time_t now = time(nullptr);
  if (now < 1700000000) { R.note = "The clock is not set yet. Wait a minute after connecting to Wi-Fi."; return R; }
  esp_fill_random(aux, 32);
  uint8_t dummy[32] = {0}, p0[64];
  R.err = nSign(sk, dummy, aux, pub, p0);
  if (R.err != 0) { R.note = "Signing failed (the curve is not available)."; return R; }
  R.npub = nBech32("npub", pub, 32);
  R.name = nName();
  String prof = "{\"name\":\"" + nJsonEsc(R.name) + "\",\"display_name\":\"" + nJsonEsc(R.name) + "\",\"about\":\"A tiny pocket companion with its own Nostr key. Signs its own notes. By BitPopArt.\",\"picture\":\"" NOSTR_AVATAR "\",\"lud16\":\"" + nJsonEsc(lnAddr()) + "\",\"bot\":true}";
  String ev[2], ids[2]; int n = 0;
  R.err = nEvent(sk, pub, (uint32_t)now, 0, "[[\"alt\",\"MiniBit profile\"]]", nJsonEsc(prof), ids[n], ev[n]);
  if (R.err != 0) { R.note = "Signing failed."; return R; }
  n++;
  if (withNote) {
    R.err = nEvent(sk, pub, (uint32_t)now, 1, "[[\"t\",\"minibit\"]]", "Hello from " + nJsonEsc(R.name) + "! Signed on the device itself.", ids[n], ev[n]);
    if (R.err != 0) { R.note = "Signing failed."; return R; }
    R.id = ids[n]; n++;
  } else R.id = ids[0];
  R.signedOk = true;
  static const char *RELAYS[2] = {"relay.damus.io", "nos.lol"};
  for (int ri = 0; ri < 2; ri++) {
    WebSocketsClient ws; bool sent = false; bool got[2] = {false, false}, acc[2] = {false, false}; String ans;
    ws.beginSSL(RELAYS[ri], 443, "/");
    ws.onEvent([&](WStype_t type, uint8_t *p, size_t len) {
      if (type == WStype_TEXT && len > 6 && !strncmp((const char *)p, "[\"OK\"", 5)) {
        String m = String((const char *)p).substring(0, len); ans = m;
        for (int k = 0; k < n; k++) if (m.indexOf(ids[k]) >= 0) { got[k] = true; acc[k] = m.indexOf(",true") > 0; }
      }
    });
    uint32_t t0 = millis();
    while (millis() - t0 < 12000) {
      ws.loop();
      if (!sent && ws.isConnected()) { for (int k = 0; k < n; k++) { ws.sendTXT(ev[k]); delay(50); } sent = true; }
      bool all = true; for (int k = 0; k < n; k++) if (!got[k]) all = false;
      if (all) break;
      esp_task_wdt_reset(); delay(5);
    }
    ws.disconnect(); ws.loop();
    R.relay = RELAYS[ri]; R.answer = ans;
    R.profileOk = acc[0];
    R.relayOk = withNote ? acc[1] : false;
    if (!sent) R.note = String("Could not reach ") + RELAYS[ri] + ".";
    if (acc[0] && (!withNote || acc[1])) break;
  }
  if (R.profileOk && (R.relayOk || !withNote)) R.note = "";
  return R;
}

// signs and publishes one kind 1 note from the device's own account
static NostrResult nostrPostNote(const String &text) {
  NostrResult R; R.withNote = true;
  uint8_t sk[32], pub[32], aux[32], dummy[32] = {0}, p0[64];
  nKey(sk);
  time_t now = time(nullptr);
  if (now < 1700000000) { R.note = "The clock is not set yet. Try again in a minute."; return R; }
  esp_fill_random(aux, 32);
  R.err = nSign(sk, dummy, aux, pub, p0);
  if (R.err != 0) { R.note = "Signing failed."; return R; }
  R.npub = nBech32("npub", pub, 32); R.name = nName();
  String ev, id;
  // emojis: :name: is replaced by the link to the animated GIF (shown inline by Nostr apps) with an imeta tag
  String body = text, urls, tg = "[[\"client\",\"MiniBit\"]";
  int el[24]; int en = emoList(text, el, 24); bool seen[16] = {false};
  for (int k = 0; k < en; k++) {
    int i = el[k]; if (seen[i]) continue; seen[i] = true;     // one animated GIF per emoji, not a grid of copies
    urls += String("\n") + EMOJIS[i].url; body.replace(String(":") + EMOJIS[i].name + ":", "");
    tg += String(",[\"imeta\",\"url ") + EMOJIS[i].url + "\",\"m image/gif\",\"dim 128x128\"]";
  }
  tg += "]";
  body.trim(); String content = body + urls; content.trim();
  R.err = nEvent(sk, pub, (uint32_t)now, 1, tg, nJsonEsc(content), id, ev);
  if (R.err != 0) { R.note = "Signing failed."; return R; }
  R.signedOk = true; R.id = id;
  static const char *RELAYS[2] = {"relay.damus.io", "nos.lol"};
  for (int ri = 0; ri < 2 && !R.relayOk; ri++) {
    WebSocketsClient ws; bool sent = false, got = false; String ans;
    ws.beginSSL(RELAYS[ri], 443, "/");
    ws.onEvent([&](WStype_t type, uint8_t *p, size_t len) {
      if (type == WStype_TEXT && len > 6 && !strncmp((const char *)p, "[\"OK\"", 5)) { ans = String((const char *)p).substring(0, len); got = true; }
    });
    uint32_t t0 = millis();
    while (millis() - t0 < 12000 && !got) {
      ws.loop();
      if (!sent && ws.isConnected()) { ws.sendTXT(ev); sent = true; }
      esp_task_wdt_reset(); delay(5);
    }
    ws.disconnect(); ws.loop();
    R.relay = RELAYS[ri]; R.answer = ans;
    if (got) R.relayOk = ans.indexOf(id) >= 0 && ans.indexOf(",true") > 0;
    if (!sent) R.note = String("Could not reach ") + RELAYS[ri] + ".";
  }
  if (R.relayOk) R.note = "";
  return R;
}

// ---------------------------------------------------------------- the Nostr screen on the device
static NostrResult nostrLast;
static int nostrState = 0;                   // 0 ready, 1 working, 2 result
static String nostrNpub;

static NostrResult nostrRun(bool note = true) {              // shared by the screen and the phone page
  netPause = true; delay(900);               // give the memory of the background connections back
  NostrResult r = nostrTest(note);
  netPause = false;
  return r;
}
static String nShort(const String &s) { return s.length() > 24 ? s.substring(0, 14) + "..." + s.substring(s.length() - 6) : s; }
static void nLine(int i, const char *t, uint16_t col) {
  Txt x = {FN_COND, t, col, 0, (int16_t)ax0(FN_COND, 24), (int16_t)(90 + 28 * i + 20)};
  drawField(FLD_NOSTR_L0 + i, &x, 1);
}
static void nostrDraw() {
  Txt t = {FN_GMSG, "Nostr on MiniBit", COL_WHITE, 1, 224, 74}; drawField(FLD_NOSTR_T, &t, 1);
  char b[48];
  const char *lbl = "sign and publish";
  if (nostrState == 1) {
    nLine(0, "Signing the note ...", COL_CYAN); nLine(1, "Publishing to a relay ...", COL_CYAN);
    for (int i = 2; i < 6; i++) nLine(i, "", COL_WHITE);
    lbl = "working ...";
  } else if (nostrState == 2) {
    const NostrResult &r = nostrLast;
    nLine(0, r.selfOk ? "Signer check: passed" : "Signer check: failed", r.selfOk ? COL_GREEN : COL_RED);
    nLine(1, r.signedOk ? "Signed on this device: yes" : "Signed on this device: no", r.signedOk ? COL_GREEN : COL_RED);
    nLine(2, r.relayOk ? "Relay verified it: yes" : "Relay verified it: no", r.relayOk ? COL_GREEN : COL_RED);
    nLine(3, r.profileOk ? "Profile name published: yes" : "Profile name published: no", r.profileOk ? COL_GREEN : COL_RED);
    if (r.note.length()) nLine(4, r.note.c_str(), COL_GREY);
    else { snprintf(b, sizeof(b), "relay %s", r.relay.length() ? r.relay.c_str() : "-"); nLine(4, b, COL_GREY); }
    nLine(5, nShort(nostrNpub).c_str(), COL_GREY);
    lbl = "sign again";
  } else {
    nLine(0, ("Name: " + nName()).c_str(), COL_WHITE);
    nLine(1, nShort(nostrNpub).c_str(), COL_CYAN);
    nLine(2, "The key was made on this device", COL_GREY);
    nLine(3, "and never leaves it.", COL_GREY);
    nLine(4, "Tap to publish the name and a note.", COL_GREY);
    nLine(5, "Change the name at minibit.local", COL_GREY);
  }
  Txt bt = {FN_GMSG, lbl, C_BG, 1, 224, 313}; drawField(FLD_NOSTR_NB, &bt, 1);
  String fs = WiFi.status() == WL_CONNECTED ? String("open minibit.local or ") + WiFi.localIP().toString() : String("connect to Wi-Fi to use minibit.local");
  Txt ft = {FN_COND, fs.c_str(), COL_GREY, 1, 224, 354}; drawField(FLD_NOSTR_NF, &ft, 1);
}
static void nostrEnter() {
  nostrState = 0;
  if (nostrNpub.length() == 0) {
    uint8_t sk[32], pub[32], aux[32] = {0}, m[32] = {0}, sg[64]; nKey(sk);
    if (nSign(sk, m, aux, pub, sg) == 0) nostrNpub = nBech32("npub", pub, 32);
  }
  nostrDraw();
}
static void nostrPress() {
  if (nostrState == 1) return;
  if (WiFi.status() != WL_CONNECTED) { nLine(4, "Connect to Wi-Fi first (menu, Wi-Fi)", COL_RED); return; }
  nostrState = 1; nostrDraw();
  nostrLast = nostrRun();
  nostrState = 2; nostrDraw();
}
