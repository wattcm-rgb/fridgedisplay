// Small drawing helpers shared between pages. Kept free of any page-specific
// logic so a fourth page can reuse them without pulling in bins or flights
// code.
#pragma once

#include <TFT_eSPI.h>

namespace widgets {

// Draws text centred horizontally at the given top y, using whichever of the
// two fonts is the largest that still fits within maxWidth. Used for the
// bins "day word" (TOMORROW / TODAY / Thursday), which is the biggest thing
// on screen but varies a lot in character count.
void drawFittedCenteredText(TFT_eSPI &tft, const char *text, int centerX, int y,
                             const GFXfont *preferredFont, const GFXfont *fallbackFont,
                             uint16_t color);

// Draws left-aligned text at a fixed font.
void drawText(TFT_eSPI &tft, const char *text, int x, int y, const GFXfont *font,
              uint16_t color, uint16_t bgColor = -1);

// Small filled circle in the corner indicating the shown data is stale
// (older than settings::STALE_MULTIPLIER x its refresh interval).
void drawStaleDot(TFT_eSPI &tft, int x, int y);

// Half the width of the WiFi icon, so callers can position it against a
// right margin without knowing its internal geometry.
constexpr int WIFI_ICON_HALF_WIDTH = 10;

// Phone-status-bar style WiFi indicator: three arcs fanning up from a dot.
// Connected draws the full glyph; disconnected dims it and cuts an amber
// slash through it. centerX/apexY locate the dot at the bottom of the fan —
// the glyph extends upward and outward from there, occupying roughly
// 2 x WIFI_ICON_HALF_WIDTH across and 14px up.
//
// drawPageHeader() already places one on every page, so pages don't
// normally need to call this themselves; it's exposed for the status screen,
// which has no header strip of its own.
void drawWifiIcon(TFT_eSPI &tft, int centerX, int apexY, bool connected);

// A dark strip across the top of the screen with the page's name in it —
// call first, before any other drawing. All page content should then be
// laid out starting at y >= theme::HEADER_HEIGHT.
void drawPageHeader(TFT_eSPI &tft, const char *title);

// "grey" -> "Grey". Used as the on-screen bin label since the bins.json
// schema in use has no separate label field, only a colour per key.
String capitalize(const String &key);

}  // namespace widgets
