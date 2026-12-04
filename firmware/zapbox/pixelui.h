// ZapBox pixel UI. A 60 x 60 grid of 8 x 8 px cells (7 px lit, 1 px gap) on the 480 x 480 AMOLED.
// Integer math only, so the web preview (preview/pixelui.js) produces identical pixels.
// All screens draw into a cell buffer; px_flush() sends only the cells that changed.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "pixel_font.h"
#include "pixel_icons.h"
#include "pixel_chars.h"
#include "pixel_anims.h"

#define PX_N 60
#define PX_CELL 8
#define PX_LIT 7

static constexpr uint16_t px565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

enum { C_BG = 0, C_ORANGE, C_LED, C_YELLOW, C_RED, C_COPPER, C_MUTED, C_DIM, C_GREEN, C_CYAN, C_PINK, C_QRW, C_QRK, C_COUNT };
static const uint16_t PX_PAL[C_COUNT] = {
  px565(0, 0, 0),        // bg
  px565(249, 115, 22),   // orange, the lit pixel colour
  px565(223, 240, 255),  // led white
  px565(255, 214, 10),   // yellow
  px565(255, 59, 48),    // red
  px565(200, 134, 74),   // copper
  px565(148, 146, 140),  // muted
  px565(40, 40, 45),     // dim
  px565(34, 197, 94),    // green
  px565(56, 189, 248),   // cyan
  px565(255, 120, 170),  // pink
  px565(255, 255, 255),  // QR white, solid 8 x 8
  px565(0, 0, 0),        // QR black, solid 8 x 8
};

typedef void (*PxFill)(int x, int y, int w, int h, uint16_t color565);
typedef bool (*PxQrFn)(void *ctx, int x, int y);

static uint8_t px_cells[PX_N][PX_N];
static uint8_t px_shown[PX_N][PX_N];
static PxFill px_fill = nullptr;
static int px_clip_x0 = 0, px_clip_x1 = PX_N;

// ------------------------------------------------------------------ text layer
// Dots are for faces, icons, the logo and QR codes. Text is real type drawn at full 480 px resolution
// on top of the black cells, so it stays smooth and sharp. Sizes: 0 big (24 pt), 1 small (12 pt), 2 mid (18 pt).
enum { TS_BIG = 0, TS_SMALL = 1, TS_MID = 2 };
enum { TA_LEFT = 0, TA_CENTER = 1, TA_RIGHT = 2 };
static const int PX_CAP[3] = {34, 17, 25};  // cap height in px per size, used to place the baseline

struct PxText {
  int16_t x, y;  // anchor x and baseline y, in px
  uint8_t size, col, align;
  char s[56];
};
struct PxRect { int16_t x, y, w, h; };
// Draws one item with the real font and reports the pixels it covered. Set by the host (device or preview).
typedef void (*PxTextDraw)(const PxText &t, PxRect *covered);
#define PX_MAXTXT 20
static PxText px_txt_cur[PX_MAXTXT], px_txt_old[PX_MAXTXT];
static PxRect px_txt_old_rect[PX_MAXTXT];
static int px_txt_n = 0, px_txt_old_n = 0;
static PxTextDraw px_text_draw = nullptr;

static bool px_same(const PxText &a, const PxText &b) {
  return a.x == b.x && a.y == b.y && a.size == b.size && a.col == b.col && a.align == b.align && strcmp(a.s, b.s) == 0;
}
static void px_txt(int x_px, int y_cell, const char *s, int size, uint8_t col, int align) {
  if (px_txt_n >= PX_MAXTXT || !s || !s[0]) return;
  PxText &t = px_txt_cur[px_txt_n++];
  t.x = (int16_t)x_px;
  t.y = (int16_t)(y_cell * PX_CELL + PX_CAP[size]);
  if (col == C_ORANGE || col == C_MUTED || col == C_CYAN) col = C_LED;  // the glow is orange, so text is white or yellow
  t.size = (uint8_t)size; t.col = col; t.align = (uint8_t)align;
  strncpy(t.s, s, sizeof t.s - 1);
  t.s[sizeof t.s - 1] = 0;
}
static void px_text_c(int y_cell, const char *s, int size, uint8_t col) { px_txt(PX_N * PX_CELL / 2, y_cell, s, size, col, TA_CENTER); }

// shorten for the screen: keep the head and add two dots
static void px_trunc(const char *s, int maxc, char *out) {
  int n = (int)strlen(s);
  if (n <= maxc) { strcpy(out, s); return; }
  memcpy(out, s, maxc - 2);
  out[maxc - 2] = '.'; out[maxc - 1] = '.'; out[maxc] = 0;
}
// head, two dots, tail. For keys.
static void px_mid(const char *s, int head, int tail, char *out) {
  int n = (int)strlen(s);
  if (n <= head + tail + 2) { strcpy(out, s); return; }
  memcpy(out, s, head);
  out[head] = '.'; out[head + 1] = '.';
  memcpy(out + head + 2, s + n - tail, tail);
  out[head + 2 + tail] = 0;
}

static void px_fmt(uint64_t v, char *out) {
  char tmp[24];
  snprintf(tmp, sizeof tmp, "%llu", (unsigned long long)v);
  int len = (int)strlen(tmp), o = 0;
  for (int i = 0; i < len; i++) {
    if (i > 0 && (len - i) % 3 == 0) out[o++] = ',';
    out[o++] = tmp[i];
  }
  out[o] = 0;
}

// ------------------------------------------------------------------ icon layer
// Icons are smooth vector shapes (see tools/gen_icons.py), drawn at full resolution in the style of a rounded tile
// with a thin coloured outline. The host supplies three drawing calls; everything else is built from them.
#define PX_MAXICO 10
#define PX_TILE_BG px565(16, 16, 20)
struct PxIcon { int16_t x, y, size; uint8_t id, col, state, tile; };  // tile: 0 none, 1 rounded tile, 2 black outline
struct PxCanvas {
  void (*rr)(int x, int y, int w, int h, int r, uint16_t c);
  void (*circ)(int x, int y, int r, uint16_t c);
  void (*tri)(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
};
typedef void (*PxIconDraw)(const PxIcon &ic);
static PxIcon px_ico_cur[PX_MAXICO], px_ico_old[PX_MAXICO];
static int px_ico_n = 0, px_ico_old_n = 0;
static PxIconDraw px_icon_draw = nullptr;

static bool px_ico_same(const PxIcon &a, const PxIcon &b) {
  return a.x == b.x && a.y == b.y && a.size == b.size && a.id == b.id && a.col == b.col && a.state == b.state && a.tile == b.tile;
}
static void px_ico(int id, int x_px, int y_px, int size, uint8_t col, int state, int tile) {
  if (px_ico_n >= PX_MAXICO) return;
  PxIcon &i = px_ico_cur[px_ico_n++];
  i.x = (int16_t)x_px; i.y = (int16_t)y_px; i.size = (int16_t)size;
  i.id = (uint8_t)id; i.col = col; i.state = (uint8_t)state; i.tile = (uint8_t)tile;
}

static void px_thick(const PxCanvas &cv, float x0, float y0, float x1, float y1, float w, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
  float r = w / 2;
  if (len > 0.01f) {
    float nx = -dy / len * r, ny = dx / len * r;
    cv.tri((int)lroundf(x0 + nx), (int)lroundf(y0 + ny), (int)lroundf(x0 - nx), (int)lroundf(y0 - ny), (int)lroundf(x1 + nx), (int)lroundf(y1 + ny), c);
    cv.tri((int)lroundf(x0 - nx), (int)lroundf(y0 - ny), (int)lroundf(x1 - nx), (int)lroundf(y1 - ny), (int)lroundf(x1 + nx), (int)lroundf(y1 + ny), c);
  }
  cv.circ((int)lroundf(x0), (int)lroundf(y0), (int)lroundf(r), c);
  cv.circ((int)lroundf(x1), (int)lroundf(y1), (int)lroundf(r), c);
}
static uint16_t px_halve(uint16_t c) { return (uint16_t)((c >> 1) & 0x7BEF); }

static void px_icon_render(const PxIcon &ic, const PxCanvas &cv) {
  if (ic.tile == 2) {  // black outline behind the glyph, for icons that sit on the burst background
    PxIcon o = ic;
    o.size = (int16_t)(ic.size * 125 / 100); o.col = C_BG; o.tile = 0; o.state = 100;
    px_icon_render(o, cv);
  }
  float s = ic.size / 100.0f;
  uint16_t col = PX_PAL[ic.col], dim = PX_PAL[C_DIM], bg = 0;
  if (ic.tile == 1) {
    int e = ic.size * 14 / 10;
    bg = PX_TILE_BG;
    cv.rr(ic.x - e / 2, ic.y - e / 2, e, e, e / 4, px_halve(col));
    cv.rr(ic.x - e / 2 + 3, ic.y - e / 2 + 3, e - 6, e - 6, e / 4 - 3, bg);
  }
  const PxOp *ops = PX_ICONS[ic.id];
  for (int n = 0; n < PX_ICON_LEN[ic.id]; n++) {
    const PxOp &o = ops[n];
    uint16_t c = (o.tier == 0 || ic.state >= o.tier) ? col : dim;
    float x = ic.x, y = ic.y;
    switch (o.t) {
      case 'L': px_thick(cv, x + o.v[0] * s, y + o.v[1] * s, x + o.v[2] * s, y + o.v[3] * s, o.sw * s, c); break;
      case 'T': cv.tri((int)lroundf(x + o.v[0] * s), (int)lroundf(y + o.v[1] * s), (int)lroundf(x + o.v[2] * s), (int)lroundf(y + o.v[3] * s),
                       (int)lroundf(x + o.v[4] * s), (int)lroundf(y + o.v[5] * s), c); break;
      case 'C': cv.circ((int)lroundf(x + o.v[0] * s), (int)lroundf(y + o.v[1] * s), (int)lroundf(o.v[2] * s), c); break;
      case 'R': cv.rr((int)lroundf(x + (o.v[0] - o.v[2] / 2.0f) * s), (int)lroundf(y + (o.v[1] - o.v[3] / 2.0f) * s), (int)lroundf(o.v[2] * s),
                      (int)lroundf(o.v[3] * s), (int)lroundf(o.v[4] * s), c); break;
      case 'S': {
        int w = (int)lroundf(o.v[2] * s), h = (int)lroundf(o.v[3] * s), sw = (int)lroundf(o.sw * s), r = (int)lroundf(o.v[4] * s);
        int x0 = (int)lroundf(x + o.v[0] * s) - w / 2, y0 = (int)lroundf(y + o.v[1] * s) - h / 2;
        cv.rr(x0, y0, w, h, r, c);
        cv.rr(x0 + sw, y0 + sw, w - 2 * sw, h - 2 * sw, r > sw ? r - sw : 0, bg);
        break;
      }
      case 'P': {
        int w = (int)lroundf(o.v[2] * s * ic.state / 100.0f);
        if (w > 0) cv.rr((int)lroundf(x + o.v[0] * s), (int)lroundf(y + (o.v[1] - o.v[3] / 2.0f) * s), w, (int)lroundf(o.v[3] * s), (int)lroundf(o.v[4] * s), c);
        break;
      }
      case 'A': {
        float r = o.v[2] * s, a0 = o.v[3] * 0.0174533f, a1 = o.v[4] * 0.0174533f;
        int seg = 14;
        float px0 = x + o.v[0] * s + r * cosf(a0), py0 = y + o.v[1] * s + r * sinf(a0);
        for (int i = 1; i <= seg; i++) {
          float a = a0 + (a1 - a0) * i / seg;
          float px1 = x + o.v[0] * s + r * cosf(a), py1 = y + o.v[1] * s + r * sinf(a);
          px_thick(cv, px0, py0, px1, py1, o.sw * s, c);
          px0 = px1; py0 = py1;
        }
        break;
      }
    }
  }
}
static int px_ico_ext(const PxIcon &i) { return (i.tile == 1 ? i.size * 14 / 10 : i.size * 135 / 100) + 6; }

// Every screen has a round glow behind it: orange in the middle, fading to black towards the sides.
// px_glow_row() gives w pixels of one row of it as 565 colours, starting at x0. The phase (0 to 3) mixes in white, used to flash on a zap.
// The host draws a region of it with bgDraw(phase, x, y, w, h).
#define PX_GLOW_CX 240
#define PX_GLOW_CY 216
#define PX_GLOW_R2 67600  // radius 260 px
#define PX_GLOW_N 265
static const int PX_GLOW_WHITE[4] = {0, 140, 280, 450};  // per mille of white mixed in
static uint16_t px_glow_lut[4][PX_GLOW_N];
static bool px_glow_ready[4] = {false, false, false, false};
static void px_glow_prep(int phase) {
  if (!px_glow_ready[phase]) {
    long wt = PX_GLOW_WHITE[phase];
    long R = 249 + (255 - 249) * wt / 1000, G = 115 + (255 - 115) * wt / 1000, B = 22 + (255 - 22) * wt / 1000;
    for (int i = 0; i < PX_GLOW_N; i++) {
      long r2 = i * 256L + 128;
      long k = 1000 - r2 * 1000 / PX_GLOW_R2;  // brightness falls with the square of the distance
      if (k < 0) k = 0;
      px_glow_lut[phase][i] = px565((int)(R * k / 1000), (int)(G * k / 1000), (int)(B * k / 1000));
    }
    px_glow_ready[phase] = true;
  }
}
static void px_glow_row(int y, int x0, int w, int phase, uint16_t *row) {
  if (phase < 0) phase = 0;
  if (phase > 3) phase = 3;
  px_glow_prep(phase);
  long dy = y - PX_GLOW_CY, dy2 = dy * dy;
  for (int i = 0; i < w; i++) {
    long dx = x0 + i - PX_GLOW_CX;
    long k = (dx * dx + dy2) >> 8;
    row[i] = k >= PX_GLOW_N ? 0 : px_glow_lut[phase][k];
  }
}
typedef void (*PxBgDraw)(int phase, int x, int y, int w, int h);
static PxBgDraw px_bg_draw = nullptr;
static int px_bg_cur = 0, px_bg_old = -1;
static void px_bg(int phase) { px_bg_cur = phase; }
// the colour of the background at one pixel, for blending the soft edges of a picture
static uint16_t px_glow_px(int x, int y) {
  if (px_bg_old < 0) return 0;
  int phase = px_bg_old > 3 ? 3 : px_bg_old;
  px_glow_prep(phase);
  long dx = x - PX_GLOW_CX, dy = y - PX_GLOW_CY, k = (dx * dx + dy * dy) >> 8;
  return k >= PX_GLOW_N ? 0 : px_glow_lut[phase][k];
}

// ------------------------------------------------------------------ picture layer
// The characters are the Zapicons, stored run length coded in flash (pixel_chars.h) in two sizes.
// A picture is drawn at any size up to 240 px by nearest neighbour scaling from the closer stored size.
struct PxFace { int16_t x, y, size; uint16_t id; };  // id: a Zapicon, the logo, or from PX_ANIM_BASE one frame of a full-screen animation
typedef void (*PxRunDraw)(int x, int y, const uint16_t *buf, int w);  // one horizontal run of opaque pixels
typedef void (*PxFaceDraw)(const PxFace &f, const PxRect *clip, int nclip);  // clip: only draw inside these rectangles
#define PX_MAXFACE 2
#define PX_PIC_MAX 480
static PxFace px_fac_cur[PX_MAXFACE], px_fac_old[PX_MAXFACE];
static int px_fac_n = 0, px_fac_old_n = 0;
static PxFaceDraw px_face_draw = nullptr;
static bool px_fac_same(const PxFace &a, const PxFace &b) { return a.x == b.x && a.y == b.y && a.size == b.size && a.id == b.id; }
static void px_face(int x, int y, int size, int id) {
  if (px_fac_n >= PX_MAXFACE) return;
  if (size > PX_PIC_MAX) size = PX_PIC_MAX;
  if (id < 0 || (id > PX_LOGO_ID && id < PX_ANIM_BASE) || id >= PX_ANIM_BASE + PX_AN_N * PX_AN_FRAMES) id = 0;
  PxFace &f = px_fac_cur[px_fac_n++];
  f.x = (int16_t)x; f.y = (int16_t)y; f.size = (int16_t)size; f.id = (uint16_t)id;
}
static void px_face_extent(const PxFace &f, int *x0, int *y0, int *x1, int *y1) {
  int h = f.size / 2 + 1;
  *x0 = f.x - h; *x1 = f.x + h; *y0 = f.y - h; *y1 = f.y + h;
}
static bool px_face_is_anim(const PxFace &f) { return f.id >= PX_ANIM_BASE; }
// A frame of a full-screen animation: 240 x 240 stored, drawn at twice the size. Without a clip every row is composed here
// (the glow with the picture on top) and sent as one run, so the old frame never has to be wiped first. With a clip only the
// visible pixels are drawn, so confetti behind the picture stays visible where the picture is see-through.
static void px_anim_render(const PxFace &f, PxRunDraw draw, const PxRect *clip = nullptr, int nclip = 0) {
  const int S = PX_AN_S, T = f.size, x0 = f.x - T / 2, y0 = f.y - T / 2;
  const int ai = (f.id - PX_ANIM_BASE) / PX_AN_FRAMES, fr = (f.id - PX_ANIM_BASE) % PX_AN_FRAMES;
  const uint8_t *p = PX_AN_RLE + PX_AN_OFF[ai * PX_AN_FRAMES + fr];
  const uint16_t *pal = PX_AN_PAL[ai];
  static uint16_t row[PX_N * PX_CELL], src[PX_AN_S];
  static uint8_t sa[PX_AN_S];  // 0 see-through, 1 to 3 a soft black edge (25, 50, 75 percent), 4 solid
  int xa = x0 < 0 ? 0 : x0, xb = x0 + T > PX_N * PX_CELL ? PX_N * PX_CELL : x0 + T;
  const int phase = px_bg_old < 0 ? 0 : (px_bg_old > 3 ? 3 : px_bg_old);
  for (int sy = 0; sy < S; sy++) {
    int x = 0;
    while (x < S) {
      int n = p[0], ix = p[1];
      p += 2;
      for (int k = 0; k < n && x + k < S; k++) { src[x + k] = ix ? pal[ix] : 0; sa[x + k] = ix == 0 ? 0 : (ix >= 29 ? (uint8_t)(ix - 28) : 4); }
      x += n;
    }
    for (int dy = 0; dy < 2; dy++) {
      int py = y0 + sy * 2 + dy;
      if (py < 0 || py >= PX_N * PX_CELL || xb <= xa) continue;
      if (nclip) {
        bool any = false;
        for (int k = 0; k < nclip && !any; k++) any = py >= clip[k].y && py < clip[k].y + clip[k].h;
        if (!any) continue;
      }
      if (!nclip) px_glow_row(py, xa, xb - xa, phase, row);
      else for (int i = 0; i < xb - xa; i++) row[i] = 0;
      for (int i = 0; i < xb - xa; i++) {
        int sx = (xa + i - x0) >> 1, a = sa[sx];
        if (a == 4) row[i] = src[sx];
        else if (a) {
          uint16_t bg = nclip ? px_glow_px(xa + i, py) : row[i];
          int al = a * 64;
          int rr = ((bg >> 11) * (255 - al) + 127) / 255, gg = (((bg >> 5) & 63) * (255 - al) + 127) / 255, bb = ((bg & 31) * (255 - al) + 127) / 255;
          row[i] = (uint16_t)((rr << 11) | (gg << 5) | bb);
        } else if (nclip) row[i] = 0;
      }
      if (!nclip) { draw(xa, py, row, xb - xa); continue; }
      // clipped: only the visible pixels, inside the clip rectangles
      int i = 0;
      while (i < xb - xa) {
        while (i < xb - xa && !row[i]) i++;
        int e = i;
        while (e < xb - xa && row[e]) e++;
        if (e > i) {
          for (int k = 0; k < nclip; k++) {
            if (py < clip[k].y || py >= clip[k].y + clip[k].h) continue;
            int ca = xa + i > clip[k].x ? xa + i : clip[k].x, cb = xa + e < clip[k].x + clip[k].w ? xa + e : clip[k].x + clip[k].w;
            if (cb > ca) draw(ca, py, row + (ca - xa), cb - ca);
          }
        }
        i = e;
      }
    }
  }
}
// Decodes the picture row by row, scales it with bilinear sampling and hands every visible run to draw().
// Edge pixels carry a little transparency (palette entries 29 to 31 are black at 25, 50 and 75 percent), and they are
// blended with the background here, so the outline is smooth instead of jagged.
static void px_face_render(const PxFace &f, PxRunDraw draw, const PxRect *clip = nullptr, int nclip = 0) {
  if (px_face_is_anim(f)) { px_anim_render(f, draw, clip, nclip); return; }
  const bool small = f.size <= 110;
  const int S = small ? PX_CHS_S : PX_CHL_S;
  const uint8_t *p = (small ? PX_CHS_RLE : PX_CHL_RLE) + (small ? PX_CHS_OFF : PX_CHL_OFF)[f.id];
  const uint16_t *pal = small ? PX_CHS_PAL[f.id] : PX_CHL_PAL[f.id];
  static uint16_t rc[2][192], dst[PX_PIC_MAX];
  static uint8_t ra[2][192];
  static int16_t cx0[PX_PIC_MAX];
  static uint8_t cwx[PX_PIC_MAX];
  const int T = f.size, x0 = f.x - T / 2, y0 = f.y - T / 2;
  for (int x = 0; x < T; x++) {
    int fx = ((2 * x + 1) * S * 128) / T - 128;
    if (fx < 0) fx = 0;
    int i = fx >> 8;
    if (i >= S - 1) { i = S - 1; cwx[x] = 0; } else cwx[x] = (uint8_t)(fx & 255);
    cx0[x] = (int16_t)i;
  }
  int sy = -1;
  for (int y = 0; y < T; y++) {
    int fy = ((2 * y + 1) * S * 128) / T - 128;
    if (fy < 0) fy = 0;
    int r0 = fy >> 8, wy = fy & 255, r1;
    if (r0 >= S - 1) { r0 = S - 1; r1 = S - 1; wy = 0; } else r1 = r0 + 1;
    while (sy < r1) {  // decode up to the lower row needed
      sy++;
      uint16_t *c = rc[sy & 1];
      uint8_t *a = ra[sy & 1];
      int x = 0;
      while (x < S) {
        int n = p[0], ix = p[1];
        p += 2;
        for (int k = 0; k < n && x + k < S; k++) {
          c[x + k] = ix ? pal[ix] : 0;
          a[x + k] = ix == 0 ? 0 : (ix >= 29 ? (ix - 28) * 64 : 255);
        }
        x += n;
      }
    }
    int py = y0 + y;
    if (py < 0 || py >= PX_N * PX_CELL) continue;
    if (nclip) {
      bool any = false;
      for (int k = 0; k < nclip && !any; k++) any = py >= clip[k].y && py < clip[k].y + clip[k].h;
      if (!any) continue;
    }
    const uint16_t *cA = rc[r0 & 1], *cB = rc[r1 & 1];
    const uint8_t *aA = ra[r0 & 1], *aB = ra[r1 & 1];
    for (int x = 0; x < T; x++) {
      int i0 = cx0[x], i1 = i0 + 1 < S ? i0 + 1 : S - 1, wx = cwx[x];
      long w00 = (long)(256 - wx) * (256 - wy) * aA[i0], w10 = (long)wx * (256 - wy) * aA[i1];
      long w01 = (long)(256 - wx) * wy * aB[i0], w11 = (long)wx * wy * aB[i1];
      long tot = w00 + w10 + w01 + w11;
      int a = (int)(tot >> 16);
      if (a < 8) { dst[x] = 0; continue; }
      uint16_t c00 = cA[i0], c10 = cA[i1], c01 = cB[i0], c11 = cB[i1];
      long r = w00 * (c00 >> 11) + w10 * (c10 >> 11) + w01 * (c01 >> 11) + w11 * (c11 >> 11);
      long g = w00 * ((c00 >> 5) & 63) + w10 * ((c10 >> 5) & 63) + w01 * ((c01 >> 5) & 63) + w11 * ((c11 >> 5) & 63);
      long b = w00 * (c00 & 31) + w10 * (c10 & 31) + w01 * (c01 & 31) + w11 * (c11 & 31);
      int rr = (int)(r / tot), gg = (int)(g / tot), bb = (int)(b / tot);
      if (a < 250) {
        uint16_t bg = px_glow_px(x0 + x, py);
        rr = (rr * a + (bg >> 11) * (255 - a) + 127) / 255;
        gg = (gg * a + ((bg >> 5) & 63) * (255 - a) + 127) / 255;
        bb = (bb * a + (bg & 31) * (255 - a) + 127) / 255;
      }
      uint16_t col = (uint16_t)((rr << 11) | (gg << 5) | bb);
      dst[x] = col ? col : 0x0841;
    }
    int x = 0;
    while (x < T) {
      while (x < T && !dst[x]) x++;
      int e = x;
      while (e < T && dst[e]) e++;
      if (e > x) {
        int a = x0 + x, b = x0 + e;
        if (a < 0) a = 0;
        if (b > PX_N * PX_CELL) b = PX_N * PX_CELL;
        if (b > a) {
          if (!nclip) draw(a, py, dst + (a - x0), b - a);
          else
            for (int k = 0; k < nclip; k++) {
              if (py < clip[k].y || py >= clip[k].y + clip[k].h) continue;
              int ca = a > clip[k].x ? a : clip[k].x, cb = b < clip[k].x + clip[k].w ? b : clip[k].x + clip[k].w;
              if (cb > ca) draw(ca, py, dst + (ca - x0), cb - ca);
            }
        }
      }
      x = e;
    }
  }
}


// ------------------------------------------------------------------ confetti layer
// Small coloured pieces that fly out on a zap. Their positions are a pure function of the frame number.
struct PxPart { int16_t x, y, w, h; uint16_t col; uint8_t kind; };  // kind 0 rectangle, 1 disc
typedef void (*PxPartDraw)(const PxPart &p);
#define PX_MAXPAR 80
static PxPart px_par_cur[PX_MAXPAR], px_par_old[PX_MAXPAR];
static int px_par_n = 0, px_par_old_n = 0;
static PxPartDraw px_part_draw = nullptr;
static const int8_t PX_DIR[16][2] = {{100, 0}, {92, 38}, {71, 71}, {38, 92}, {0, 100}, {-38, 92}, {-71, 71}, {-92, 38}, {-100, 0}, {-92, -38}, {-71, -71}, {-38, -92}, {0, -100}, {38, -92}, {71, -71}, {92, -38}};
// two waves of pieces from the middle (cx, cy); the picture is drawn over them, so they come out from behind it
static void px_confetti(int f, int cx, int cy) {
  static const uint8_t cols[6] = {C_YELLOW, C_LED, C_PINK, C_CYAN, C_GREEN, C_RED};
  for (int wave = 0; wave < 2; wave++) {
    int t = f - (wave ? 20 : 2), n = wave ? 24 : 48;
    if (t < 0) continue;
    int tt = t < 10 ? t : 10;
    int s = 16 * tt - tt * tt / 2;
    for (int i = 0; i < n && px_par_n < PX_MAXPAR; i++) {
      int k = i + wave * 40;
      int d = (k * 7) % 16, sp = 60 + (k * 37) % 70;
      int x = cx + PX_DIR[d][0] * sp * s / 4500;
      int y = cy + (PX_DIR[d][1] - 30) * sp * s / 4500 + t * t / 4;
      int size = 8 + (k % 4) * 3;
      bool disc = k % 5 == 0, flip = ((f + k) / 2) & 1;
      int w = disc ? size - 1 : (flip ? size / 2 + 2 : size), h = disc ? size - 1 : (flip ? size : size / 2 + 2);
      if (x - w / 2 < 0 || x + w > PX_N * PX_CELL || y - h / 2 < 0 || y + h > PX_N * PX_CELL) continue;
      PxPart &p = px_par_cur[px_par_n++];
      p.x = (int16_t)(x - w / 2); p.y = (int16_t)(y - h / 2); p.w = (int16_t)w; p.h = (int16_t)h;
      p.col = PX_PAL[cols[(k * 5) % 6]]; p.kind = disc ? 1 : 0;
    }
  }
}

// ------------------------------------------------------------------ buffer and flush
static void px_full() {
  if (px_fill) px_fill(0, 0, PX_N * PX_CELL, PX_N * PX_CELL, 0);
  memset(px_shown, 0, sizeof px_shown);
  px_txt_old_n = 0;
  px_ico_old_n = 0;
  px_fac_old_n = 0;
  px_bg_old = -1;
  px_par_old_n = 0;
}
static void px_begin(PxFill fill, PxTextDraw draw, PxIconDraw idraw, PxFaceDraw fdraw, PxBgDraw bdraw = nullptr, PxPartDraw pdraw = nullptr) {
  px_bg_draw = bdraw;
  px_part_draw = pdraw;
  px_fill = fill;
  px_text_draw = draw;
  px_icon_draw = idraw;
  px_face_draw = fdraw;
  px_full();
}
static void px_clear() { memset(px_cells, 0, sizeof px_cells); px_txt_n = 0; px_ico_n = 0; px_fac_n = 0; px_par_n = 0; px_bg_cur = 0; }
static inline void px_set(int x, int y, uint8_t c) {
  if (x < px_clip_x0 || x >= px_clip_x1 || y < 0 || y >= PX_N) return;
  px_cells[y][x] = c;
}
static bool px_hit(const PxRect &a, const PxRect &b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
static PxRect px_ico_rect(const PxIcon &i) {
  int e = px_ico_ext(i);
  return PxRect{(int16_t)(i.x - e / 2), (int16_t)(i.y - e / 2), (int16_t)e, (int16_t)e};
}
static bool px_touches(const PxRect &r, uint8_t chg[PX_N][PX_N]) {
  int x0 = r.x < 0 ? 0 : r.x / PX_CELL, y0 = r.y < 0 ? 0 : r.y / PX_CELL;
  int x1 = (r.x + r.w - 1) / PX_CELL, y1 = (r.y + r.h - 1) / PX_CELL;
  if (x1 >= PX_N) x1 = PX_N - 1;
  if (y1 >= PX_N) y1 = PX_N - 1;
  for (int cy = y0; cy <= y1; cy++)
    for (int cx = x0; cx <= x1; cx++) if (chg[cy][cx]) return true;
  return false;
}
// clears a rectangle back to the background (the glow when there is one, otherwise black)
static void px_wipe(int x, int y, int w, int h) {
  if (px_bg_draw && px_bg_old >= 0) px_bg_draw(px_bg_old, x, y, w, h);
  else px_fill(x, y, w, h, 0);
}
static void px_erase(PxRect r, PxRect *erased, int *ne) {
  if (r.x < 0) { r.w += r.x; r.x = 0; }
  if (r.y < 0) { r.h += r.y; r.y = 0; }
  if (r.x + r.w > PX_N * PX_CELL) r.w = PX_N * PX_CELL - r.x;
  if (r.y + r.h > PX_N * PX_CELL) r.h = PX_N * PX_CELL - r.y;
  if (r.w <= 0 || r.h <= 0) return;
  // the panel only takes even-aligned windows, so the erased area is widened to even bounds here, before the cells it covers are marked
  { int x1 = (r.x + r.w + 1) & ~1, y1 = (r.y + r.h + 1) & ~1; r.x &= ~1; r.y &= ~1; r.w = (int16_t)(x1 - r.x); r.h = (int16_t)(y1 - r.y); }
  px_wipe(r.x, r.y, r.w, r.h);
  erased[(*ne)++] = r;
  for (int cy = r.y / PX_CELL; cy <= (r.y + r.h - 1) / PX_CELL; cy++)
    for (int cx = r.x / PX_CELL; cx <= (r.x + r.w - 1) / PX_CELL; cx++) px_shown[cy][cx] = 255;  // redraw the cell
}
static void px_flush() {
  if (!px_fill) return;
  // a new background phase repaints everything
  if (px_bg_cur != px_bg_old) {
    px_bg_old = px_bg_cur;
    px_wipe(0, 0, PX_N * PX_CELL, PX_N * PX_CELL);
    memset(px_shown, 0, sizeof px_shown);
    px_txt_old_n = 0; px_ico_old_n = 0; px_fac_old_n = 0; px_par_old_n = 0;
  }
  // 1. erase text and icons that are gone or changed, and note the areas touched
  PxRect erased[PX_MAXTXT + PX_MAXICO + PX_MAXFACE + PX_MAXPAR];
  int ne = 0;
  for (int i = 0; i < px_txt_old_n; i++) {
    bool keep = false;
    for (int j = 0; j < px_txt_n && !keep; j++) keep = px_same(px_txt_old[i], px_txt_cur[j]);
    if (!keep) px_erase(px_txt_old_rect[i], erased, &ne);
  }
  for (int i = 0; i < px_ico_old_n; i++) {
    bool keep = false;
    for (int j = 0; j < px_ico_n && !keep; j++) keep = px_ico_same(px_ico_old[i], px_ico_cur[j]);
    if (!keep) px_erase(px_ico_rect(px_ico_old[i]), erased, &ne);
  }
  // faces: no black fill, the dots underneath are repainted instead
  for (int i = 0; i < px_fac_old_n; i++) {
    bool keep = false;
    for (int j = 0; j < px_fac_n && !keep; j++) keep = px_fac_same(px_fac_old[i], px_fac_cur[j]);
    // the next frame of an animation composes every row itself, so the old one is not wiped (that would flicker)
    for (int j = 0; j < px_fac_n && !keep; j++)
      keep = px_face_is_anim(px_fac_old[i]) && px_face_is_anim(px_fac_cur[j]) && px_fac_old[i].x == px_fac_cur[j].x && px_fac_old[i].y == px_fac_cur[j].y && px_fac_old[i].size == px_fac_cur[j].size && px_bg_old >= 0;
    if (keep) continue;
    int x0, y0, x1, y1;
    px_face_extent(px_fac_old[i], &x0, &y0, &x1, &y1);
    for (int cy = (y0 < 0 ? 0 : y0 / PX_CELL); cy <= y1 / PX_CELL && cy < PX_N; cy++)
      for (int cx = (x0 < 0 ? 0 : x0 / PX_CELL); cx <= x1 / PX_CELL && cx < PX_N; cx++) px_shown[cy][cx] = 255;
    PxRect r = PxRect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
    if (px_bg_old >= 0) { px_erase(r, erased, &ne); continue; }
    erased[ne++] = r;
  }
  // confetti pieces move every frame, so all of last frame's are cleared
  for (int i = 0; i < px_par_old_n; i++) px_erase(PxRect{(int16_t)(px_par_old[i].x - 1), (int16_t)(px_par_old[i].y - 1), (int16_t)(px_par_old[i].w + 2), (int16_t)(px_par_old[i].h + 2)}, erased, &ne);
  // 2. dots
  static uint8_t chg[PX_N][PX_N];
  memset(chg, 0, sizeof chg);
  for (int y = 0; y < PX_N; y++) {
    for (int x = 0; x < PX_N; x++) {
      uint8_t n = px_cells[y][x], o = px_shown[y][x];
      if (n == o) continue;
      if (px_bg_old >= 0 && n == 0) {  // nothing to paint, the background shows
        if (o != 255) px_wipe(x * PX_CELL, y * PX_CELL, PX_CELL, PX_CELL);
        chg[y][x] = 1; px_shown[y][x] = 0; continue;
      }
      chg[y][x] = 1;
      bool so = (o == C_QRW || o == C_QRK), sn = (n == C_QRW || n == C_QRK);
      int X = x * PX_CELL, Y = y * PX_CELL;
      if ((so && !sn) || (o == 255 && px_bg_old < 0)) px_wipe(X, Y, PX_CELL, PX_CELL);
      px_shown[y][x] = n;  // set first: the drawing layer reads it for the pixels around the dot
      if (sn) px_fill(X, Y, PX_CELL, PX_CELL, PX_PAL[n]);
      else px_fill(X, Y, PX_LIT, PX_LIT, PX_PAL[n]);
    }
  }
  // 3. draw new items, and old ones that an erase or a redrawn dot may have clipped
  static PxText nt[PX_MAXTXT];
  static PxRect nr[PX_MAXTXT];
  for (int j = 0; j < px_txt_n; j++) {
    int from = -1;
    for (int i = 0; i < px_txt_old_n; i++) if (px_same(px_txt_old[i], px_txt_cur[j])) { from = i; break; }
    bool draw = from < 0;
    if (!draw) {
      nr[j] = px_txt_old_rect[from];
      for (int k = 0; k < ne && !draw; k++) draw = px_hit(nr[j], erased[k]);
      if (!draw) draw = px_touches(nr[j], chg);  // a dot redrawn under the text would cover part of it
    }
    if (draw && px_text_draw) px_text_draw(px_txt_cur[j], &nr[j]);
    else if (draw) nr[j] = PxRect{0, 0, 0, 0};
    nt[j] = px_txt_cur[j];
  }
  for (int j = 0; j < px_txt_n; j++) { px_txt_old[j] = nt[j]; px_txt_old_rect[j] = nr[j]; }
  px_txt_old_n = px_txt_n;
  for (int j = 0; j < px_ico_n; j++) {
    bool same = false;
    for (int i = 0; i < px_ico_old_n && !same; i++) same = px_ico_same(px_ico_old[i], px_ico_cur[j]);
    bool draw = !same;
    if (same) {
      PxRect r = px_ico_rect(px_ico_cur[j]);
      for (int k = 0; k < ne && !draw; k++) draw = px_hit(r, erased[k]);
      if (!draw) draw = px_touches(r, chg);
    }
    if (draw && px_icon_draw) px_icon_draw(px_ico_cur[j]);
  }
  for (int j = 0; j < px_ico_n; j++) px_ico_old[j] = px_ico_cur[j];
  px_ico_old_n = px_ico_n;
  bool anim_drawn = false;
  for (int j = 0; j < px_fac_n; j++) {
    bool same = false;
    for (int i = 0; i < px_fac_old_n && !same; i++) same = px_fac_same(px_fac_old[i], px_fac_cur[j]);
    bool draw = !same;
    if (same) {
      int x0, y0, x1, y1;
      px_face_extent(px_fac_cur[j], &x0, &y0, &x1, &y1);
      PxRect r = PxRect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
      for (int k = 0; k < ne && !draw; k++) draw = px_hit(r, erased[k]);
      if (!draw) draw = px_touches(r, chg);
    }
    if (draw && px_face_draw) { px_face_draw(px_fac_cur[j], nullptr, 0); if (px_face_is_anim(px_fac_cur[j])) anim_drawn = true; }
  }
  for (int j = 0; j < px_fac_n; j++) px_fac_old[j] = px_fac_cur[j];
  px_fac_old_n = px_fac_n;
  // confetti goes on top of everything
  for (int j = 0; j < px_par_n; j++)
    if (px_part_draw) px_part_draw(px_par_cur[j]);
  // the pieces fly out from behind the picture, so it is drawn again over them where they overlap
  static PxRect clips[PX_MAXPAR * 2];
  for (int j = 0; j < px_fac_n && px_face_draw; j++) {
    int x0, y0, x1, y1, n = 0;
    px_face_extent(px_fac_cur[j], &x0, &y0, &x1, &y1);
    PxRect fr = PxRect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
    for (int i = 0; i < px_par_old_n; i++) {
      PxRect r = PxRect{(int16_t)(px_par_old[i].x - 1), (int16_t)(px_par_old[i].y - 1), (int16_t)(px_par_old[i].w + 2), (int16_t)(px_par_old[i].h + 2)};
      if (px_hit(fr, r)) clips[n++] = r;
    }
    for (int i = 0; i < px_par_n; i++) {
      PxRect r = PxRect{px_par_cur[i].x, px_par_cur[i].y, px_par_cur[i].w, px_par_cur[i].h};
      if (px_hit(fr, r)) clips[n++] = r;
    }
    if (n) { px_face_draw(px_fac_cur[j], clips, n); if (px_face_is_anim(px_fac_cur[j])) anim_drawn = true; }
  }
  // an animation covers the whole screen, so the text goes on top of it again, over the confetti too
  if (anim_drawn && px_text_draw)
    for (int j = 0; j < px_txt_n; j++) { PxRect cov = PxRect{0, 0, 0, 0}; px_text_draw(px_txt_cur[j], &cov); }
  for (int j = 0; j < px_par_n; j++) px_par_old[j] = px_par_cur[j];
  px_par_old_n = px_par_n;
}

// ------------------------------------------------------------------ primitives
static void px_rect(int x, int y, int w, int h, uint8_t c) {
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) px_set(x + i, y + j, c);
}
static void px_disc(int cx, int cy, int r, uint8_t c) {
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r + r) px_set(cx + dx, cy + dy, c);
}
static void px_ring(int cx, int cy, int r, uint8_t c) {
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++) {
      int d = dx * dx + dy * dy;
      if (d <= r * r + r && d > (r - 1) * (r - 1) + (r - 1)) px_set(cx + dx, cy + dy, c);
    }
}
static void px_halfdisc(int cx, int cy, int r, uint8_t c) {
  for (int dy = 0; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r + r) px_set(cx + dx, cy + dy, c);
}
static void px_bmp(int x, int y, const char *const *rows, int h, uint8_t c) {
  for (int j = 0; j < h; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#') px_set(x + i, y + j, c);
}
static void px_bmp_rows(int x, int y, const char *const *rows, int r0, int r1, uint8_t c) {
  for (int j = r0; j < r1; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#') px_set(x + i, y + j, c);
}
static void px_bmp_outline(int x, int y, const char *const *rows, int h, uint8_t c, uint8_t o) {
  px_bmp(x - 1, y, rows, h, o); px_bmp(x + 1, y, rows, h, o);
  px_bmp(x, y - 1, rows, h, o); px_bmp(x, y + 1, rows, h, o);
  px_bmp(x, y, rows, h, c);
}

static void px_dots(int n, int cur, int y) {
  int total = n * 2 + (n - 1) * 2, x = (PX_N - total) / 2;
  for (int i = 0; i < n; i++) px_rect(x + i * 4, y, 2, 2, i == cur ? C_ORANGE : C_DIM);
}

// ------------------------------------------------------------------ faces
static void px_eyes(int cx, int cy, bool blink, uint8_t c) {
  if (blink) {
    px_rect(cx - 8, cy - 5, 3, 1, c);
    px_rect(cx + 5, cy - 5, 3, 1, c);
  } else {
    px_rect(cx - 8, cy - 7, 3, 5, c);
    px_rect(cx + 5, cy - 7, 3, 5, c);
  }
}

// pictures used by the first run screens, indexes into the Zapicons
#define PXC_JOIN 2
#define PXC_JOIN_B 25
#define PXC_ONLINE 10
#define PXC_FAILED 27
#define PXC_TRYZAP 23
#define PXC_TRYZAP_B 15
#define PXC_SLEEP 11

// ------------------------------------------------------------------ status strip
static void px_status(int wifiBars, int relaysUp, int relaysTotal, int batPct, bool charging) {
  px_ico(IC_BARS, 40, 32, 44, C_LED, wifiBars, 0);
  char b[24];
  snprintf(b, sizeof b, "Relays %d/%d", relaysUp, relaysTotal);
  px_txt(84, 3, b, TS_SMALL, relaysUp > 0 ? C_LED : C_RED, TA_LEFT);
  uint8_t bc = batPct > 30 ? C_GREEN : (batPct > 15 ? C_ORANGE : C_RED);
  px_ico(IC_BATTERY, 432, 32, 50, bc, batPct, 0);
  snprintf(b, sizeof b, "%s%d%%", charging ? "+" : "", batPct);
  px_txt(398, 3, b, TS_SMALL, C_MUTED, TA_RIGHT);
  px_rect(28, 2, 5, 1, C_LED);  // menu sign (hamburger), opens Settings
  px_rect(28, 4, 5, 1, C_LED);
  px_rect(28, 6, 5, 1, C_LED);
  px_rect(0, 8, PX_N, 1, C_DIM);
}

// ------------------------------------------------------------------ screens
static void ui_boot(int f) {
  px_clear();
  px_face(240, 172 + (((f / 6) & 1) ? 6 : 0), 172, PX_LOGO_ID);  // the ZapBox logo
  px_text_c(35, "ZapBox", TS_BIG, C_LED);
  for (int i = 0; i < 5; i++) px_rect(20 + i * 4, 54, 2, 2, (i == f % 5) ? C_ORANGE : C_DIM);
}

static void px_qr(int x0, int y0, int n, PxQrFn fn, void *ctx) {
  px_rect(x0, y0, n + 4, n + 4, C_QRW);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) px_set(x0 + 2 + x, y0 + 2 + y, fn(ctx, x, y) ? C_QRK : C_QRW);
}

static void ui_wifi_setup(const char *apName, PxQrFn qr, void *ctx, int qrN, int f, int step, int steps) {
  (void)f;
  px_clear();
  px_text_c(1, "Wi-Fi by phone", TS_SMALL, C_ORANGE);
  px_qr((PX_N - (qrN + 4)) / 2, 6, qrN, qr, ctx);
  px_text_c(43, "Scan, or join this network", TS_SMALL, C_MUTED);
  px_text_c(47, apName, TS_MID, C_LED);
  px_dots(steps, step, 58);
}

// state 0 joining, 1 online, 2 failed
static void ui_connecting(const char *ssid, int state, int relaysUp, int relaysTotal, int f, int step, int steps) {
  px_clear();
  px_text_c(1, state == 1 ? "Online" : (state == 2 ? "No Wi-Fi" : "Connecting"), TS_SMALL, state == 1 ? C_GREEN : (state == 2 ? C_RED : C_ORANGE));
  px_face(240, 100, 120, state == 1 ? PXC_ONLINE : (state == 2 ? PXC_FAILED : ((f / 6) & 1 ? PXC_JOIN : PXC_JOIN_B)));
  char t[56];
  px_trunc(ssid, 18, t);
  px_text_c(22, t, TS_MID, C_LED);
  if (state == 1) {
    snprintf(t, sizeof t, "Relays %d/%d", relaysUp, relaysTotal);
    px_text_c(31, t, TS_SMALL, relaysUp > 0 ? C_CYAN : C_MUTED);
  } else if (state == 0) {
    strcpy(t, "Joining");
    for (int i = 0; i < 1 + (f / 2) % 3; i++) strcat(t, ".");
    px_text_c(31, t, TS_SMALL, C_MUTED);
  } else {
    px_text_c(31, "Check the password", TS_SMALL, C_MUTED);
    px_text_c(36, "Tap or KEY: set up again", TS_SMALL, C_ORANGE);
  }
  px_dots(steps, step, 58);
}

static int px_hexval(char c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0)); }

static void ui_account(const char *hex64, const char *npub, const char *addr, int f, int step, int steps) {
  (void)f;
  px_clear();
  uint8_t b[4];
  for (int i = 0; i < 4; i++) b[i] = (uint8_t)(px_hexval(hex64[i * 2]) * 16 + px_hexval(hex64[i * 2 + 1]));
  static const uint8_t cols[4] = {C_LED, C_YELLOW, C_CYAN, C_PINK};
  uint8_t col = cols[b[3] & 3];
  for (int r = 0; r < 5; r++)
    for (int c = 0; c < 5; c++) {
      int cc = c > 2 ? 4 - c : c;
      int bit = r * 3 + cc;
      if ((b[bit / 8] >> (bit % 8)) & 1) px_rect(22 + c * 3, 4 + r * 3, 3, 3, col);
    }
  char t[56];
  px_text_c(21, "Zaps go to", TS_SMALL, C_MUTED);
  px_mid(npub, 12, 10, t);
  px_text_c(25, t, TS_SMALL, C_LED);
  px_text_c(32, "Pay me at", TS_SMALL, C_MUTED);
  px_trunc(addr, 30, t);
  px_text_c(36, t, TS_SMALL, C_LED);
  px_text_c(46, "Tap or KEY: next", TS_SMALL, C_ORANGE);
  px_dots(steps, step, 58);
}

static void ui_character(int icon, int f, int step, int steps) {
  px_clear();
  int cy = (22 + ((f / 6) & 1)) * PX_CELL;
  px_face(240, cy, 192, icon);
  px_text_c(37, PX_CHAR_NAMES[icon], TS_BIG, C_LED);
  char t[24];
  snprintf(t, sizeof t, "%d / %d", icon + 1, PX_CHAR_N);
  px_text_c(43, t, TS_SMALL, C_ORANGE);
  px_text_c(48, "Tap the sides to browse", TS_SMALL, C_MUTED);
  px_text_c(52, "Tap the middle to choose", TS_SMALL, C_ORANGE);
  px_dots(steps, step, 58);
}

static void ui_tryzap(int f, int step, int steps) {
  px_clear();
  px_face(240, 108, 120, (f / 6) & 1 ? PXC_TRYZAP : PXC_TRYZAP_B);
  px_text_c(26, "Try a zap", TS_BIG, C_LED);
  px_text_c(35, "Tap to send", TS_SMALL, C_MUTED);
  px_text_c(39, "a test zap", TS_SMALL, C_ORANGE);
  px_text_c(47, "Tap here to skip", TS_SMALL, C_MUTED);
  px_dots(steps, step, 58);
}

struct PxStatus { int wifiBars, relaysUp, relaysTotal, batPct; bool charging; };

static void ui_home_face(int icon, int mood, int f, const PxStatus &s, int page, int pages) {
  (void)f;
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  px_face(240, 33 * PX_CELL, 192, mood == 2 ? PXC_SLEEP : icon);
  px_text_c(49, mood == 2 ? "Zzz" : "Listening for zaps", TS_SMALL, C_MUTED);
  px_dots(pages, page, 55);
}

static void ui_home_qr(const char *l1, const char *l2, PxQrFn qr, void *ctx, int qrN, int f, const PxStatus &s, int page, int pages) {
  (void)f;
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  int qy = qrN + 4 <= 41 ? 10 : 9;
  px_qr((PX_N - (qrN + 4)) / 2, qy, qrN, qr, ctx);
  if (qy + qrN + 4 <= 51) {  // the bigger codes leave no room for text
    px_text_c(52, l1, TS_SMALL, C_ORANGE);
    px_text_c(55, l2, TS_SMALL, C_MUTED);
  }
  px_dots(pages, page, 58);
}

// home page 4: the last zaps with who sent them. names, amts and notes are n rows of text, newest first.
static void ui_recent(const char *const *names, const char *const *amts, const char *const *notes, int n, const PxStatus &s, int page, int pages) {
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  if (n <= 0) {
    px_text_c(24, "No zaps yet", TS_MID, C_LED);
    px_text_c(29, "Zaps and their senders show up here", TS_SMALL, C_MUTED);
  }
  for (int i = 0; i < n && i < 6; i++) {
    int y = 11 + i * 7;
    px_txt(40, y, names[i], TS_SMALL, C_LED, TA_LEFT);
    px_txt(440, y, amts[i], TS_SMALL, C_ORANGE, TA_RIGHT);
    if (notes[i][0]) px_txt(40, y + 3, notes[i], TS_SMALL, C_MUTED, TA_LEFT);
  }
  px_dots(pages, page, 58);
}

// home page 4: a QR code that opens the ZapBox settings page on a phone on the same Wi-Fi
static void ui_home_phone(PxQrFn qr, void *ctx, int qrN, const char *ip, const PxStatus &s, int page, int pages) {
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  if (qrN > 0) {
    px_qr((PX_N - (qrN + 4)) / 2, 7, qrN, qr, ctx);
    px_text_c(43, "Scan to open settings", TS_SMALL, C_ORANGE);
    px_text_c(47, ip, TS_MID, C_LED);
    px_text_c(51, "or zapbox.local", TS_SMALL, C_MUTED);
  } else {
    px_text_c(22, "Join Wi-Fi first", TS_MID, C_LED);
  }
  px_text_c(55, "BOOT: settings on the box", TS_SMALL, C_MUTED);
  px_dots(pages, page, 58);
}

// settings list on the box: labels left, values right, the selected row on a dark bar
// a list of rows that can be tapped, rows are 40 pixels high
static void ui_list(const char *title, const char *const *labels, const char *const *values, int n, int sel, const char *foot) {
  px_clear();
  px_text_c(1, title, TS_MID, C_ORANGE);
  for (int i = 0; i < n; i++) {
    int y = 7 + i * 5;
    if (i == sel) px_rect(3, y, 54, 4, C_DIM);
    px_txt(40, y + 1, labels[i], TS_SMALL, i == sel ? C_LED : C_MUTED, TA_LEFT);
    if (values && values[i][0]) px_txt(440, y + 1, values[i], TS_SMALL, i == sel ? C_ORANGE : C_MUTED, TA_RIGHT);
  }
  px_text_c(57, foot, TS_SMALL, C_MUTED);
}
static void ui_menu(const char *const *labels, const char *const *values, int n, int sel) {
  ui_list("Settings", labels, values, n, sel, "Tap a row, swipe to close");
}

// Touch setup: one orange target at a time (top left, top right, bottom left)
static void ui_touchcal(int step, const char *msg) {
  px_clear();
  static const int TX[3] = {5, 51, 5}, TY[3] = {5, 5, 51};
  for (int i = 0; i < 3; i++) if (i < step) px_rect(TX[i], TY[i], 4, 4, C_DIM);
  if (step < 3) px_rect(TX[step], TY[step], 4, 4, C_ORANGE);
  px_text_c(22, "Touch setup", TS_MID, C_ORANGE);
  px_text_c(28, "Tap the orange square", TS_SMALL, C_LED);
  char b[16];
  snprintf(b, sizeof b, "%d of 3", step + 1);
  px_text_c(32, b, TS_SMALL, C_MUTED);
  if (msg && msg[0]) px_text_c(38, msg, TS_SMALL, C_RED);
  px_text_c(57, "Button: cancel", TS_SMALL, C_MUTED);
}

// Pay me: a message screen, and the text around the invoice QR code (the code itself is drawn by payqr.h)
static void ui_pay_msg(const char *l1, const char *l2, uint8_t col, const char *foot) {
  px_clear();
  px_text_c(1, "Pay me", TS_MID, C_ORANGE);
  px_text_c(24, l1, TS_MID, col);
  if (l2[0]) px_text_c(31, l2, TS_SMALL, C_MUTED);
  px_text_c(57, foot, TS_SMALL, C_MUTED);
}
static void ui_pay_qr(uint32_t sats, const char *status, uint8_t col) {
  px_clear();
  char t[40];
  snprintf(t, sizeof t, "Pay %lu sats with any wallet", (unsigned long)sats);
  px_text_c(1, t, TS_SMALL, C_ORANGE);
  px_text_c(57, status, TS_SMALL, col);
}

// a home page with the amounts for "Pay me", every row can be tapped
static void ui_home_pay(const PxStatus &s, int page, int pages, int sel) {
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  px_text_c(10, "Pay me", TS_MID, C_ORANGE);
  static const char *const L[4] = {"21 sats", "100 sats", "1,000 sats", "5,000 sats"};
  for (int i = 0; i < 4; i++) {
    int y = 15 + i * 6;
    px_rect(6, y, 48, 5, i == sel ? C_ORANGE : C_DIM);  // the row under the finger lights up
    px_text_c(y + 1, L[i], TS_SMALL, i == sel ? C_QRK : C_LED);
  }
  px_text_c(46, "Tap an amount", TS_SMALL, C_MUTED);
  px_text_c(49, "for an invoice QR code", TS_SMALL, C_MUTED);
  px_dots(pages, page, 55);
}

static void ui_home_stats(uint64_t total, uint32_t zaps, uint64_t last, const PxStatus &s, int page, int pages) {
  px_clear();
  px_status(s.wifiBars, s.relaysUp, s.relaysTotal, s.batPct, s.charging);
  char b[32];
  px_text_c(10, "Total sats", TS_SMALL, C_ORANGE);
  px_fmt(total, b);
  px_text_c(14, b, strlen(b) > 12 ? TS_MID : TS_BIG, C_LED);
  px_rect(4, 22, 52, 1, C_DIM);
  px_text_c(25, "Zaps", TS_SMALL, C_ORANGE);
  snprintf(b, sizeof b, "%lu", (unsigned long)zaps);
  px_text_c(29, b, TS_BIG, C_LED);
  px_text_c(37, "Last zap", TS_SMALL, C_ORANGE);
  px_fmt(last, b);
  px_text_c(41, b, strlen(b) > 12 ? TS_MID : TS_BIG, C_LED);
  px_dots(pages, page, 58);
}

// the animation that goes with a Zapicon, or -1
static int px_anim_of(int icon) { for (int i = 0; i < PX_AN_N; i++) if (PX_AN_ICON[i] == icon) return i; return -1; }

// the celebration. f counts frames (about 70 ms each)
static void ui_zap(int icon, uint64_t sats, const char *note, int f, int tick) {
  (void)tick;
  static const int rseq[6] = {4, 8, 12, 17, 16, 15};
  px_clear();
  px_bg(f < 4 ? 3 - f : (((f % 8) < 2) ? 1 : 0));  // the background flashes, then pulses
  int an = px_anim_of(icon);
  int ri = f < 5 ? f : 5;
  int r = rseq[ri];
  if (ri == 5) r = 15 + ((f / 4) & 1);
  int cy = 27 + ((f >= 6 && ((f / 3) & 1)) ? -1 : 0);
  if (an >= 0) px_face(240, 240, 480, PX_ANIM_BASE + an * PX_AN_FRAMES + (f * 6 / 7) % PX_AN_FRAMES);  // full-screen animation, about 12 frames a second
  else px_face(240, cy * PX_CELL, r * 12, icon);
  px_confetti(f, 240, an >= 0 ? 200 : cy * PX_CELL);
  if (f >= 3) {
    char amt[48], num[32], t[56];
    px_fmt(sats, num);
    snprintf(amt, sizeof amt, "+%s sats", num);
    px_text_c(an >= 0 ? 50 : 46, amt, strlen(amt) > 12 ? TS_MID : TS_BIG, C_LED);
    if (note && note[0]) { px_trunc(note, 30, t); px_text_c(an >= 0 ? 56 : 53, t, TS_SMALL, C_YELLOW); }
  }
}
