#include "LogoTable.h"

#include "ui/Theme.h"

namespace logos {
namespace {

struct Entry {
  const char *prefix;
  const uint16_t *bitmap;  // 64x64 RGB565, PROGMEM
};

// Empty for now — see README.md in this folder. Once you've run
// tools/png_to_rgb565.py on a logo PNG, #include its generated header above
// and replace this with `const Entry kTable[] = { {"BAW", kLogoBAW}, ... };`.
const Entry *const kTable = nullptr;
constexpr size_t kTableSize = 0;

const Entry *findEntry(const String &prefix) {
  for (size_t i = 0; i < kTableSize; i++) {
    if (prefix == kTable[i].prefix) return &kTable[i];
  }
  return nullptr;
}

// FNV-1a over the prefix, so the same airline always maps to the same
// colour without needing any artwork.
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

void drawFallback(TFT_eSPI &tft, const String &prefix, int x, int y) {
  int cx = x + theme::LOGO_SIZE / 2;
  int cy = y + theme::LOGO_SIZE / 2;
  tft.fillCircle(cx, cy, theme::LOGO_SIZE / 2, hashColor(prefix));

  tft.setFreeFont(theme::FONT_FLIGHT_DIM);
  tft.setTextColor(TFT_WHITE);  // transparent bg — draws over the circle
  int w = tft.textWidth(prefix);
  tft.setCursor(cx - w / 2, cy + 5);
  tft.print(prefix);
}

}  // namespace

void draw(TFT_eSPI &tft, const String &icaoPrefix, int x, int y) {
  const Entry *e = findEntry(icaoPrefix);
  if (e) {
    tft.pushImage(x, y, theme::LOGO_SIZE, theme::LOGO_SIZE, e->bitmap);
    return;
  }
  drawFallback(tft, icaoPrefix, x, y);
}

}  // namespace logos
