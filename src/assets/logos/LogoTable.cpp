#include "LogoTable.h"

#include "ui/Theme.h"

#include "LogoAAL.h"
#include "LogoACA.h"
#include "LogoAEE.h"
#include "LogoAFR.h"
#include "LogoBAW.h"
#include "LogoCAI.h"
#include "LogoCLX.h"
#include "LogoCPA.h"
#include "LogoDAL.h"
#include "LogoDHL.h"
#include "LogoDLH.h"
#include "LogoEDW.h"
#include "LogoEIN.h"
#include "LogoETD.h"
#include "LogoEWG.h"
#include "LogoEXS.h"
#include "LogoEZY.h"
#include "LogoFDX.h"
#include "LogoFIN.h"
#include "LogoIBE.h"
#include "LogoICE.h"
#include "LogoKLM.h"
#include "LogoLOG.h"
#include "LogoNAX.h"
#include "LogoQTR.h"
#include "LogoRYR.h"
#include "LogoSAS.h"
#include "LogoSIA.h"
#include "LogoSWR.h"
#include "LogoSXS.h"
#include "LogoTHY.h"
#include "LogoTOM.h"
#include "LogoTRA.h"
#include "LogoTSC.h"
#include "LogoUAE.h"
#include "LogoUAL.h"
#include "LogoUPS.h"
#include "LogoVIR.h"
#include "LogoWJA.h"
#include "LogoWZZ.h"

namespace logos {
namespace {

struct Entry {
  const char *prefix;
  const uint16_t *bitmap;  // 64x64 RGB565, PROGMEM
  const char *brandHex;    // same colour as the badge background
};

// Generated brand-coloured badges (rounded rect + ICAO code), not scraped
// logo artwork — see tools/svg_badges_to_headers.py and
// glasgow_airspace_airlines_logos_bundle.zip. Covers airlines commonly seen
// over central Scotland; anything else falls back to the hashed circle.
const Entry kTable[] = {
    {"AAL", kLogoAAL, "#0078D2"}, {"ACA", kLogoACA, "#F01428"}, {"AEE", kLogoAEE, "#002B49"},
    {"AFR", kLogoAFR, "#002157"}, {"BAW", kLogoBAW, "#01295C"}, {"CAI", kLogoCAI, "#CC1231"},
    {"CLX", kLogoCLX, "#E2001A"}, {"CPA", kLogoCPA, "#006564"}, {"DAL", kLogoDAL, "#003A70"},
    {"DHL", kLogoDHL, "#FFCC00"}, {"DLH", kLogoDLH, "#05164D"}, {"EDW", kLogoEDW, "#D71920"},
    {"EIN", kLogoEIN, "#006272"}, {"ETD", kLogoETD, "#BD9B60"}, {"EWG", kLogoEWG, "#631A54"},
    {"EXS", kLogoEXS, "#E0001B"}, {"EZY", kLogoEZY, "#FF6600"}, {"FDX", kLogoFDX, "#4D148C"},
    {"FIN", kLogoFIN, "#0B1560"}, {"IBE", kLogoIBE, "#D7192D"}, {"ICE", kLogoICE, "#00205B"},
    {"KLM", kLogoKLM, "#00A1DE"}, {"LOG", kLogoLOG, "#DDA726"}, {"NAX", kLogoNAX, "#D81939"},
    {"QTR", kLogoQTR, "#5C0632"}, {"RYR", kLogoRYR, "#073590"}, {"SAS", kLogoSAS, "#000080"},
    {"SIA", kLogoSIA, "#00205B"}, {"SWR", kLogoSWR, "#E0001B"}, {"SXS", kLogoSXS, "#F39200"},
    {"THY", kLogoTHY, "#C70A10"}, {"TOM", kLogoTOM, "#73CBE3"}, {"TRA", kLogoTRA, "#00D66C"},
    {"TSC", kLogoTSC, "#00A4E4"}, {"UAE", kLogoUAE, "#D71A21"}, {"UAL", kLogoUAL, "#002244"},
    {"UPS", kLogoUPS, "#351C15"}, {"VIR", kLogoVIR, "#CF0A2C"}, {"WJA", kLogoWJA, "#004B87"},
    {"WZZ", kLogoWZZ, "#C60C30"},
};
constexpr size_t kTableSize = sizeof(kTable) / sizeof(kTable[0]);

const Entry *findEntry(const String &prefix) {
  for (size_t i = 0; i < kTableSize; i++) {
    if (prefix == kTable[i].prefix) return &kTable[i];
  }
  return nullptr;
}

// FNV-1a over the prefix, so an airline not in kTable still always maps to
// the same colour without needing any artwork.
uint16_t hashColor(const String &prefix) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < prefix.length(); i++) {
    h ^= (uint8_t)prefix[i];
    h *= 16777619u;
  }
  // Keep components mid-range so white text stays legible on top.
  uint8_t r = 70 + (h & 0x7F);
  uint8_t g = 70 + ((h >> 8) & 0x7F);
  uint8_t b = 70 + ((h >> 16) & 0x7F);
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

void drawFallback(TFT_eSPI &tft, const String &prefix, int x, int y, int size) {
  int cx = x + size / 2;
  int cy = y + size / 2;
  tft.fillCircle(cx, cy, size / 2, hashColor(prefix));

  tft.setFreeFont(theme::FONT_FLIGHT_DIM);
  tft.setTextColor(TFT_WHITE);  // transparent bg — draws over the circle
  int w = tft.textWidth(prefix);
  tft.setCursor(cx - w / 2, cy + 5);
  tft.print(prefix);
}

}  // namespace

void draw(TFT_eSPI &tft, const String &icaoPrefix, int x, int y, int size) {
  const Entry *e = findEntry(icaoPrefix);
  if (!e) {
    drawFallback(tft, icaoPrefix, x, y, size);
    return;
  }
  if (size == 64) {
    tft.pushImage(x, y, 64, 64, e->bitmap);
    return;
  }
  // Nearest-neighbour downscale from the 64x64 source — only runs on an
  // actual redraw (data change / page switch / periodic refresh), not per
  // frame, so per-pixel drawPixel calls are fine here.
  for (int ty = 0; ty < size; ty++) {
    int sy = ty * 64 / size;
    for (int tx = 0; tx < size; tx++) {
      int sx = tx * 64 / size;
      tft.drawPixel(x + tx, y + ty, e->bitmap[sy * 64 + sx]);
    }
  }
}

uint16_t accentColorFor(const String &icaoPrefix) {
  const Entry *e = findEntry(icaoPrefix);
  if (e) return theme::hexToRgb565(e->brandHex);
  return hashColor(icaoPrefix);
}

}  // namespace logos
