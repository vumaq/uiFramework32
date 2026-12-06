// The top line every board with a screen shares (uiFramework32): the day and time on the left, the Wi-Fi bars on the
// right, in the same places and the same look (weather32's). Include it after ui32_text.h.
//
//   ui32::drawTopBar(lit, colour);          // lit: 0-4 bars, or ui32::NO_WIFI for a small red cross
//   ui32::drawTopBar(lit, colour, hour24, true)  // shadowed, for a bright background (weather32's sky)
//   ui32::clockText(buf, sizeof buf, tm)    // "Sat 6  2:46pm" (hour24: "Sat 6  14:46")
//   ui32::wifiBars(TOP_RIGHT, TOP_BASE - 1, lit, colour, shadow)  // just the bars (another line on the left)
//   ui32::topRight(lit, colour, shadow)     // the bars, and the battery left of them when running off it
//   ui32::topRightLeft()                    // where those start: a board's own things go left of here
//
// The battery (ui32_power.h; the board calls ui32::power::poll()) shows only off USB power: how full, in the colour
// of the line, red when nearly empty.
#pragma once
#include <Arduino.h>
#include <time.h>
#include "ui32_text.h"
#include "ui32_draw.h"
#include "ui32_power.h"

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

// a battery, its right end at `right`: outlined, filled as full as it is (red at 15% or less)
static const int BATTERY_W = 26;  // with its nub
void batteryIcon(int right, int baseline, int pct, uint16_t c = 0xFFFF, bool shadow = false) {
  int x = right - BATTERY_W, y = baseline - 13, w = 23, h = 13;
  uint16_t fill = pct >= 0 && pct <= 15 ? rgb(255, 110, 100) : c;
  auto box = [&](int dx, int dy, uint16_t col, uint8_t a) {
    for (int xx = x; xx < x + w; xx++) blend(xx + dx, y + dy, col, a), blend(xx + dx, y + h - 1 + dy, col, a);
    for (int yy = y; yy < y + h; yy++) blend(x + dx, yy + dy, col, a), blend(x + w - 1 + dx, yy + dy, col, a);
    for (int yy = y + 4; yy < y + h - 4; yy++)
      for (int xx = x + w; xx < x + w + 3; xx++) blend(xx + dx, yy + dy, col, a);
  };
  if (shadow) box(1, 2, 0, 110);
  box(0, 0, c, 255);
  int inner = w - 6, n = pct < 0 ? 0 : max(1, inner * min(pct, 100) / 100);
  for (int yy = y + 3; yy < y + h - 3; yy++)
    for (int xx = x + 3; xx < x + 3 + n; xx++) blend(xx, yy, fill, 255);
}

// where the right-hand group (the bars, and the battery when it shows) starts
static const int BARS_W = 28, BATTERY_GAP = 10;
int topRightLeft() { return TOP_RIGHT - BARS_W - (power::onBattery() ? BATTERY_GAP + BATTERY_W : 0); }

// the bars, and the battery left of them when running off it; returns where they start
int topRight(int lit, uint16_t c = 0xFFFF, bool shadow = false) {
  wifiBars(TOP_RIGHT, TOP_BASE - 1, lit, c, shadow);
  if (power::onBattery()) batteryIcon(TOP_RIGHT - BARS_W - BATTERY_GAP, TOP_BASE - 1, power::percent, c, shadow);
  return topRightLeft();
}

// the weekday, the day of the month and the time (once it's known) on the left, the Wi-Fi bars (and the battery) on
// the right; the time's right edge returned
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
  topRight(lit, c, shadow);
  return x;
}

// bars for a signal strength (dBm)
// (0 or above: no reading yet, as just after joining. Not full bars: none lit)
int barsFor(int rssi) { return rssi >= 0 ? 0 : rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1; }

}  // namespace ui32
