// Shared fonts, spacing and colour helpers so pages don't each invent their
// own. Fonts are the GFXFF (Adafruit GFX) fonts bundled inside the TFT_eSPI
// library's own Fonts/ folder — available because LOAD_GFXFF is set in
// platformio.ini, no extra install needed.
#pragma once

// Font symbols (FreeSans9pt7b, FreeMonoBold12pt7b, etc.) come from
// TFT_eSPI.h itself: with LOAD_GFXFF set (platformio.ini), TFT_eSPI's own
// Fonts/GFXFF/gfxfont.h already #includes the full Adafruit free-font set,
// unguarded. #including any of those font headers again here would
// redefine the same symbols in this translation unit.
#include <TFT_eSPI.h>

namespace theme {

// --- Palette ----------------------------------------------------------
constexpr uint16_t COLOR_BG = TFT_BLACK;
constexpr uint16_t COLOR_TEXT = TFT_WHITE;
constexpr uint16_t COLOR_TEXT_DIM = 0x7BEF;   // mid grey (RGB565)
constexpr uint16_t COLOR_STALE_DOT = 0xFD20;  // amber
constexpr uint16_t COLOR_ERROR = 0xF800;      // red, reserved for real errors —
                                               // NOT used for "no flights", see spec

// --- Fonts --------------------------------------------------------------
// Bins page
constexpr const GFXfont *FONT_BIN_LABEL = &FreeSansBold18pt7b;
constexpr const GFXfont *FONT_DAY_WORD_LARGE = &FreeSansBold24pt7b;
constexpr const GFXfont *FONT_DAY_WORD_SMALL = &FreeSansBold18pt7b;  // fallback if it won't fit
constexpr const GFXfont *FONT_DATE = &FreeSans12pt7b;

// Flights page — plain sans-serif (Arial/Calibri-like), not the original
// spec's monospace "departure board" look, at the user's request.
constexpr const GFXfont *FONT_FLIGHT_NAME = &FreeSansBold12pt7b;  // airline name, next to logo
constexpr const GFXfont *FONT_FLIGHT_LABEL = &FreeSans9pt7b;      // "Aircraft:", "Altitude:" etc rows
constexpr const GFXfont *FONT_FLIGHT_DIM = &FreeSans9pt7b;        // progress bar codes + caption
constexpr const GFXfont *FONT_FLIGHT_BIG = &FreeSansBold18pt7b;   // "NO CONTACTS" / "NO DATA YET"

// General
constexpr const GFXfont *FONT_STATUS = &FreeSans9pt7b;

// --- Spacing --------------------------------------------------------------
constexpr int MARGIN = 10;
constexpr int LOGO_SIZE = 64;
// A dark strip at the very top of every page, so the header text stays
// legible regardless of that page's own background colour (bins' colour
// block in particular). All page content sits below this.
constexpr int HEADER_HEIGHT = 24;

// --- Colour helpers -------------------------------------------------------

// Parses "#RRGGBB" into a 16-bit RGB565 colour for TFT_eSPI. Returns white
// on a malformed string rather than asserting — a bad hex code from the
// bins spreadsheet shouldn't crash the display.
inline uint16_t hexToRgb565(const char *hex) {
  if (!hex || hex[0] != '#' || strlen(hex) < 7) return TFT_WHITE;
  auto hexPair = [&](int offset) -> uint8_t {
    return strtoul(String(hex).substring(offset, offset + 2).c_str(), nullptr, 16);
  };
  uint8_t r = hexPair(1);
  uint8_t g = hexPair(3);
  uint8_t b = hexPair(5);
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Relative luminance (ITU-R BT.601) decides whether black or white text
// reads better on a given background colour, so a yellow bin block doesn't
// get white text. Threshold of 150/255 is the usual rule-of-thumb cutoff.
inline uint16_t textColorFor(const char *hex) {
  if (!hex || hex[0] != '#' || strlen(hex) < 7) return TFT_BLACK;
  auto hexPair = [&](int offset) -> uint8_t {
    return strtoul(String(hex).substring(offset, offset + 2).c_str(), nullptr, 16);
  };
  uint8_t r = hexPair(1);
  uint8_t g = hexPair(3);
  uint8_t b = hexPair(5);
  int luminance = (299 * r + 587 * g + 114 * b) / 1000;
  return luminance > 150 ? TFT_BLACK : TFT_WHITE;
}

}  // namespace theme
