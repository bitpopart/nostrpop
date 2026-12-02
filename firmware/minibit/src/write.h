// Note keyboard: write a short note with the touch screen (letters, numbers, a few emojis) and post it to Nostr.
// The four keyboard layers are screens (write, writeu, write2, writee); the key positions are in keys.h (tools/make_write_screens.py).
#pragma once
#include "keys.h"
#define W_MAX 240

// The font has no emojis, so on the screen they show as a short tag; the note itself keeps the real emoji.
static String dispText(const String &in) {
  String o; const char *p = in.c_str();
  while (*p) {
    uint8_t c = (uint8_t)*p;
    if (c < 0x80) { o += (char)c; p++; continue; }
    bool hit = false;
    for (int i = 0; i < (int)(sizeof(WEMO) / sizeof(WEMO[0])); i++) { size_t n = strlen(WEMO[i].u); if (!strncmp(p, WEMO[i].u, n)) { o += WEMO[i].tag; p += n; hit = true; break; } }
    if (hit) continue;
    int n = c >= 0xF0 ? 4 : (c >= 0xE0 ? 3 : 2);
    for (int k = 0; k < n && *p; k++) p++;
    o += '?';
  }
  return o;
}
static void writeDraw() {
  String d = dispText(wText) + "_"; String ln[16]; int n = fWrap(d, ln, 16);
  int first = n > 3 ? n - 3 : 0;
  for (int i = 0; i < 3; i++) {
    Txt t = {FN_COND, first + i < n ? ln[first + i].c_str() : "", COL_WHITE, 0, (int16_t)ax0(FN_COND, 24), (int16_t)(48 + 28 * i + 20)};
    drawField(FLD_WRITE_L0 + i, &t, 1);
  }
  char b[16]; snprintf(b, sizeof(b), "%d/%d", (int)wText.length(), W_MAX);
  Txt c = {FN_SMALL, b, COL_GREY, 2, 424, 112 + 15}; drawField(FLD_WRITE_N, &c, 1);
}
static void writeEnter() { writeDraw(); }
static void writeTap(int dx, int dy) {
  int L = cur - SCR_WRITE; if (L < 0 || L > 3) return;
  const WKey *ks = WKEYS[L]; int best = -1, bd = 1 << 30;
  for (int k = 0; k < NWKEYS[L]; k++) {
    const WKey &h = ks[k];
    int ex = dx < h.x ? h.x - dx : (dx > h.x + h.w - 1 ? dx - (h.x + h.w - 1) : 0);
    int ey = dy < h.y ? h.y - dy : (dy > h.y + h.h - 1 ? dy - (h.y + h.h - 1) : 0);
    int d = ex * ex + ey * ey;
    if (d < bd) { bd = d; best = k; }
  }
  if (best < 0 || bd > 36) return;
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
