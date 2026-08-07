#include "BinsPage.h"

#include <WiFi.h>
#include <time.h>

#include "Resilience.h"
#include "config/settings.h"
#include "net/HttpJson.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

BinsPage::BinsPage() : scheduler_(settings::BINS_FETCH_INTERVAL_MS) {}

void BinsPage::tick(bool /*isActiveOrNext*/) {
  unsigned long now = millis();

  // Before the very first live fetch, try the NVS cache once so something
  // renders even before WiFi comes up.
  if (!hasData_ && !cacheLoadAttempted_) {
    cacheLoadAttempted_ = true;
    loadFromCache();
  }

  // A parse that couldn't determine "today" is untrustworthy (see
  // clockPending_) — retry from the cached data, no network needed, every
  // few seconds until the clock is known. Far cheaper than waiting for the
  // next scheduled network fetch, up to 12h away. Keeps retrying even past
  // the point parseInto() falls back to a best guess (firstClockPendingMs_
  // stays set until a parse actually sees a known clock), so if NTP syncs
  // late this still self-corrects instead of being stuck on the guess
  // until the next fetch.
  if (hasData_ && firstClockPendingMs_ != 0 && now - lastReparseAttemptMs_ > 5000) {
    lastReparseAttemptMs_ = now;
    loadFromCache();
  }

  if (WiFi.status() != WL_CONNECTED) return;
  if (!scheduler_.dueNow(now)) return;
  doFetch();
}

void BinsPage::doFetch() {
  scheduler_.noteAttempt(millis());

  JsonDocument doc;
  http_json::FetchResult result =
      http_json::fetchJsonAndCache(settings::BINS_JSON_URL, settings::BINS_CACHE_KEY, doc);

  if (result != http_json::FetchResult::OK) {
    scheduler_.noteFailure();
    // Only a genuine network-level failure (can't reach GitHub at all)
    // counts toward the device-wide reboot threshold. An HTTP or parse
    // error means we reached the server — rebooting the whole device
    // wouldn't fix a malformed file, and shouldn't disrupt other pages.
    if (result == http_json::FetchResult::NETWORK_ERROR) {
      resilience::recordFailure("bins", http_json::toString(result));
    } else {
      resilience::recordRejection("bins", http_json::toString(result));
    }
    return;
  }

  scheduler_.noteSuccess(millis());
  resilience::recordSuccess();
  parseInto(doc);
  hasData_ = true;
  dirty_ = true;
}

void BinsPage::loadFromCache() {
  JsonDocument doc;
  if (!http_json::loadCached(settings::BINS_CACHE_KEY, doc)) return;
  parseInto(doc);
  hasData_ = true;
  dirty_ = true;
  // Deliberately do NOT call scheduler_.noteSuccess() here — this is cached
  // data, not a confirmed-live fetch, so isStale() should keep reporting
  // stale until a real fetch succeeds. That's the point of the stale dot.
}

void BinsPage::parseInto(JsonDocument &doc) {
  nextGroup_.clear();
  nextDate_ = "";
  scheduleOutOfDate_ = false;

  String today = todayIso();
  if (today.length() == 0) {
    if (firstClockPendingMs_ == 0) firstClockPendingMs_ = millis();
    bool waitedLongEnough = millis() - firstClockPendingMs_ > settings::CLOCK_SYNC_FALLBACK_MS;
    if (!waitedLongEnough) {
      // Can't tell past dates from future ones without knowing "today" —
      // the old behaviour here fell through and picked the earliest date
      // in the WHOLE file (i.e. the oldest, already-passed collection),
      // then that wrong result sat uncorrected until the next scheduled
      // fetch, up to 12h later. Bail out instead; tick() retries this from
      // the cached data every few seconds until the clock syncs (normally
      // seconds after WiFi connects), and render() shows a neutral state
      // meanwhile.
      clockPending_ = true;
      return;
    }
    // Waited several minutes and the clock still hasn't synced — it may
    // never (e.g. NTP genuinely blocked on this network). Fall through to
    // the pre-fix best-guess behaviour (skip the past-date filter, since
    // "today" is unknown) rather than staying stuck on "SYNCING CLOCK..."
    // forever — clockPending_ is cleared below so render() actually shows
    // it instead of the syncing message.
  } else {
    firstClockPendingMs_ = 0;  // clock's known again — reset for next time it's lost
  }
  clockPending_ = false;

  JsonObject colours = doc["colours"].as<JsonObject>();
  JsonArray collections = doc["collections"].as<JsonArray>();

  // Pass 1: find the earliest date that isn't in the past (skipped
  // entirely if "today" is unknown — see the fallback above). collections
  // is NOT sorted in the source file — it comes grouped by bin type — but
  // fixed-width ISO "YYYY-MM-DD" strings sort correctly with plain string
  // comparison, so no date parsing is needed just to find the minimum.
  String minDate;
  for (JsonObject c : collections) {
    const char *date = c["date"];
    if (!date) continue;
    if (today.length() > 0 && strcmp(date, today.c_str()) < 0) continue;
    if (minDate.length() == 0 || strcmp(date, minDate.c_str()) < 0) minDate = date;
  }

  if (minDate.length() == 0) {
    scheduleOutOfDate_ = true;
    return;
  }
  nextDate_ = minDate;

  // Pass 2: collect every bin sharing that date.
  for (JsonObject c : collections) {
    const char *date = c["date"];
    const char *bin = c["bin"];
    if (!date || !bin || minDate != date) continue;

    String hex = "#FFFFFF";  // unknown bin key -> white, per spec
    if (colours[bin].is<const char *>()) {
      hex = colours[bin].as<const char *>();
    }
    nextGroup_.push_back({String(bin), hex});
  }
}

bool BinsPage::isStale() const { return scheduler_.isStale(millis()); }

String BinsPage::todayIso() {
  struct tm t;
  if (!getLocalTime(&t, 100)) return "";  // clock not synced yet
  char buf[11];
  strftime(buf, sizeof(buf), "%Y-%m-%d", &t);
  return String(buf);
}

namespace {
time_t isoToEpoch(const String &iso) {
  struct tm t = {};
  int y = 0, m = 0, d = 0;
  sscanf(iso.c_str(), "%d-%d-%d", &y, &m, &d);
  t.tm_year = y - 1900;
  t.tm_mon = m - 1;
  t.tm_mday = d;
  t.tm_hour = 12;  // avoid DST-transition edge effects on the day math
  return mktime(&t);
}
}  // namespace

String BinsPage::dayWordFor(const String &isoDate) {
  String today = todayIso();
  if (today.length() == 0) return "";
  if (isoDate == today) return "TODAY";

  long diffDays = lround(difftime(isoToEpoch(isoDate), isoToEpoch(today)) / 86400.0);
  if (diffDays == 1) return "TOMORROW";

  // A bare weekday name ("Thursday") is ambiguous once it's more than a
  // week out — could be this Thursday or next. A countdown isn't.
  if (diffDays > 1) return "In " + String(diffDays) + " days";

  return "";  // shouldn't happen — parseInto() already discards past dates
}

String BinsPage::prettyDateFor(const String &isoDate) {
  time_t epoch = isoToEpoch(isoDate);
  struct tm tmv;
  localtime_r(&epoch, &tmv);
  char weekday[4], month[4], buf[24];
  strftime(weekday, sizeof(weekday), "%a", &tmv);
  strftime(month, sizeof(month), "%b", &tmv);
  snprintf(buf, sizeof(buf), "%s %d %s", weekday, tmv.tm_mday, month);
  return String(buf);
}

void BinsPage::render(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);
  widgets::drawPageHeader(tft, "BINS");

  // Never had a successful fetch or cache load — reachable now via manual
  // swipe even before the first fetch completes, so say something rather
  // than render bands/dates for an empty nextGroup_.
  if (!hasData_) {
    widgets::drawFittedCenteredText(tft, "NO DATA YET", tft.width() / 2,
                                     theme::HEADER_HEIGHT + 140, theme::FONT_DAY_WORD_SMALL,
                                     theme::FONT_DAY_WORD_SMALL, theme::COLOR_TEXT);
    return;
  }

  // Clock not synced yet (common for a few seconds right after boot) — the
  // data's fine, we just don't yet know which collection is "next". Say so
  // rather than show a guess; tick() re-derives this the moment the clock
  // is known, no network needed.
  if (clockPending_) {
    widgets::drawFittedCenteredText(tft, "SYNCING CLOCK...", tft.width() / 2,
                                     theme::HEADER_HEIGHT + 130, theme::FONT_DAY_WORD_SMALL,
                                     theme::FONT_DAY_WORD_SMALL, theme::COLOR_TEXT);

    // Diagnostic detail directly on-screen — this state has historically
    // needed a laptop on the serial monitor to debug, which isn't
    // practical once the device is somewhere like a fridge. WiFi status
    // and elapsed wait tell you immediately whether it's a connectivity
    // problem or genuinely just NTP being slow.
    String wifiLine = WiFi.status() == WL_CONNECTED ? "WiFi: connected" : "WiFi: NOT connected";
    unsigned long waitedS = firstClockPendingMs_ ? (millis() - firstClockPendingMs_) / 1000 : 0;
    String waitLine = "Waited " + String(waitedS) + "s (falls back at 300s)";

    tft.setFreeFont(theme::FONT_DATE);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    int w1 = tft.textWidth(wifiLine);
    tft.setCursor(tft.width() / 2 - w1 / 2, theme::HEADER_HEIGHT + 170);
    tft.print(wifiLine);
    int w2 = tft.textWidth(waitLine);
    tft.setCursor(tft.width() / 2 - w2 / 2, theme::HEADER_HEIGHT + 195);
    tft.print(waitLine);
    return;
  }

  if (scheduleOutOfDate_) {
    widgets::drawFittedCenteredText(tft, "SCHEDULE", tft.width() / 2, theme::HEADER_HEIGHT + 120,
                                     theme::FONT_DAY_WORD_LARGE, theme::FONT_DAY_WORD_SMALL,
                                     theme::COLOR_TEXT);
    widgets::drawFittedCenteredText(tft, "OUT OF DATE", tft.width() / 2, theme::HEADER_HEIGHT + 170,
                                     theme::FONT_DAY_WORD_SMALL, theme::FONT_DAY_WORD_SMALL,
                                     theme::COLOR_TEXT);
    if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, theme::HEADER_HEIGHT + 14);
    return;
  }

  // Colour block fills the space below the header up to the midline, split
  // into equal horizontal bands when more than one bin shares the date.
  int blockTop = theme::HEADER_HEIGHT;
  int blockHeight = (tft.height() - theme::HEADER_HEIGHT) / 2;
  int bandCount = max((int)nextGroup_.size(), 1);
  int bandHeight = blockHeight / bandCount;

  for (int i = 0; i < (int)nextGroup_.size(); i++) {
    const Entry &e = nextGroup_[i];
    uint16_t bg = theme::hexToRgb565(e.colourHex.c_str());
    uint16_t fg = theme::textColorFor(e.colourHex.c_str());
    int y = blockTop + i * bandHeight;
    tft.fillRect(0, y, tft.width(), bandHeight, bg);

    String label = widgets::capitalize(e.binKey);
    tft.setFreeFont(theme::FONT_BIN_LABEL);
    tft.setTextColor(fg, bg);
    int w = tft.textWidth(label);
    tft.setCursor(tft.width() / 2 - w / 2, y + bandHeight / 2 + 8);
    tft.print(label);
  }

  String dw = dayWordFor(nextDate_);
  if (dw.length() == 0) dw = "...";  // clock not synced yet
  widgets::drawFittedCenteredText(tft, dw.c_str(), tft.width() / 2, blockTop + blockHeight + 65,
                                   theme::FONT_DAY_WORD_LARGE, theme::FONT_DAY_WORD_SMALL,
                                   theme::COLOR_TEXT);

  String pretty = prettyDateFor(nextDate_);
  tft.setFreeFont(theme::FONT_DATE);
  tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
  int pw = tft.textWidth(pretty);
  tft.setCursor(tft.width() / 2 - pw / 2, blockTop + blockHeight + 105);
  tft.print(pretty);

  if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, theme::HEADER_HEIGHT + 14);
}
