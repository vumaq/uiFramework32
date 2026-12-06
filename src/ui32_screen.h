// uiFramework32: the screen settings every board with a screen has, so they behave the same: dimmer at night between
// two hours, and going dark when it's left alone (dimming halfway there first). The settings page shows them the same
// way on each board: Brightness, At night (From / Until), Goes dark after (1, 2, 5, 10, 30 min or Never).
//
//   ui32::validSleep(m)                       // one of SLEEP_CHOICES (minutes; 0: never)
//   ui32::nightNow(dimStart, dimEnd)          // the clock is between them (the same hour: never; no clock yet: no)
//   ui32::sleepLevel(full, idleMs, sleepMin)  // full, a fifth of it past half the time, then 0 (dark)
//
// Plugged in or on battery (as Windows has): each has its own "goes dark after". The board's own setting is the one
// on battery; the plugged-in one is kept here (in its own Preferences, "ui32"), and until it's set it's the same.
// A board without a battery (or the power chip) is always plugged in.
//   ui32::sleepNow(batteryMin)                // the minutes that count now (use it in place of the board's own)
//   ui32::pluggedSleep(batteryMin)            // the plugged-in minutes, for the settings page
//   ui32::savePluggedSleep(m)                 // from the settings page (one of SLEEP_CHOICES)
//
// With the settings page open, the screen shows the brightness being set, so a change shows straight away (day or
// night): the day's, or the night's for a few seconds after that's changed.
//   ui32::BrightPreview preview;
//   preview.changed(oldDay, newDay, oldNight, newNight);   // when the page saves them
//   if (pageOpen) return preview.level(day, night);         // the brightness, in the board's own units
#pragma once
#include <Arduino.h>
#include <time.h>
#include <Preferences.h>
#include "ui32_power.h"

namespace ui32 {

static const uint8_t SLEEP_CHOICES[] = {1, 2, 5, 10, 30, 0};  // minutes untouched before it goes dark; 0: never

inline bool validSleep(int m) {
  for (uint8_t c : SLEEP_CHOICES)
    if (m == c) return true;
  return false;
}

inline bool nightNow(uint8_t dimStart, uint8_t dimEnd) {
  if (dimStart == dimEnd) return false;
  time_t t = time(nullptr);
  if (t < 1700000000) return false;  // (no clock yet)
  struct tm tm;
  localtime_r(&t, &tm);
  int h = tm.tm_hour;
  return dimStart < dimEnd ? h >= dimStart && h < dimEnd : h >= dimStart || h < dimEnd;
}

// how bright, left alone for idleMs: full until half the time's gone, then dimmed, then dark (sleepMin 0: never)
inline int sleepLevel(int full, uint32_t idleMs, uint8_t sleepMin) {
  uint32_t sleepMs = sleepMin * 60000UL;
  if (!sleepMs || idleMs < sleepMs / 2) return full;
  if (idleMs < sleepMs) return max(1, full / 5);
  return 0;
}

inline uint8_t plugSleep = 254;  // the plugged-in minutes (254: not read yet; 255: not set, the battery's)

inline uint8_t pluggedSleep(uint8_t batteryMin) {
  if (plugSleep == 254) {
    Preferences p;
    plugSleep = p.begin("ui32", true) ? p.getUChar("plugSleep", 255) : 255;
    p.end();
    if (!validSleep(plugSleep)) plugSleep = 255;
  }
  return plugSleep == 255 ? batteryMin : plugSleep;
}

inline void savePluggedSleep(uint8_t m) {
  if (!validSleep(m) || m == plugSleep) return;
  Preferences p;
  if (p.begin("ui32", false)) {
    p.putUChar("plugSleep", m);
    p.end();
  }
  plugSleep = m;
}

inline uint8_t sleepNow(uint8_t batteryMin) { return power::onBattery() ? batteryMin : pluggedSleep(batteryMin); }

struct BrightPreview {
  uint32_t nightAt = 0;  // when the night's brightness was changed (0: the day's is shown)
  void changed(int oldDay, int newDay, int oldNight, int newNight) {
    if (newNight != oldNight) nightAt = millis() | 1;
    else if (newDay != oldDay) nightAt = 0;
  }
  int level(int day, int night) const { return nightAt && millis() - nightAt < 5000 ? night : day; }
};

}  // namespace ui32
