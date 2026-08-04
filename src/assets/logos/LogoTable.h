// Airline logo lookup by ICAO callsign prefix (first 3 letters, e.g. "BAW").
// See README.md in this folder for how the badge set was generated.
#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

namespace logos {

// Draws a logo at (x, y), sized size x size (source bitmaps are 64x64;
// anything else is nearest-neighbour scaled). Uses a registered PROGMEM
// bitmap if one exists for icaoPrefix, otherwise draws the deterministic
// hashed-colour fallback (filled circle + prefix text) — there's never a
// blank gap.
void draw(TFT_eSPI &tft, const String &icaoPrefix, int x, int y, int size = 64);

// The airline's brand colour if known (same colour as its badge
// background), otherwise the same hashed colour drawFallback() would use.
// For a small accent touch (e.g. a divider line) elsewhere on the page.
uint16_t accentColorFor(const String &icaoPrefix);

}  // namespace logos
