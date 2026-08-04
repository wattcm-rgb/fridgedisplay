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

// Left-aligned version of drawFittedCenteredText: uses preferredFont unless
// it would exceed maxWidth, in which case it drops to fallbackFont. Used
// for flight telemetry lines, whose length varies with the actual numbers
// (a 5-digit altitude vs a 3-digit one) in a way that's impractical to
// pre-size for.
void drawFittedText(TFT_eSPI &tft, const char *text, int x, int y, int maxWidth,
                     const GFXfont *preferredFont, const GFXfont *fallbackFont, uint16_t color);

// Small filled circle in the corner indicating the shown data is stale
// (older than settings::STALE_MULTIPLIER x its refresh interval).
void drawStaleDot(TFT_eSPI &tft, int x, int y);

// A dark strip across the top of the screen with the page's name in it —
// call first, before any other drawing. All page content should then be
// laid out starting at y >= theme::HEADER_HEIGHT.
void drawPageHeader(TFT_eSPI &tft, const char *title);

// "grey" -> "Grey". Used as the on-screen bin label since the bins.json
// schema in use has no separate label field, only a colour per key.
String capitalize(const String &key);

}  // namespace widgets
