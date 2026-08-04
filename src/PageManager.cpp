#include "PageManager.h"

#include "Resilience.h"
#include "config/settings.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

PageManager::PageManager(Page **pages, size_t count, WifiManager &wifi)
    : pages_(pages), count_(count), wifi_(wifi) {}

int PageManager::findNextWithData(int fromExclusive) const {
  for (size_t step = 1; step <= count_; step++) {
    int idx = (fromExclusive + step) % count_;
    if (pages_[idx]->hasData()) return idx;
  }
  return -1;
}

bool PageManager::anyPageHasData() const {
  for (size_t i = 0; i < count_; i++) {
    if (pages_[i]->hasData()) return true;
  }
  return false;
}

void PageManager::advance(unsigned long now) {
  int next = findNextWithData(currentIndex_);
  if (next >= 0) currentIndex_ = next;
  lastRotate_ = now;
}

void PageManager::handleTouch() {
  unsigned long now = millis();
  advance(now);
  pausedUntil_ = now + settings::TOUCH_PAUSE_MS;
}

void PageManager::loop(TFT_eSPI &tft) {
  unsigned long now = millis();

  // Every page gets a tick so its own fetch schedule keeps running
  // regardless of what's currently shown. isActiveOrNext tells pages that
  // only want to fetch while visible (flights) whether now qualifies.
  int nextIdx = findNextWithData(currentIndex_);
  for (size_t i = 0; i < count_; i++) {
    bool visible = (int)i == currentIndex_ || (int)i == nextIdx;
    pages_[i]->tick(visible);
  }

  bool paused = now < pausedUntil_;
  if (!paused && now - lastRotate_ >= settings::ROTATION_INTERVAL_MS) {
    advance(now);
  }

  if (!anyPageHasData()) {
    renderStatusScreen(tft);
    return;
  }

  // The current page may have lost its data since it was last shown (e.g.
  // its cache/backoff state changed) — skip forward rather than render blank.
  if (!pages_[currentIndex_]->hasData()) {
    advance(now);
  }

  pages_[currentIndex_]->render(tft);
}

void PageManager::renderStatusScreen(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);
  tft.setFreeFont(theme::FONT_STATUS);
  tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);

  tft.setCursor(theme::MARGIN, 60);
  tft.print("No data yet");

  tft.setCursor(theme::MARGIN, 100);
  tft.print(wifi_.isConnected() ? "WiFi: connected" : "WiFi: not connected");

  String err = resilience::lastErrorSummary();
  tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
  tft.setCursor(theme::MARGIN, 140);
  tft.print(err.length() ? ("Last error: " + err) : "Last error: none yet");
}
