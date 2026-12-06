// The touch screen (uiFramework32): the FT3168 (original board) or CST820 (V2), read over I2C (Wire, already
// started), in landscape pixels the way the picture is drawn. A board that stops answering for a moment keeps its
// last touch for 0.3 s, so a press isn't cut short.
//
//   ui32::touchAddr = v2 ? TOUCH_CST820 : TOUCH_FT3168;    // at start-up (ui32_pins.h)
//   int x, y; bool down = ui32::touchRead(x, y);
//   ui32::simX = 100, ui32::simY = 50, ui32::simUntil = millis() + 150;   // a finger there (for testing over serial)
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "ui32_panel.h"

namespace ui32 {

uint8_t touchAddr = 0;
int simX = -1, simY = -1;
uint32_t simUntil = 0;  // serial T: a finger there until then
bool touchRead(int &x, int &y) {
  static bool last = false;
  static int lx = 0, ly = 0;
  static uint32_t answeredAt = 0;
  if (simUntil && (long)(millis() - simUntil) < 0) {
    x = simX, y = simY;
    return true;
  }
  simUntil = 0;
  if (!touchAddr) return false;
  uint8_t b[5];
  Wire.beginTransmission(touchAddr);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(touchAddr, (uint8_t)5) != 5) {
    x = lx, y = ly;
    return last && millis() - answeredAt < 300;
  }
  for (auto &v : b) v = Wire.read();
  answeredAt = millis();
  uint8_t n = b[0] & 0x0F;
  last = n > 0 && n <= 2;
  if (last) {
    int tx = (b[1] & 0x0F) << 8 | b[2], ty = (b[3] & 0x0F) << 8 | b[4];  // portrait
    lx = constrain(W - 1 - ty, 0, W - 1);  // landscape, the way the picture is drawn
    ly = constrain(tx, 0, H - 1);
  }
  x = lx, y = ly;
  return last;
}

}  // namespace ui32
