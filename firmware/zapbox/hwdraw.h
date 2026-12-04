// Drawing layer between the pixel UI and the AMOLED panel.
// The CO5300 only draws correctly when a window starts on an even pixel and has an even width and height
// (Waveshare's own examples round every update the same way). The UI draws anywhere, so every call goes through
// here: the area is widened to even bounds and the extra pixels get what is on screen there, the dots and the glow.
// The firmware sets hw.fill and hw.blit to the real panel, the PC test sets them to a frame buffer that checks the rule.
#pragma once
#include "pixelui.h"

struct HwIo {
  void (*fill)(int x, int y, int w, int h, uint16_t c);                       // solid, every value even
  void (*blit)(int x, int y, const uint16_t *buf, int w, int h);              // pixels, every value even
};
static HwIo hw = {nullptr, nullptr};

#define HW_S (PX_N * PX_CELL)
static inline int hw_lo(int v) { return v & ~1; }
static inline int hw_hi(int v) { return (v + 1) & ~1; }

// what is on screen at a pixel when only the dots and the glow are there
static uint16_t hw_under(int x, int y) {
  if ((unsigned)x >= (unsigned)HW_S || (unsigned)y >= (unsigned)HW_S) return 0;
  uint8_t c = px_shown[y >> 3][x >> 3];
  if (c && c != 255) {
    bool full = (c == C_QRW || c == C_QRK);
    if (full || ((x & 7) < PX_LIT && (y & 7) < PX_LIT)) return PX_PAL[c];
  }
  return px_glow_px(x, y);
}

static uint16_t hw_buf[8 * HW_S];

// a solid rectangle at any position and size
static void hw_fill(int x, int y, int w, int h, uint16_t c) {
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > HW_S) x1 = HW_S;
  if (y1 > HW_S) y1 = HW_S;
  if (x1 <= x || y1 <= y) return;
  if (!((x | y | x1 | y1) & 1)) { hw.fill(x, y, x1 - x, y1 - y, c); return; }
  int ex0 = hw_lo(x), ex1 = hw_hi(x1), ey0 = hw_lo(y), ey1 = hw_hi(y1), ew = ex1 - ex0;
  for (int yy = ey0; yy < ey1; yy += 8) {
    int bh = ey1 - yy < 8 ? ey1 - yy : 8;
    for (int r = 0; r < bh; r++) {
      uint16_t *row = hw_buf + r * ew;
      bool rin = yy + r >= y && yy + r < y1;
      for (int i = 0; i < ew; i++) row[i] = (rin && ex0 + i >= x && ex0 + i < x1) ? c : hw_under(ex0 + i, yy + r);
    }
    hw.blit(ex0, yy, hw_buf, ew, bh);
  }
}

// the glow behind a region, drawn in bands of up to eight rows
static void hw_bg(int phase, int x, int y, int w, int h) {
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > HW_S) x1 = HW_S;
  if (y1 > HW_S) y1 = HW_S;
  if (x1 <= x || y1 <= y) return;
  int ex0 = hw_lo(x), ex1 = hw_hi(x1), ey0 = hw_lo(y), ey1 = hw_hi(y1), ew = ex1 - ex0;
  for (int yy = ey0; yy < ey1; yy += 8) {
    int bh = ey1 - yy < 8 ? ey1 - yy : 8;
    for (int r = 0; r < bh; r++) px_glow_row(yy + r, ex0, ew, phase, hw_buf + r * ew);
    hw.blit(ex0, yy, hw_buf, ew, bh);
  }
}

// Picture rows arrive one run at a time. Two rows (an even one and the odd one under it) are collected, then every stretch
// that has picture pixels is sent as one block of two rows. Gaps wider than a pixel are left alone, so confetti behind a
// see-through part of the picture stays visible.
static uint16_t hw_fc[2][HW_S];
static uint8_t hw_fcov[2][HW_S];
static int hw_fy = 0;
static bool hw_fopen = false;
static void hw_face_emit(int a, int b) {
  int w = b - a;
  for (int r = 0; r < 2; r++) {
    uint16_t *row = hw_buf + r * w;
    for (int i = 0; i < w; i++) row[i] = hw_fcov[r][a + i] ? hw_fc[r][a + i] : hw_under(a + i, hw_fy + r);
  }
  hw.blit(a, hw_fy, hw_buf, w, 2);
}
static void hw_face_end() {
  if (!hw_fopen) return;
  hw_fopen = false;
  int ca = -1, cb = -1, x = 0;
  while (x < HW_S) {
    while (x < HW_S && !(hw_fcov[0][x] | hw_fcov[1][x])) x++;
    if (x >= HW_S) break;
    int a = x;
    while (x < HW_S && (hw_fcov[0][x] | hw_fcov[1][x])) x++;
    int ra = hw_lo(a), rb = hw_hi(x);
    if (ca >= 0 && ra <= cb) { if (rb > cb) cb = rb; }
    else { if (ca >= 0) hw_face_emit(ca, cb); ca = ra; cb = rb; }
  }
  if (ca >= 0) hw_face_emit(ca, cb);
}
static void hw_face_run(int x, int y, const uint16_t *buf, int w) {
  if (y < 0 || y >= HW_S) return;
  if (x < 0) { buf -= x; w += x; x = 0; }
  if (x + w > HW_S) w = HW_S - x;
  if (w <= 0) return;
  if (hw_fopen && hw_lo(y) != hw_fy) hw_face_end();
  if (!hw_fopen) { hw_fy = hw_lo(y); hw_fopen = true; memset(hw_fcov, 0, sizeof hw_fcov); }
  int r = y & 1;
  for (int i = 0; i < w; i++) { hw_fc[r][x + i] = buf[i]; hw_fcov[r][x + i] = 1; }
}
static void hw_face(const PxFace &f, const PxRect *clip, int nclip) {
  // clip areas are widened to even bounds too, so the pixel pairs next to them are drawn from the picture and not from the glow
  static PxRect ec[PX_MAXTXT + PX_MAXICO + PX_MAXFACE + PX_MAXPAR];
  if (nclip > (int)(sizeof ec / sizeof ec[0])) nclip = (int)(sizeof ec / sizeof ec[0]);
  for (int i = 0; i < nclip; i++) {
    int x0 = hw_lo(clip[i].x), y0 = hw_lo(clip[i].y), x1 = hw_hi(clip[i].x + clip[i].w), y1 = hw_hi(clip[i].y + clip[i].h);
    ec[i] = PxRect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
  }
  px_face_render(f, hw_face_run, nclip ? ec : nullptr, nclip);
  hw_face_end();
}

// confetti: a small block with the piece in it and the dots and glow around it
static void hw_part(const PxPart &p) {
  int x0 = hw_lo(p.x < 0 ? 0 : p.x), y0 = hw_lo(p.y < 0 ? 0 : p.y);
  int x1 = hw_hi(p.x + p.w > HW_S ? HW_S : p.x + p.w), y1 = hw_hi(p.y + p.h > HW_S ? HW_S : p.y + p.h);
  int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0 || w > 32 || h > 32) return;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int px = x0 + i, py = y0 + j;
      bool in = px >= p.x && px < p.x + p.w && py >= p.y && py < p.y + p.h;
      if (in && p.kind) { int dx = 2 * (px - p.x) - (p.w - 1), dy = 2 * (py - p.y) - (p.h - 1); in = dx * dx + dy * dy <= p.w * p.w; }
      hw_buf[j * w + i] = in ? p.col : hw_under(px, py);
    }
  hw.blit(x0, y0, hw_buf, w, h);
}

// icons are drawn into a small canvas that starts as what is on screen, then sent in bands
#define HW_ICOW 256
#define HW_ICOH 16
struct HwCv { uint16_t *b; int ox, oy, w, h; };
static HwCv hw_cv;
static inline void hw_cpx(int x, int y, uint16_t c) {
  x -= hw_cv.ox; y -= hw_cv.oy;
  if ((unsigned)x < (unsigned)hw_cv.w && (unsigned)y < (unsigned)hw_cv.h) hw_cv.b[y * hw_cv.w + x] = c;
}
static void hw_cv_rr(int x, int y, int w, int h, int r, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  if (r < 0) r = 0;
  if (r * 2 > w) r = w / 2;
  if (r * 2 > h) r = h / 2;
  int j0 = hw_cv.oy - y < 0 ? 0 : hw_cv.oy - y, j1 = hw_cv.oy + hw_cv.h - y > h ? h : hw_cv.oy + hw_cv.h - y;
  int i0 = hw_cv.ox - x < 0 ? 0 : hw_cv.ox - x, i1 = hw_cv.ox + hw_cv.w - x > w ? w : hw_cv.ox + hw_cv.w - x;
  for (int j = j0; j < j1; j++)
    for (int i = i0; i < i1; i++) {
      int dx = i < r ? r - 1 - i : (i >= w - r ? i - (w - r) : -1), dy = j < r ? r - 1 - j : (j >= h - r ? j - (h - r) : -1);
      if (dx >= 0 && dy >= 0 && dx * dx + dy * dy > (r - 1) * (r - 1) + (r - 1)) continue;
      hw_cpx(x + i, y + j, c);
    }
}
static void hw_cv_circ(int x, int y, int r, uint16_t c) {
  for (int j = -r; j <= r; j++) {
    if (y + j < hw_cv.oy || y + j >= hw_cv.oy + hw_cv.h) continue;
    for (int i = -r; i <= r; i++) if (i * i + j * j <= r * r) hw_cpx(x + i, y + j, c);
  }
}
static void hw_cv_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
  int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2), maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
  int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2), maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
  if (miny < hw_cv.oy) miny = hw_cv.oy;
  if (maxy > hw_cv.oy + hw_cv.h - 1) maxy = hw_cv.oy + hw_cv.h - 1;
  if (minx < hw_cv.ox) minx = hw_cv.ox;
  if (maxx > hw_cv.ox + hw_cv.w - 1) maxx = hw_cv.ox + hw_cv.w - 1;
  for (int y = miny; y <= maxy; y++)
    for (int x = minx; x <= maxx; x++) {
      long d0 = (long)(x1 - x0) * (y - y0) - (long)(y1 - y0) * (x - x0), d1 = (long)(x2 - x1) * (y - y1) - (long)(y2 - y1) * (x - x1), d2 = (long)(x0 - x2) * (y - y2) - (long)(y0 - y2) * (x - x2);
      if ((d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0)) hw_cpx(x, y, c);
    }
}
static void hw_icon(const PxIcon &ic) {
  PxRect r = px_ico_rect(ic);
  int x0 = hw_lo(r.x < 0 ? 0 : r.x), y0 = hw_lo(r.y < 0 ? 0 : r.y);
  int x1 = hw_hi(r.x + r.w > HW_S ? HW_S : r.x + r.w), y1 = hw_hi(r.y + r.h > HW_S ? HW_S : r.y + r.h);
  if (x1 - x0 > HW_ICOW) x1 = x0 + HW_ICOW;
  int ew = x1 - x0;
  if (ew <= 0 || y1 <= y0) return;
  static uint16_t cvbuf[HW_ICOW * HW_ICOH];
  static const PxCanvas cv = {hw_cv_rr, hw_cv_circ, hw_cv_tri};
  for (int yy = y0; yy < y1; yy += HW_ICOH) {
    int bh = y1 - yy < HW_ICOH ? y1 - yy : HW_ICOH;
    for (int j = 0; j < bh; j++) for (int i = 0; i < ew; i++) cvbuf[j * ew + i] = hw_under(x0 + i, yy + j);
    hw_cv = HwCv{cvbuf, x0, yy, ew, bh};
    px_icon_render(ic, cv);
    hw.blit(x0, yy, cvbuf, ew, bh);
  }
}
