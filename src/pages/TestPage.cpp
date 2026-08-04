#include "TestPage.h"

#include "ui/Theme.h"

void TestPage::render(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);
  tft.setFreeFont(theme::FONT_DAY_WORD_LARGE);
  tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
  const char *text = "Test";
  int w = tft.textWidth(text);
  tft.setCursor(tft.width() / 2 - w / 2, tft.height() / 2);
  tft.print(text);
}
