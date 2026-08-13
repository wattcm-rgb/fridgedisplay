// Owns the list of pages, auto-rotation timing, swipe-pause behaviour, and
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
  // regardless of what's on screen) and renders whichever page is current —
  // but only actually redraws when something changed, to avoid flickering
  // the screen on every call.
  void loop(TFT_eSPI &tft);

  // direction > 0 moves forward, < 0 moves back. Pauses auto-rotation for
  // settings::TOUCH_PAUSE_MS either way.
  void handleSwipe(int direction);

 private:
  Page **pages_;
  size_t count_;
  WifiManager &wifi_;
  int currentIndex_ = 0;
  unsigned long lastRotate_ = 0;

  // Stored as "when the pause started" plus a duration rather than as an
  // absolute deadline, so the comparison in loop() is a subtraction and
  // therefore safe across the millis() rollover at ~49.7 days. An absolute
  // `now < pausedUntil_` deadline misbehaves for a minute either side of the
  // wrap; this device is meant to run untended for months.
  bool pauseActive_ = false;
  unsigned long pauseStartedMs_ = 0;

  // -2 = nothing rendered yet, -1 = status screen was last shown, >=0 = a
  // real page index. Used purely to detect "did the on-screen content
  // change" so loop() can skip redundant redraws.
  int lastRenderedIndex_ = -2;
  unsigned long lastRenderMs_ = 0;

  // WiFi state as of the last repaint, so a change in it can force one —
  // the header's WiFi icon would otherwise be up to PAGE_REFRESH_MS stale.
  bool lastRenderedWifi_ = false;

  int findNextWithData(int fromExclusive) const;
  bool anyPageHasData() const;
  void advance(unsigned long now);        // auto-rotation: skips empty pages
  void advanceManual(unsigned long now);  // swipe: never skips
  void recedeManual(unsigned long now);   // swipe: never skips
  void renderStatusScreen(TFT_eSPI &tft);
};
