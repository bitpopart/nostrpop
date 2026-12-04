// Big QR code for a Lightning invoice, drawn straight to the panel in rows of even sized squares.
// An invoice needs a bigger code than the 8 pixel dot grid of the pixel UI can show. The screen text above and
// below the code still comes from the pixel UI. Needs hwdraw.h and rm_qrcode.h.
#pragma once
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define PAYQR_MAXV 16
static uint8_t payQrBuf[(81 * 81 + 7) / 8 + 4];
static QRCode payQr;

// builds the code for "LIGHTNING:<invoice>" in capitals (alphanumeric mode, much smaller than lower case)
static bool payqr_build(const char *invoice) {
  static char text[1200];
  size_t n = strlen(invoice);
  if (n + 11 >= sizeof text) return false;
  strcpy(text, "LIGHTNING:");
  for (size_t i = 0; i < n; i++) text[10 + i] = (char)toupper((unsigned char)invoice[i]);
  text[10 + n] = 0;
  // The QR library does not check the length against the version, so the capacity is checked here.
  // Capacity in capital letters and digits at error correction level L, versions 1 to 16.
  static const uint16_t CAP[PAYQR_MAXV] = {25, 47, 77, 114, 154, 195, 224, 279, 335, 395, 468, 535, 619, 667, 758, 854};
  for (uint8_t v = 6; v <= PAYQR_MAXV; v++) {
    if (n + 10 > CAP[v - 1]) continue;
    return qrcode_initText(&payQr, payQrBuf, v, ECC_LOW, text) == 0;
  }
  return false;
}

// White square with a one module margin from y 28. Any module size works: the code is sent in bands of two pixel
// rows, so every window the panel gets is even sized and starts on an even pixel.
static void payqr_draw(QRCode *qr) {
  int n = qr->size;
  int mod = 420 / (n + 2);
  if (mod < 2) mod = 2;
  int side = (n + 2) * mod;
  int winW = (side + 1) & ~1;
  int x0 = ((480 - winW) / 2) & ~1, y0 = 28;
  uint16_t *buf = (uint16_t *)malloc((size_t)winW * 2 * 2);
  if (!buf) return;
  for (int py = 0; py < winW; py += 2) {
    for (int r = 0; r < 2; r++) {
      int y = py + r;
      for (int x = 0; x < winW; x++) {
        uint16_t c = 0xFFFF;
        if (y < side && x < side) {
          int mx = x / mod, my = y / mod;
          if (mx >= 1 && mx <= n && my >= 1 && my <= n && qrcode_getModule(qr, mx - 1, my - 1)) c = 0x0000;
        }
        buf[r * winW + x] = c;
      }
    }
    hw.blit(x0, y0 + py, buf, winW, 2);
  }
  free(buf);
}
