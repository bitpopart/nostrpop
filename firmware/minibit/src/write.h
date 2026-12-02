// Note keyboard: write a short note with the touch screen (letters, numbers, a few emojis) and post it to Nostr.
// The four keyboard layers are screens (write, writeu, write2, writee); the key positions are in keys.h (tools/make_write_screens.py).
#pragma once
#include "keys.h"
#define W_MAX 240

// Emojis are custom emojis (NIP-30): the note holds :name: and the picture is added as a tag when posting. The font only has plain characters.
static String dispText(const String &in) {
  String o; const char *p = in.c_str();
  while (*p) { uint8_t c = (uint8_t)*p; if (c < 0x80) { o += (char)c; p++; continue; } int n = c >= 0xF0 ? 4 : (c >= 0xE0 ? 3 : 2); for (int k = 0; k < n && *p; k++) p++; o += '?'; }
  return o;
}
// the review screen shows the emojis as animated pictures, so the :name: codes are left out of its text
static String noteText(const String &in) {
  String o = dispText(in);
  for (int i = 0; i < (int)(sizeof(EMOJIS) / sizeof(EMOJIS[0])); i++) o.replace(String(":") + EMOJIS[i].name + ":", "");
  o.replace("  ", " "); o.trim(); return o;
}
static void writeDraw() {
  int el[10]; int en = emoList(wText, el, 10);
  String d = (en ? noteText(wText) : dispText(wText)) + "_"; String ln[16]; int n = fWrap(d, ln, 16);
  int lines = en ? 1 : 3;                               // emojis are shown as animated pictures below the text, so the text gets one line
  int first = n > lines ? n - lines : 0;
  for (int i = 0; i < 3; i++) {
    Txt t = {FN_COND, i < lines && first + i < n ? ln[first + i].c_str() : "", COL_WHITE, 0, (int16_t)ax0(FN_COND, 24), (int16_t)(48 + 28 * i + 20)};
    drawField(FLD_WRITE_L0 + i, &t, 1);
  }
  char b[16]; snprintf(b, sizeof(b), "%d/%d", (int)wText.length(), W_MAX);
  Txt c = {FN_SMALL, b, COL_GREY, 2, 424, 112 + 15}; drawField(FLD_WRITE_N, &c, 1);
}
static void writeEnter() { writeDraw(); }

static int wFind(int L, int dx, int dy) {
  const WKey *ks = WKEYS[L]; int best = -1, bd = 1 << 30;
  for (int k = 0; k < NWKEYS[L]; k++) {
    const WKey &h = ks[k];
    int ex = dx < h.x ? h.x - dx : (dx > h.x + h.w - 1 ? dx - (h.x + h.w - 1) : 0);
    int ey = dy < h.y ? h.y - dy : (dy > h.y + h.h - 1 ? dy - (h.y + h.h - 1) : 0);
    int d = ex * ex + ey * ey;
    if (d < bd) { bd = d; best = k; }
  }
  return bd <= 36 ? best : -1;
}
// ---- while a finger is down on a key, a magnified copy of the key pops up above it (the letter is typed when the finger lifts)
static int wPrevK = -1, wBx = 0, wBy = 0; static bool wShown = false;
#define WB_W 80
#define WB_H 92
static const uint16_t *blobImg(int i) { return (const uint16_t *)(screens + (size_t)i * PW * PH * 2); }
static void restoreRect(int i, int x, int y, int w, int h) {                       // draws a part of the stored screen again
  const uint16_t *src = blobImg(i);
  for (int c = 0; c < w; c += CHUNK) {
    int cw = imin(CHUNK, w - c);
    for (int dx = 0; dx < cw; dx++) memcpy(fbuf + dx * h, src + (size_t)(x + c + dx) * PW + (PW - (y + h)), h * 2);
    blit(OX + PW - (y + h), OY + x + c, fbuf, h, cw);
  }
}
static void wClearPreview() {
  if (wShown) { restoreRect(cur, wBx, wBy, WB_W, WB_H); if (wBy < 134) writeDraw(); }
  wShown = false; wPrevK = -1;
}
static void wSample(const uint16_t *img, float fx, float fy, int &r, int &g, int &b) {
  if (fx < 0) fx = 0; if (fy < 0) fy = 0; if (fx > 446.99f) fx = 446.99f; if (fy > 366.99f) fy = 366.99f;
  int x0 = (int)fx, y0 = (int)fy; float ax = fx - x0, ay = fy - y0;
  float rr = 0, gg = 0, bb = 0;
  for (int k = 0; k < 4; k++) {
    int xx = x0 + (k & 1), yy = y0 + (k >> 1); float w = ((k & 1) ? ax : 1 - ax) * ((k >> 1) ? ay : 1 - ay);
    uint16_t p = img[(size_t)xx * PW + (PW - 1 - yy)];
    rr += w * ((p >> 8) & 0xF8); gg += w * ((p >> 3) & 0xFC); bb += w * ((p << 3) & 0xF8);
  }
  r = (int)rr; g = (int)gg; b = (int)bb;
}
static void writePreview(int dx, int dy) {
  int L = cur - SCR_WRITE; if (L < 0 || L > 3) return;
  int k = wFind(L, dx, dy);
  if (k == wPrevK) return;
  wClearPreview(); wPrevK = k;
  if (k < 0) return;
  const WKey &h = WKEYS[L][k]; if (h.act != 0) return;
  int bx = h.x + h.w / 2 - WB_W / 2; if (bx < 0) bx = 0; if (bx > 448 - WB_W) bx = 448 - WB_W; bx &= ~1;
  int by = h.y - WB_H - 4; if (by < 44) by = 44; by &= ~1;
  float sx0 = h.x + h.w / 2.0f - 20, sy0 = h.y + h.h / 2.0f - 23;
  const uint16_t *img = blobImg(cur);
  for (int c = 0; c < WB_W; c += CHUNK) {
    int cw = imin(CHUNK, WB_W - c);
    for (int ox = 0; ox < cw; ox++) for (int oy = 0; oy < WB_H; oy++) {
      int X = c + ox; uint16_t px;
      if (X < 3 || oy < 3 || X >= WB_W - 3 || oy >= WB_H - 3) px = COL_CYAN;
      else { int r, g, b; wSample(img, sx0 + (X + 0.5f) / 2.0f - 0.5f, sy0 + (oy + 0.5f) / 2.0f - 0.5f, r, g, b); px = c565(r, g, b); }
      fbuf[ox * WB_H + (WB_H - 1 - oy)] = px;
    }
    blit(OX + PW - (by + WB_H), OY + bx + c, fbuf, WB_H, cw);
  }
  wBx = bx; wBy = by; wShown = true;
}
static void writeTap(int dx, int dy) {
  int L = cur - SCR_WRITE; if (L < 0 || L > 3) return;
  const WKey *ks = WKEYS[L]; int best = wFind(L, dx, dy);
  if (best < 0) return;
  const WKey &k = ks[best];
  switch (k.act) {
    case 0: case 6:
      if (wText.length() + strlen(k.out) <= W_MAX) wText += k.out;
      if (L == 1) { show(SCR_WRITE); return; }
      break;
    case 1: show(L == 1 ? SCR_WRITE : SCR_WRITEU); return;
    case 2: { int n = wText.length(); if (n > 0) { n--; while (n > 0 && ((uint8_t)wText[n] & 0xC0) == 0x80) n--; wText.remove(n); } break; }
    case 3: show(SCR_WRITE2); return;
    case 4: show(SCR_WRITE); return;
    case 5: show(SCR_WRITEE); return;
    case 8: wText = ""; break;
    case 7: {
      String t = wText; t.trim(); if (!t.length()) return;
      vNote = t; noteFromWrite = true; go(SCR_NOTE); return;
    }
  }
  writeDraw();
}

// ---- animated emojis: 10 frames of 40x40 pixels per emoji, stored in flash after the extras blob
static const uint16_t *emoPx(int e, int f) { return (const uint16_t *)(extrasBase + EXTRAS_SIZE) + ((size_t)e * EMO_FRAMES + f) * EMO_W * EMO_W; }
static void emoDraw(int e, int f, int x, int y) {
  const uint16_t *src = emoPx(e, f);
  for (int c = 0; c < EMO_W; c += CHUNK) {
    int cw = imin(CHUNK, EMO_W - c);
    for (int dx = 0; dx < cw; dx++) for (int dy = 0; dy < EMO_W; dy++) fbuf[dx * EMO_W + (EMO_W - 1 - dy)] = src[dy * EMO_W + c + dx];
    blit(OX + PW - (y + EMO_W), OY + x + c, fbuf, EMO_W, cw);
  }
}
static void emoTick() {
  static uint32_t t = 0; static int f = 0;
  bool onKeys = cur == SCR_WRITEE && !wShown, onNote = cur == SCR_NOTE, onWrite = cur >= SCR_WRITE && cur <= SCR_WRITEE && !wShown;
  if (!onKeys && !onNote && !onWrite) return;
  if (millis() - t < 90) return;
  t = millis(); f = (f + 1) % EMO_FRAMES;
  const int N = sizeof(EMOJIS) / sizeof(EMOJIS[0]);
  if (onKeys) { for (int i = 0; i < N; i++) emoDraw(i, f, 26 + 88 * (i % 5), 140 + 52 * (i / 5)); }
  int list[24]; int n = emoList(onNote ? vNote : wText, list, onNote ? 10 : 10);
  if (!n) return;
  int skip = 0;
  if (onWrite) { int all[24]; int an = emoList(wText, all, 24); skip = an > 10 ? an - 10 : 0; n = 0; for (int k = skip; k < an && n < 10; k++) list[n++] = all[k]; }
  int x0 = ((448 - (n * 44 - 4)) / 2) & ~1;
  for (int k = 0; k < n; k++) emoDraw(list[k], f, x0 + 44 * k, onNote ? 254 : 84);
}
