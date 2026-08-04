#include "Widgets.h"

#include "Theme.h"

namespace widgets {

void drawText(TFT_eSPI &tft, const char *text, int x, int y, const GFXfont *font,
              uint16_t color, uint16_t bgColor) {
  tft.setFreeFont(font);
  tft.setTextColor(color, bgColor);
  tft.setCursor(x, y);
  tft.print(text);
}

void drawFittedCenteredText(TFT_eSPI &tft, const char *text, int centerX, int y,
                             const GFXfont *preferredFont, const GFXfont *fallbackFont,
                             uint16_t color) {
  tft.setFreeFont(preferredFont);
  const GFXfont *chosen = preferredFont;
  if (tft.textWidth(text) > tft.width() - 2 * theme::MARGIN) {
    chosen = fallbackFont;
    tft.setFreeFont(chosen);
  }
  int w = tft.textWidth(text);
  tft.setTextColor(color, theme::COLOR_BG);
  tft.setCursor(centerX - w / 2, y);
  tft.print(text);
}

void drawFittedText(TFT_eSPI &tft, const char *text, int x, int y, int maxWidth,
                     const GFXfont *preferredFont, const GFXfont *fallbackFont, uint16_t color) {
  tft.setFreeFont(preferredFont);
  if (tft.textWidth(text) > maxWidth) {
    tft.setFreeFont(fallbackFont);
  }
  tft.setTextColor(color, theme::COLOR_BG);
  tft.setCursor(x, y);
  tft.print(text);
}

void drawStaleDot(TFT_eSPI &tft, int x, int y) {
  tft.fillCircle(x, y, 4, theme::COLOR_STALE_DOT);
}

void drawPageHeader(TFT_eSPI &tft, const char *title) {
  tft.fillRect(0, 0, tft.width(), theme::HEADER_HEIGHT, theme::COLOR_BG);
  tft.setFreeFont(theme::FONT_STATUS);
  tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
  tft.setCursor(theme::MARGIN, theme::HEADER_HEIGHT - 7);
  tft.print(title);
}

String capitalize(const String &key) {
  if (key.length() == 0) return key;
  String out = key;
  out[0] = toupper(out[0]);
  return out;
}

}  // namespace widgets
