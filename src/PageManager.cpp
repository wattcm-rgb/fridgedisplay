#include "PageManager.h"

#include "Diagnostics.h"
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

// Auto-rotation (the 15s timer) skips pages with no data — no point the
// display passively cycling onto a blank/uninformative page on its own.
void PageManager::advance(unsigned long now) {
  int next = findNextWithData(currentIndex_);
  if (next >= 0) currentIndex_ = next;
  lastRotate_ = now;
}

// Manual swipe deliberately does NOT skip empty pages: a page a human
// chose to navigate to should always show something — cached/live data,
// "no contacts", or an explicit "no data yet / last error" — rather than
// being entirely unreachable until its first successful fetch. Every
// Page::render() is expected to handle being called with hasData()==false.
void PageManager::advanceManual(unsigned long now) {
  currentIndex_ = (currentIndex_ + 1) % (int)count_;
  lastRotate_ = now;
}

void PageManager::recedeManual(unsigned long now) {
  currentIndex_ = ((currentIndex_ - 1) % (int)count_ + (int)count_) % (int)count_;
  lastRotate_ = now;
}

void PageManager::handleSwipe(int direction) {
  unsigned long now = millis();
  if (direction < 0) {
    recedeManual(now);
  } else {
    advanceManual(now);
  }
  pauseActive_ = true;
  pauseStartedMs_ = now;
}

void PageManager::loop(TFT_eSPI &tft) {
  unsigned long now = millis();

  // Fetch-visibility uses the plain structural next slot, NOT "next page
  // that already has data" — a page with no data yet would never qualify
  // as "next" under that definition, so it could never fetch and would be
  // permanently stuck with no data. Structural adjacency avoids that
  // deadlock; findNextWithData (skip-empty-pages) is only for auto-rotation,
  // in advance() below.
  int structuralNext = (currentIndex_ + 1) % (int)count_;
  for (size_t i = 0; i < count_; i++) {
    bool visible = (int)i == currentIndex_ || (int)i == structuralNext;
    pages_[i]->tick(visible);
  }

  if (pauseActive_ && now - pauseStartedMs_ >= settings::TOUCH_PAUSE_MS) pauseActive_ = false;
  if (!pauseActive_ && now - lastRotate_ >= settings::ROTATION_INTERVAL_MS) {
    advance(now);
  }

  // The WiFi icon in every page header is only as truthful as the last
  // redraw, and redraws are otherwise up to PAGE_REFRESH_MS (2 min) apart on
  // a static page — long enough that a glance at the screen could show a
  // connected icon on a device that dropped off the network a minute ago.
  // Treat a change in link state as a content change so it repaints at once.
  bool wifiConnected = wifi_.isConnected();
  bool wifiChanged = wifiConnected != lastRenderedWifi_;

  if (!anyPageHasData()) {
    bool changed = lastRenderedIndex_ != -1;
    bool periodic = now - lastRenderMs_ >= settings::PAGE_REFRESH_MS;
    if (changed || periodic || wifiChanged) {
      renderStatusScreen(tft);
      lastRenderedIndex_ = -1;
      lastRenderedWifi_ = wifiConnected;
      lastRenderMs_ = now;
    }
    return;
  }

  // No auto-correction here if the current page lacks data — that's
  // expected and fine when the user manually swiped to it (see
  // advanceManual/recedeManual). render() is required to handle that case.

  // Only actually redraw when the page changed, its data changed, or a
  // slow periodic refresh is due (keeps the stale-dot/clock-driven bits
  // from going stale forever on an otherwise-static screen). Redrawing
  // every loop() call — many hundreds of times a second — is what caused
  // the visible flicker.
  bool pageChanged = currentIndex_ != lastRenderedIndex_;
  bool dataChanged = pages_[currentIndex_]->consumeDirty();
  bool periodicRefresh = now - lastRenderMs_ >= settings::PAGE_REFRESH_MS;
  if (pageChanged || dataChanged || periodicRefresh || wifiChanged) {
    pages_[currentIndex_]->render(tft);
    lastRenderedIndex_ = currentIndex_;
    lastRenderedWifi_ = wifiConnected;
    lastRenderMs_ = now;
  }
}

void PageManager::renderStatusScreen(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);

  // This screen has no page header of its own, so place the indicator by
  // hand at the same spot drawPageHeader() uses — it should never appear to
  // move between the status screen and a real page.
  widgets::drawWifiIcon(tft, tft.width() - theme::MARGIN - widgets::WIFI_ICON_HALF_WIDTH,
                         theme::HEADER_HEIGHT - 6, wifi_.isConnected());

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

  // Room here for the full wording, unlike the header's abbreviated tag.
  tft.setCursor(theme::MARGIN, 180);
  tft.print("Boot #" + String(diagnostics::bootCount()));
  tft.setCursor(theme::MARGIN, 205);
  tft.print(String("Last reset: ") + diagnostics::resetReasonLong());
  tft.setCursor(theme::MARGIN, 230);
  tft.print("Uptime: " + diagnostics::uptimeShort());
}
