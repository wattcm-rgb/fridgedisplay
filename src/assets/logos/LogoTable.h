// Airline logo lookup by ICAO callsign prefix (first 3 letters, e.g. "BAW").
// See README.md in this folder for why the table starts empty and how to
// add real logos with tools/png_to_rgb565.py.
#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

namespace logos {

// Draws a 64x64 logo at (x, y). Uses a registered PROGMEM bitmap if one
// exists for icaoPrefix, otherwise draws the deterministic hashed-colour
// fallback (filled circle + prefix text) — there's never a blank gap.
void draw(TFT_eSPI &tft, const String &icaoPrefix, int x, int y);

}  // namespace logos
