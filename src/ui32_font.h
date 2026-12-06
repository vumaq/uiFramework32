// Anti-aliased text (uiFramework32): fonts made by tools/uifonts.py (4-bit alpha glyphs), measured here and drawn by
// ui32_text.h. The shared fonts are in ui32_fonts.h; a project's own generated fonts.h includes this.
#pragma once
#include <Arduino.h>

struct AAGlyph { uint16_t cp; uint32_t off; uint8_t w, h; int8_t dx, dy; uint8_t adv; };
struct AAFont { const AAGlyph *glyphs; uint16_t n; const uint8_t *bits; uint8_t ascent, lineH; };

namespace ui32 {

enum Align { LEFT, CENTER, RIGHT };

const AAGlyph *glyph(const AAFont &f, uint16_t cp) {
  for (int i = 0; i < f.n; i++)
    if (f.glyphs[i].cp == cp) return &f.glyphs[i];
  return nullptr;
}

int nextCp(const char *&s) {  // UTF-8, up to 3 bytes (enough for °, ·, €, £, ¥, –)
  uint8_t c = *s++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && *s) return ((c & 0x1F) << 6) | (*s++ & 0x3F);
  if ((c & 0xF0) == 0xE0 && s[0] && s[1]) {
    int cp = ((c & 0x0F) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F);
    s += 2;
    return cp;
  }
  while ((*s & 0xC0) == 0x80) s++;  // longer ones: skipped
  return '?';
}

int textWidth(const AAFont &f, const char *s) {
  int w = 0;
  while (*s) {
    const AAGlyph *g = glyph(f, nextCp(s));
    if (g) w += g->adv;
  }
  return w;
}

// s cut to fit maxW, ending "..." if it had to be
String fit(const AAFont &f, const String &s, int maxW) {
  if (textWidth(f, s.c_str()) <= maxW) return s;
  String t = s;
  while (t.length() && textWidth(f, (t + "...").c_str()) > maxW) {
    t.remove(t.length() - 1);
    while (t.length() && (t[t.length() - 1] & 0xC0) == 0x80) t.remove(t.length() - 1);  // (a whole character)
    if (t.length() && (t[t.length() - 1] & 0xC0) == 0xC0) t.remove(t.length() - 1);
  }
  t.trim();
  return t + "...";
}

}  // namespace ui32
