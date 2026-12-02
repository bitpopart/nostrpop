// Pay screen: a QR code of the Lightning address, made on the device from the address saved on minibit.local.
#pragma once
#include <qrcode.h>

static void payEnter() {
  String a = lnAddr(); String txt = "lightning:" + a;
  QRCode qr; static uint8_t buf[700]; int v = 3;
  for (; v <= 10; v++) if (qrcode_initText(&qr, buf, v, ECC_LOW, txt.c_str()) == 0) break;
  if (v > 10) return;
  const int X = 38, Y = 56, W = 234, H = 234;
  int n = qr.size, s = 222 / n; if (s < 1) s = 1;
  int side = n * s, off = (W - side) / 2;
  for (int c = 0; c < W; c += CHUNK) {
    int cw = imin(CHUNK, W - c);
    for (int dx = 0; dx < cw; dx++) {
      int x = c + dx - off;
      for (int dy = 0; dy < H; dy++) {
        int y = dy - off;
        bool on = x >= 0 && y >= 0 && x < side && y < side && qrcode_getModule(&qr, x / s, y / s);
        fbuf[dx * H + (H - 1 - dy)] = on ? 0x0000 : 0xFFFF;
      }
    }
    blit(OX + PW - (Y + H), OY + X + c, fbuf, H, cw);
  }
  while (a.length() > 8 && fW(FN_SMALL, a) > 420) a.remove(a.length() - 1);
  Txt t = {FN_SMALL, a.c_str(), COL_WHITE, 1, 224, 354}; drawField(FLD_QR_A, &t, 1);
}
