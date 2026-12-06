// uiFramework32: the screen settings every board with a screen has, so they behave the same: dimmer at night between
// two hours, and going dark when it's left alone (dimming halfway there first). The settings page shows them the same
// way on each board: Brightness, At night (From / Until), Goes dark after (1, 2, 5, 10, 30 min or Never).
//
//   ui32::validSleep(m)                       // one of SLEEP_CHOICES (minutes; 0: never)
//   ui32::nightNow(dimStart, dimEnd)          // the clock is between them (the same hour: never; no clock yet: no)
//   ui32::sleepLevel(full, idleMs, sleepMin)  // full, a fifth of it past half the time, then 0 (dark)
//
// With the settings page open, the screen shows the brightness being set, so a change shows straight away (day or
// night): the day's, or the night's for a few seconds after that's changed.
//   ui32::BrightPreview preview;
//   preview.changed(oldDay, newDay, oldNight, newNight);   // when the page saves them
//   if (pageOpen) return preview.level(day, night);         // the brightness, in the board's own units
#pragma once
#include <Arduino.h>
#include <time.h>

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

struct BrightPreview {
  uint32_t nightAt = 0;  // when the night's brightness was changed (0: the day's is shown)
  void changed(int oldDay, int newDay, int oldNight, int newNight) {
    if (newNight != oldNight) nightAt = millis() | 1;
    else if (newDay != oldDay) nightAt = 0;
  }
  int level(int day, int night) const { return nightAt && millis() - nightAt < 5000 ? night : day; }
};

}  // namespace ui32
