// Drawing text, and the setup network's screen (uiFramework32). Include it after the project's
//   void blend(int x, int y, uint16_t c, uint32_t a)   // colour c over the pixel at landscape (x, y), a 0-255
// which is how everything here draws (so a project's own layers and dirty-tile tracking still apply).
//
//   ui32::drawText(fBody, "Hello", x, baseline, colour, ui32::CENTER);
//   ui32::drawSetupScreen(SSID, colours);   // "Join the Wi-Fi network ..." (ui32_appass.h)
#pragma once
#include <Arduino.h>
#include "ui32_font.h"
#include "ui32_fonts.h"
#include "ui32_panel.h"
#include "ui32_appass.h"

namespace ui32 {

int drawText(const AAFont &f, const char *s, int x, int baseline, uint16_t c, Align a = LEFT, uint8_t alpha = 255) {
  int w = textWidth(f, s);
  if (a == CENTER) x -= w / 2;
  if (a == RIGHT) x -= w;
  while (*s) {
    const AAGlyph *g = glyph(f, nextCp(s));
    if (!g) continue;
    const uint8_t *bits = f.bits + g->off;
    int rowBytes = (g->w + 1) / 2;
    for (int gy = 0; gy < g->h; gy++)
      for (int gx = 0; gx < g->w; gx++) {
        uint8_t a4 = (bits[gy * rowBytes + (gx >> 1)] >> ((gx & 1) ? 0 : 4)) & 0x0F;
        if (a4) blend(x + g->dx + gx, baseline + g->dy + gy, c, a4 * 17 * alpha / 255);
      }
    x += g->adv;
  }
  return w;
}

struct SetupColours {
  uint16_t text = rgb(150, 165, 190);    // the lines between
  uint16_t accent = rgb(96, 165, 250);   // the network and the address
  uint16_t pass = 0xFFFF;                // the password
  uint16_t hint = rgb(100, 115, 140);    // "Tap to close"
};

// the setup network's screen, on whatever the project has cleared the screen to: the network, its password (one the
// board made up; one typed on the page is never shown, and a USB flash replaces it: ui32_appass.h) and the address,
// all big (smaller only if one is too wide). pass: a fixed password instead of ui32_appass.h's
void drawSetupScreen(const char *ssid, const SetupColours &c = SetupColours(),
                     const char *pass = nullptr, const char *bottom = "Tap to close") {
  const int cx = W / 2, y = 10, h = H - 20;
  auto big = [&](const char *t, int baseline, uint16_t col) {
    if (textWidth(fCode, t) <= W - 24) drawText(fCode, t, cx, baseline, col, CENTER);
    else drawText(fHead, fit(fHead, t, W - 24).c_str(), cx, baseline - 6, col, CENTER);
  };
  bool shown = pass || apPassMade;
  const char *p = pass ? pass : apPass;
  drawText(fBody, "Join the Wi-Fi network", cx, y + 30, c.text, CENTER);
  big(ssid, y + 82, c.accent);
  drawText(fBody, !p[0] ? "with no password" : shown ? "Password" : "Password hidden: re-flash to reset", cx, y + 126,
           c.text, CENTER);
  if (p[0]) big(shown ? p : "-", y + 178, c.pass);
  drawText(fBody, "then open", cx, p[0] ? y + 222 : y + 180, c.text, CENTER);
  big("192.168.4.1", p[0] ? y + 274 : y + 232, c.accent);
  if (bottom) drawText(fBody, bottom, cx, y + h - 8, c.hint, CENTER);
}

}  // namespace ui32
