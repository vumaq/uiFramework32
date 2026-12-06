// Power (uiFramework32): the Waveshare ESP32-S3-Touch-AMOLED-1.8's AXP2101, over I2C (Wire, already started by the
// touch screen or the clock): is USB power in, is a battery connected, is it charging, and how full it is.
//
//   ui32::power::poll();          // in the loop that reads the touch screen (it reads the chip every few seconds)
//   ui32::power::onBattery()      // running off the battery (no USB power): the top line shows the battery
//   ui32::power::percent          // 0-100, or -1 before it's known
//
// A board without the chip (it doesn't answer) reads as on USB power, so nothing changes on its screen.
#pragma once
#include <Arduino.h>
#include <Wire.h>

namespace ui32 {
namespace power {

static const uint8_t AXP2101 = 0x34;
bool ok = false;        // the chip answered
bool usb = true;        // USB power in
bool battery = false;   // a battery connected
bool charging = false;  // it's charging
int percent = -1;       // how full (0-100), -1 not known
uint32_t lastRead = 0;

int readReg(uint8_t reg) {
  Wire.beginTransmission(AXP2101);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(AXP2101, (uint8_t)1) != 1) return -1;
  return Wire.read();
}

// read the chip now (and then every 5 s from poll)
void read() {
  lastRead = millis();
  int id = readReg(0x03), s0 = readReg(0x00), s1 = readReg(0x01), pct = readReg(0xA4);
  ok = id == 0x4A && s0 >= 0 && s1 >= 0;
  if (!ok) {
    usb = true, battery = charging = false, percent = -1;
    return;
  }
  usb = s0 & 0x20;                    // VBUS good
  battery = s0 & 0x08;                // a battery there
  charging = ((s1 >> 5) & 3) == 1;    // charging (2: discharging, 0: standby)
  percent = battery && pct >= 0 && pct <= 100 ? pct : -1;
}

void poll() {
  if (!lastRead || millis() - lastRead >= 5000) read();
}

bool onBattery() { return ok && battery && !usb; }

}  // namespace power
}  // namespace ui32
