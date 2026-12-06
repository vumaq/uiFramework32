#!/usr/bin/env python3
"""Generate src/ui32_fonts.h: the fonts every board shares (uifonts.UI_FONTS). Run: python3 tools/make_fonts.py"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uifonts  # noqa: E402

uifonts.make_fonts(os.path.join(HERE, "..", "src", "ui32_fonts.h"), uifonts.UI_FONTS, include='"ui32_font.h"')
