// The top line every board with a screen shares (uiFramework32): the day and time on the left, the Wi-Fi bars on the
// right, in the same places and the same look (weather32's). Include it after ui32_text.h.
//
//   ui32::drawTopBar(lit, colour);          // lit: 0-4 bars, or ui32::NO_WIFI for a small red cross
//   ui32::drawTopBar(lit, colour, hour24, true)  // shadowed, for a bright background (weather32's sky)
//   ui32::clockText(buf, sizeof buf, tm)    // "Sat 6  2:46pm" (hour24: "Sat 6  14:46")
//   ui32::wifiBars(TOP_RIGHT, TOP_BASE - 1, lit, colour, shadow)  // just the bars (another line on the left)
#pragma once
#include <Arduino.h>
#include <time.h>
#include "ui32_text.h"
#include "ui32_draw.h"

namespace ui32 {

static const int TOP_LEFT = 36, TOP_RIGHT = W - 36, TOP_BASE = 50;  // where the top line goes
static const int NO_WIFI = -1;

void clockText(char *b, size_t n, const struct tm &t, bool hour24 = false) {
  char wd[4];
  strftime(wd, sizeof wd, "%a", &t);
  int h12 = t.tm_hour % 12;
  if (hour24) snprintf(b, n, "%s %d  %d:%02d", wd, t.tm_mday, t.tm_hour, t.tm_min);
  else snprintf(b, n, "%s %d  %d:%02d%s", wd, t.tm_mday, h12 ? h12 : 12, t.tm_min, t.tm_hour >= 12 ? "pm" : "am");
}

// text with a soft shadow under it (for a bright background)
int drawTextShadow(const AAFont &f, const char *s, int x, int baseline, uint16_t c, Align a = LEFT) {
  drawText(f, s, x + 1, baseline + 2, 0, a, 110);
  return drawText(f, s, x, baseline, c, a);
}

// 4 bars, `lit` of them bright (NO_WIFI: none, with a small red cross over the short ones; shadow: the cross outlined
// in dark, for a bright background)
void wifiBars(int right, int baseline, int lit, uint16_t c = 0xFFFF, bool shadow = false) {
  for (int i = 0; i < 4; i++) {
    int h = 6 + i * 4, x = right - (4 - i) * 7 + 2;
    for (int y = baseline - h; y < baseline; y++)
      for (int xx = x; xx < x + 4; xx++) blend(xx, y, c, i < lit ? 255 : 70);
  }
  if (lit == NO_WIFI) {
    float cx = right - 20, cy = baseline - 5, r = 4.5f;
    if (shadow) {
      draw::line(cx - r + 1, cy - r + 1, cx + r + 1, cy + r + 1, 2.2f, 0, 150);
      draw::line(cx - r + 1, cy + r + 1, cx + r + 1, cy - r + 1, 2.2f, 0, 150);
    }
    draw::line(cx - r, cy - r, cx + r, cy + r, 2, rgb(255, 120, 110));
    draw::line(cx - r, cy + r, cx + r, cy - r, 2, rgb(255, 120, 110));
  }
}

// the weekday, the day of the month and the time (once it's known) on the left, the Wi-Fi bars on the right; the time's right edge returned
int drawTopBar(int lit, uint16_t c = 0xFFFF, bool hour24 = false, bool shadow = false) {
  int x = TOP_LEFT;
  time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm t;
    localtime_r(&now, &t);
    char b[24];
    clockText(b, sizeof b, t, hour24);
    x += shadow ? drawTextShadow(fTop, b, TOP_LEFT, TOP_BASE, c) : drawText(fTop, b, TOP_LEFT, TOP_BASE, c);
  }
  wifiBars(TOP_RIGHT, TOP_BASE - 1, lit, c, shadow);
  return x;
}

// bars for a signal strength (dBm)
// (0 or above: no reading yet, as just after joining. Not full bars: none lit)
int barsFor(int rssi) { return rssi >= 0 ? 0 : rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1; }

}  // namespace ui32
