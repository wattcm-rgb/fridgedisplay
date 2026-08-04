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

int PageManager::findPrevWithData(int fromExclusive) const {
  for (size_t step = 1; step <= count_; step++) {
    int idx = ((fromExclusive - (int)step) % (int)count_ + (int)count_) % (int)count_;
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

void PageManager::recede(unsigned long now) {
  int prev = findPrevWithData(currentIndex_);
  if (prev >= 0) currentIndex_ = prev;
  lastRotate_ = now;
}

void PageManager::handleSwipe(int direction) {
  unsigned long now = millis();
  if (direction < 0) {
    recede(now);
  } else {
    advance(now);
  }
  pausedUntil_ = now + settings::TOUCH_PAUSE_MS;
}

void PageManager::loop(TFT_eSPI &tft) {
  unsigned long now = millis();

  // Fetch-visibility uses the plain structural next slot, NOT "next page
  // that already has data" — a page with no data yet would never qualify
  // as "next" under that definition, so it could never fetch and would be
  // permanently stuck with no data. Structural adjacency avoids that
  // deadlock; findNextWithData (skip-empty-pages) is only for actual
  // rotation, in advance()/recede() below.
  int structuralNext = (currentIndex_ + 1) % (int)count_;
  for (size_t i = 0; i < count_; i++) {
    bool visible = (int)i == currentIndex_ || (int)i == structuralNext;
    pages_[i]->tick(visible);
  }

  bool paused = now < pausedUntil_;
  if (!paused && now - lastRotate_ >= settings::ROTATION_INTERVAL_MS) {
    advance(now);
  }

  if (!anyPageHasData()) {
    bool changed = lastRenderedIndex_ != -1;
    bool periodic = now - lastRenderMs_ >= settings::PAGE_REFRESH_MS;
    if (changed || periodic) {
      renderStatusScreen(tft);
      lastRenderedIndex_ = -1;
      lastRenderMs_ = now;
    }
    return;
  }

  // The current page may have lost its data since it was last shown (e.g.
  // its cache/backoff state changed) — skip forward rather than render blank.
  if (!pages_[currentIndex_]->hasData()) {
    advance(now);
  }

  // Only actually redraw when the page changed, its data changed, or a
  // slow periodic refresh is due (keeps the stale-dot/clock-driven bits
  // from going stale forever on an otherwise-static screen). Redrawing
  // every loop() call — many hundreds of times a second — is what caused
  // the visible flicker.
  bool pageChanged = currentIndex_ != lastRenderedIndex_;
  bool dataChanged = pages_[currentIndex_]->consumeDirty();
  bool periodicRefresh = now - lastRenderMs_ >= settings::PAGE_REFRESH_MS;
  if (pageChanged || dataChanged || periodicRefresh) {
    pages_[currentIndex_]->render(tft);
    lastRenderedIndex_ = currentIndex_;
    lastRenderMs_ = now;
  }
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
