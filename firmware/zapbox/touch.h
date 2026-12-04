// CST9220 touch reader and swipe detector for the Waveshare ESP32-C6-Touch-AMOLED-2.16.
// The touch chip shares the I2C bus with the PMIC and the codec (SDA 8, SCL 7), address 0x5A.
// Reset is GPIO11 and the interrupt line is GPIO5. The read protocol follows the SensorLib driver.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#define TP_RST_PIN 11
#define TP_INT_PIN 5
#define TP_ADDR 0x5A
#define TP_ACK 0xAB

#define TP_POLL_MS 12        // how often the chip is read
#define TP_SWIPE_MIN 70      // pixels of horizontal travel for a swipe
#define TP_SWIPE_RATIO 2     // horizontal travel must be this many times the vertical travel
#define TP_SWIPE_MAX_MS 1200 // slower movements are not swipes
#define TP_TAP_MAX 44        // pixels, below this a touch counts as a tap

enum TouchGesture { TG_NONE = 0, TG_SWIPE_LEFT, TG_SWIPE_RIGHT, TG_SWIPE_DOWN, TG_SWIPE_UP, TG_TAP };

static int touchTapX = 0, touchTapY = 0;  // where the last tap happened
static int touchTapRawX = 0, touchTapRawY = 0;  // the raw chip values of that tap (used by the touch setup)

// Maps raw chip values to screen pixels: screen x comes from raw axis ax, screen y from the other axis ay,
// each as scale * raw + offset. The defaults are the Waveshare mapping; "Touch setup" in Settings measures it.
struct TouchCal {
  uint8_t valid;  // 1 once measured
  uint8_t ax, ay; // 0 = rawX, 1 = rawY
  float xa, xb, ya, yb;
};
static TouchCal tcal = {0, 1, 0, 1.0f, 0.0f, -1.0f, 479.0f};

static int touchClamp(float v) { return v < 0 ? 0 : (v > 479 ? 479 : (int)(v + 0.5f)); }
static void touchMap(int rx, int ry, int &sx, int &sy) {
  float r[2] = {(float)rx, (float)ry};
  sx = touchClamp(tcal.xa * r[tcal.ax] + tcal.xb);
  sy = touchClamp(tcal.ya * r[tcal.ay] + tcal.yb);
}

// Three taps on targets at A (56,56), B (424,56) and C (56,424) give the mapping. Returns false when the taps
// do not make sense (for example the same spot three times).
static bool touchCalibrate(const int raw[3][2]) {
  int dBx = raw[1][0] - raw[0][0], dBy = raw[1][1] - raw[0][1];  // A to B: screen x grows
  int dCx = raw[2][0] - raw[0][0], dCy = raw[2][1] - raw[0][1];  // A to C: screen y grows
  uint8_t ax = abs(dBy) > abs(dBx) ? 1 : 0;
  uint8_t ay = abs(dCy) > abs(dCx) ? 1 : 0;
  int dx = ax ? dBy : dBx, dy = ay ? dCy : dCx;
  if (ax == ay || abs(dx) < 120 || abs(dy) < 120) return false;
  TouchCal c;
  c.valid = 1; c.ax = ax; c.ay = ay;
  c.xa = 368.0f / dx; c.xb = 56.0f - c.xa * raw[0][ax];
  c.ya = 368.0f / dy; c.yb = 56.0f - c.ya * raw[0][ay];
  tcal = c;
  return true;
}

static bool tpOk = false;

static void touchBegin() {
  pinMode(TP_INT_PIN, INPUT_PULLUP);
  pinMode(TP_RST_PIN, OUTPUT);
  digitalWrite(TP_RST_PIN, LOW);
  delay(10);
  digitalWrite(TP_RST_PIN, HIGH);
  delay(60);
  Wire.beginTransmission(TP_ADDR);
  tpOk = (Wire.endTransmission() == 0);
  Serial.printf("touch CST9220 %s\n", tpOk ? "found" : "NOT found");
}

// Reads the first finger. Returns 1 while a finger is down (x and y are set), 0 when the chip reports that the
// finger lifted, and -1 when there is no new frame yet. The chip only has a new frame every few milliseconds, and
// "nothing new" must not be mistaken for "finger lifted". Coordinates are mapped to the 480x480 screen: the panel
// reports them swapped, with the second axis mirrored (same as the Waveshare examples).
static int touchRead(int &sx, int &sy, int &rawX, int &rawY) {
  if (!tpOk) return -1;
  uint8_t b[15] = {0};
  Wire.beginTransmission(TP_ADDR);
  Wire.write((uint8_t)0xD0);
  Wire.write((uint8_t)0x00);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((uint8_t)TP_ADDR, (uint8_t)sizeof b) != sizeof b) return -1;
  for (size_t i = 0; i < sizeof b; i++) b[i] = Wire.read();
  Wire.beginTransmission(TP_ADDR);  // acknowledge the frame
  Wire.write((uint8_t)0xD0);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)TP_ACK);
  Wire.endTransmission();
  if (b[0] == TP_ACK || b[6] != TP_ACK) return -1;  // no new frame
  uint8_t n = b[5] & 0x7F;
  if (b[0] == 0x00 || n == 0 || n > 2) return 0;
  if ((b[0] & 0x0F) != 0x06) return 0;  // anything but 6 (finger down) means the finger is up
  rawX = (b[1] << 4) | (b[3] >> 4);
  rawY = (b[2] << 4) | (b[3] & 0x0F);
  touchMap(rawX, rawY, sx, sy);
  return 1;
}

static bool touchHeld = false;  // a finger is on the screen right now
static int touchX = 0, touchY = 0;  // where it is

// Call from loop(). Returns a gesture once, when the finger is lifted.
static TouchGesture touchPoll() {
  static uint32_t lastPoll = 0, t0 = 0, lastSeen = 0, quietUntil = 0;
  static bool down = false;
  static int x0 = 0, y0 = 0, lx = 0, ly = 0, rx0 = 0, ry0 = 0;
  uint32_t now = millis();
  if (now - lastPoll < TP_POLL_MS) return TG_NONE;
  lastPoll = now;
  int x = 0, y = 0, rx = 0, ry = 0;
  int r = touchRead(x, y, rx, ry);
  if (r == 1) {
    if (!down) {
      if (now < quietUntil) return TG_NONE;  // right after a touch, ignore echoes of the same finger
      down = true; t0 = now; x0 = x; y0 = y; rx0 = rx; ry0 = ry;
      Serial.printf("touch down: raw %d,%d -> screen %d,%d\n", rx, ry, x, y);
    }
    lx = x; ly = y;
    lastSeen = now;
    touchX = x; touchY = y;
    touchHeld = true;
    return TG_NONE;
  }
  if (!down) { touchHeld = false; return TG_NONE; }
  // lifted: the chip says so, or no finger frame has come for a while
  if (!(r == 0 || now - lastSeen > 120)) return TG_NONE;
  down = false;
  touchHeld = false;
  quietUntil = now + 150;
  int dx = lx - x0, dy = ly - y0;
  int adx = abs(dx), ady = abs(dy);
  uint32_t dur = lastSeen - t0;
  Serial.printf("touch gesture: from %d,%d to %d,%d in %u ms\n", x0, y0, lx, ly, (unsigned)dur);
  if (adx >= TP_SWIPE_MIN && adx >= TP_SWIPE_RATIO * ady && dur <= TP_SWIPE_MAX_MS) return dx < 0 ? TG_SWIPE_LEFT : TG_SWIPE_RIGHT;
  if (ady >= TP_SWIPE_MIN && ady >= TP_SWIPE_RATIO * adx && dur <= TP_SWIPE_MAX_MS) return dy > 0 ? TG_SWIPE_DOWN : TG_SWIPE_UP;
  if (adx < TP_TAP_MAX && ady < TP_TAP_MAX) { touchTapX = x0; touchTapY = y0; touchTapRawX = rx0; touchTapRawY = ry0; return TG_TAP; }
  return TG_NONE;
}
