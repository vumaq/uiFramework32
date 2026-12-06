// Shapes (uiFramework32): boxes (square or with rounded corners), anti-aliased discs, rings and lines. Include it
// after the project's  void blend(int x, int y, uint16_t c, uint32_t a)  (see ui32_text.h): discs, rings and lines
// draw through it; boxes and clearTo write straight into ui32::fb (a project with layers of its own blends instead).
//
//   using namespace ui32::draw;
//   clearTo(colour); roundRect(x, y, w, h, radius, colour); line(x0, y0, x1, y1, width, colour); disc(cx, cy, r, colour);
#pragma once
#include <Arduino.h>
#include "ui32_panel.h"

namespace ui32 {
namespace draw {

void clearTo(uint16_t c) {
  uint32_t two = (uint32_t)c << 16 | c, *p = (uint32_t *)fb;
  for (size_t i = 0, n = (size_t)W * H / 2; i < n; i++) p[i] = two;
}

void fillRect(int x, int y, int w, int h, uint16_t c, uint8_t a = 255) {
  int x0 = max(0, x), x1 = min(W, x + w), y0 = max(0, y), y1 = min(H, y + h);
  for (int xx = x0; xx < x1; xx++) {
    uint16_t *p = fb + idx(xx, y0);
    for (int yy = y0; yy < y1; yy++, p++) *p = a >= 255 ? c : mix(*p, c, a);
  }
}

// which corners are rounded: any of these, or'd
enum Corners : uint8_t { TL = 1, TR = 2, BL = 4, BR = 8, ALL = 15 };

// how much of pixel (i, j) of a w x h box is inside its rounded corners (radius r): 0..1
static inline float roundCov(int i, int j, int w, int h, int r, uint8_t corners = ALL) {
  float dx = i < r ? r - (i + 0.5f) : (i >= w - r ? (i + 0.5f) - (w - r) : -1);
  if (dx < 0) return 1;
  float dy = j < r ? r - (j + 0.5f) : (j >= h - r ? (j + 0.5f) - (h - r) : -1);
  if (dy < 0) return 1;
  if (!(corners & ((i < r ? (j < r ? TL : BL) : (j < r ? TR : BR))))) return 1;
  return constrain(r + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
}

void roundRect(int x, int y, int w, int h, int r, uint16_t c, uint8_t a = 255, uint8_t corners = ALL) {
  r = min(r, min(w, h) / 2);
  for (int i = 0; i < w; i++) {
    int xx = x + i;
    if ((unsigned)xx >= (unsigned)W) continue;
    bool corner = i < r || i >= w - r;
    uint16_t *col = fb + (size_t)(W - 1 - xx) * NW;
    for (int j = 0; j < h; j++) {
      int yy = y + j;
      if ((unsigned)yy >= (unsigned)H) continue;
      uint32_t al = a;
      if (corner && (j < r || j >= h - r)) {
        float cov = roundCov(i, j, w, h, r, corners);
        if (cov <= 0) continue;
        al = (uint32_t)(a * cov);
      }
      uint16_t *p = col + yy;
      *p = al >= 255 ? c : mix(*p, c, al);
    }
  }
}

// a card: a 1-pixel border round a filled box
void card(int x, int y, int w, int h, int r, uint16_t fill, uint16_t border) {
  roundRect(x, y, w, h, r, border);
  roundRect(x + 1, y + 1, w - 2, h - 2, r - 1, fill);
}

void disc(float cx, float cy, float r, uint16_t c, uint8_t a = 255) {  // anti-aliased
  for (int y = cy - r - 1; y <= cy + r + 1; y++)
    for (int x = cx - r - 1; x <= cx + r + 1; x++) {
      float cov = constrain(r + 0.5f - sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy)), 0.0f, 1.0f);
      if (cov > 0) blend(x, y, c, (uint32_t)(a * cov));
    }
}

void ring(float cx, float cy, float r, float t, uint16_t c, uint8_t a) {  // a circle's outline, t thick
  for (int y = cy - r - t; y <= cy + r + t; y++)
    for (int x = cx - r - t; x <= cx + r + t; x++) {
      float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
      float cov = constrain(t / 2 + 0.5f - fabsf(d - r), 0.0f, 1.0f);
      if (cov > 0) blend(x, y, c, (uint32_t)(a * cov));
    }
}

// anti-aliased, round ends (alpha: how solid)
void line(float x0, float y0, float x1, float y1, float wid, uint16_t c, uint8_t a = 255) {
  float vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy, hw = wid / 2;
  for (int y = min(y0, y1) - hw - 1; y <= max(y0, y1) + hw + 1; y++)
    for (int x = min(x0, x1) - hw - 1; x <= max(x0, x1) + hw + 1; x++) {
      float px = x + 0.5f - x0, py = y + 0.5f - y0, t = len2 ? constrain((px * vx + py * vy) / len2, 0.0f, 1.0f) : 0;
      float dx = px - t * vx, dy = py - t * vy, cov = constrain(hw + 0.5f - sqrtf(dx * dx + dy * dy), 0.0f, 1.0f);
      if (cov > 0) blend(x, y, c, (uint32_t)(a * cov));
    }
}

}  // namespace draw
}  // namespace ui32
