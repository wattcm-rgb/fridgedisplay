// Owns the list of pages, auto-rotation timing, touch-pause behaviour, and
// the "no page has data" status screen. Adding a page means adding it to the
// list passed in here — nothing in this class is bins- or flights-specific.
#pragma once

#include <TFT_eSPI.h>

#include "net/WifiManager.h"
#include "pages/Page.h"

class PageManager {
 public:
  PageManager(Page **pages, size_t count, WifiManager &wifi);

  // Call every loop(). Ticks all pages (so fetch scheduling keeps running
  // regardless of what's on screen) and renders whichever page is current.
  void loop(TFT_eSPI &tft);

  // Call when a tap is detected: advances one page and pauses auto-rotation
  // for settings::TOUCH_PAUSE_MS.
  void handleTouch();

 private:
  Page **pages_;
  size_t count_;
  WifiManager &wifi_;
  int currentIndex_ = 0;
  unsigned long lastRotate_ = 0;
  unsigned long pausedUntil_ = 0;

  int findNextWithData(int fromExclusive) const;
  bool anyPageHasData() const;
  void advance(unsigned long now);
  void renderStatusScreen(TFT_eSPI &tft);
};
