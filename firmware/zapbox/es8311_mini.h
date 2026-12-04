// Minimal ES8311 audio codec setup for playback only (16 kHz, I2S slave, MCLK = 256 x fs).
// The register sequence follows Espressif's reference es8311 driver. If you hear nothing,
// compare with the es8311 files in Waveshare's example for this board.
#pragma once
#include <Arduino.h>
#include <Wire.h>

#define ES8311_ADDR 0x18

static bool es8311_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

// Returns false when the codec does not answer on the I2C bus.
static bool es8311_begin_playback() {
  Wire.beginTransmission(ES8311_ADDR);
  if (Wire.endTransmission() != 0) return false;

  es8311_write(0x00, 0x1F);   // reset
  delay(20);
  es8311_write(0x00, 0x00);
  es8311_write(0x44, 0x08);   // GPIO / misc
  es8311_write(0x44, 0x08);
  es8311_write(0x01, 0x30);   // clocks off while configuring
  es8311_write(0x02, 0x00);
  es8311_write(0x03, 0x10);
  es8311_write(0x16, 0x24);
  es8311_write(0x04, 0x10);
  es8311_write(0x05, 0x00);
  es8311_write(0x0B, 0x00);
  es8311_write(0x0C, 0x00);
  es8311_write(0x10, 0x1F);
  es8311_write(0x11, 0x7F);
  es8311_write(0x00, 0x80);   // power on, slave mode
  delay(20);

  es8311_write(0x01, 0x3F);   // all clocks on, MCLK from the MCLK pin
  es8311_write(0x02, 0x00);   // pre_div 1, pre_multi 1
  es8311_write(0x05, 0x00);   // adc_div 1, dac_div 1
  es8311_write(0x03, 0x10);   // adc osr
  es8311_write(0x04, 0x10);   // dac osr
  es8311_write(0x07, 0x00);   // lrck high
  es8311_write(0x08, 0xFF);   // lrck low
  es8311_write(0x06, 0x03);   // bclk divider
  es8311_write(0x09, 0x0C);   // I2S in, 16 bit
  es8311_write(0x0A, 0x0C);   // I2S out, 16 bit

  es8311_write(0x0D, 0x01);   // power up analog
  es8311_write(0x0E, 0x02);
  es8311_write(0x12, 0x00);   // power up DAC
  es8311_write(0x13, 0x10);   // enable output drive
  es8311_write(0x1C, 0x6A);
  es8311_write(0x37, 0x08);   // bypass DAC equalizer
  es8311_write(0x31, 0x00);   // unmute DAC
  es8311_write(0x32, 0xBF);   // DAC volume 0 dB (volume is handled in software)
  return true;
}
