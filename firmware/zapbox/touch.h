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

// Reads the first finger. Returns true while a finger is down. Coordinates are mapped to the 480x480
// screen: the panel reports them swapped, with the second axis mirrored (same as the Waveshare examples).
static bool touchRead(int &sx, int &sy) {
  if (!tpOk) return false;
  uint8_t b[15] = {0};
  Wire.beginTransmission(TP_ADDR);
  Wire.write((uint8_t)0xD0);
  Wire.write((uint8_t)0x00);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TP_ADDR, (uint8_t)sizeof b) != sizeof b) return false;
  for (size_t i = 0; i < sizeof b; i++) b[i] = Wire.read();
  Wire.beginTransmission(TP_ADDR);  // acknowledge the frame
  Wire.write((uint8_t)0xD0);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)TP_ACK);
  Wire.endTransmission();
  if (b[0] == TP_ACK || b[6] != TP_ACK || b[0] == 0x00) return false;
  uint8_t n = b[5] & 0x7F;
  if (n == 0 || n > 2) return false;
  if ((b[0] & 0x0F) != 0x06) return false;  // 6 = finger down
  int rawX = (b[1] << 4) | (b[3] >> 4);
  int rawY = (b[2] << 4) | (b[3] & 0x0F);
  sx = rawY;
  sy = 479 - rawX;
  if (sx < 0) sx = 0; if (sx > 479) sx = 479;
  if (sy < 0) sy = 0; if (sy > 479) sy = 479;
  return true;
}

static bool touchHeld = false;  // a finger is on the screen right now
static int touchX = 0, touchY = 0;  // where it is

// Call from loop(). Returns a gesture once, when the finger is lifted.
static TouchGesture touchPoll() {
  static uint32_t lastPoll = 0, t0 = 0;
  static bool down = false;
  static int x0 = 0, y0 = 0, lx = 0, ly = 0, miss = 0;
  uint32_t now = millis();
  if (now - lastPoll < TP_POLL_MS) return TG_NONE;
  lastPoll = now;
  int x, y;
  if (touchRead(x, y)) {
    miss = 0;
    if (!down) { down = true; t0 = now; x0 = x; y0 = y; }
    lx = x; ly = y;
    touchX = x; touchY = y;
    touchHeld = true;
    return TG_NONE;
  }
  if (!down) { touchHeld = false; return TG_NONE; }
  if (++miss < 3) return TG_NONE;  // ignore single dropped frames
  down = false;
  touchHeld = false;
  int dx = lx - x0, dy = ly - y0;
  int adx = abs(dx), ady = abs(dy);
  uint32_t dur = now - t0;
  Serial.printf("touch gesture: from %d,%d to %d,%d in %u ms\n", x0, y0, lx, ly, (unsigned)dur);
  if (adx >= TP_SWIPE_MIN && adx >= TP_SWIPE_RATIO * ady && dur <= TP_SWIPE_MAX_MS) return dx < 0 ? TG_SWIPE_LEFT : TG_SWIPE_RIGHT;
  if (ady >= TP_SWIPE_MIN && ady >= TP_SWIPE_RATIO * adx && dur <= TP_SWIPE_MAX_MS) return dy > 0 ? TG_SWIPE_DOWN : TG_SWIPE_UP;
  if (adx < TP_TAP_MAX && ady < TP_TAP_MAX) { touchTapX = x0; touchTapY = y0; return TG_TAP; }
  return TG_NONE;
}
