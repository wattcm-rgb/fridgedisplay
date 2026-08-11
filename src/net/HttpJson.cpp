#include "HttpJson.h"

#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_task_wdt.h>
#include <time.h>
#include <sys/time.h>

#include "config/settings.h"

namespace http_json {

namespace {
// NVS namespace for cached payloads. Preferences namespace names are capped
// at 15 chars.
constexpr const char *CACHE_NAMESPACE = "fridge_cache";

bool isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

// Days from 1970-01-01 to the first of each month in a non-leap year.
constexpr int kCumulativeDays[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};

time_t toEpoch(int year, int monthIndex, int day, int hour, int minute, int second) {
  long days = 0;
  for (int y = 1970; y < year; y++) days += isLeapYear(y) ? 366 : 365;
  days += kCumulativeDays[monthIndex];
  if (monthIndex > 1 && isLeapYear(year)) days += 1;
  days += day - 1;
  return (time_t)days * 86400L + hour * 3600L + minute * 60L + second;
}

// Parses an HTTP "Date" response header, e.g. "Wed, 21 Oct 2015 07:28:00
// GMT" (RFC 7231 IMF-fixdate — what every server, including GitHub's raw
// content host, actually sends). Returns 0 on any parse failure.
time_t parseHttpDate(const String &s) {
  char wkday[4] = {0}, mon[4] = {0};
  int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
  if (sscanf(s.c_str(), "%3s, %d %3s %d %d:%d:%d", wkday, &day, mon, &year, &hh, &mm, &ss) != 7) {
    return 0;
  }
  static const char *kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int monthIndex = -1;
  for (int i = 0; i < 12; i++) {
    if (strcmp(mon, kMonths[i]) == 0) {
      monthIndex = i;
      break;
    }
  }
  if (monthIndex < 0) return 0;
  return toEpoch(year, monthIndex, day, hh, mm, ss);
}

// Sets the system clock from a trustworthy HTTPS response's Date header —
// independent of NTP entirely. Added after a real-world case where NTP
// (UDP/123) apparently didn't get through on a particular network while
// HTTPS (TCP/443) worked fine the whole time: the flights page kept
// fetching live data successfully while bins sat stuck waiting on a clock
// that was never going to sync. Only acts if the clock doesn't already look
// synced, so it never fights with a working NTP client.
void setClockFromHttpDateIfNeeded(const String &dateHeader) {
  if (dateHeader.length() == 0) return;
  struct tm t;
  if (getLocalTime(&t, 5)) return;  // clock already synced (e.g. via NTP)

  time_t epoch = parseHttpDate(dateHeader);
  if (epoch <= 0) return;

  struct timeval tv = {epoch, 0};
  settimeofday(&tv, nullptr);
  setenv("TZ", settings::TZ_EUROPE_LONDON, 1);
  tzset();
  Serial.println("HttpJson: clock set from HTTP Date header (NTP fallback)");
}
}  // namespace

FetchResult fetchJson(const char *url, JsonDocument &doc, const char *bearerToken,
                       int *httpStatusOut) {
  if (WiFi.status() != WL_CONNECTED) return FetchResult::NETWORK_ERROR;

  WiFiClientSecure client;
  // No certificate validation: bundling/updating root CAs for three
  // different hosts is a lot of ongoing maintenance for a fridge display.
  // Traffic is still encrypted, just not pinned. Acceptable tradeoff here;
  // revisit with a CA bundle if that ever matters for this project.
  client.setInsecure();

  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);

  if (!http.begin(client, url)) return FetchResult::NETWORK_ERROR;
  if (bearerToken) {
    http.addHeader("Authorization", String("Bearer ") + bearerToken);
  }
  static const char *kDateHeader[] = {"Date"};
  http.collectHeaders(kDateHeader, 1);

  int status = http.GET();
  // loop() pets the hardware watchdog exactly once per iteration, but a
  // single iteration can chain several of these calls — bins' fetch, then
  // flights' position query plus its two adsbdb lookups — each of which can
  // block for its full connect timeout *and* its full read timeout. That
  // adds up well past WATCHDOG_TIMEOUT_S (30s), so a merely slow network
  // could panic-reboot the device rather than just failing the fetch. Pet
  // the watchdog around every blocking call so only a genuinely wedged one
  // can trip it, which is what the watchdog is actually for.
  esp_task_wdt_reset();
  if (httpStatusOut) *httpStatusOut = status;

  if (status <= 0) {
    http.end();
    return FetchResult::NETWORK_ERROR;
  }
  if (status < 200 || status >= 300) {
    http.end();
    return FetchResult::HTTP_ERROR;
  }

  setClockFromHttpDateIfNeeded(http.header("Date"));

  // Streams straight from the socket into the JsonDocument — the response
  // body is never held as a whole String here.
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  esp_task_wdt_reset();  // the body read above is blocking too — see GET() above
  return err ? FetchResult::PARSE_ERROR : FetchResult::OK;
}

FetchResult fetchJsonAndCache(const char *url, const char *cacheKey, JsonDocument &doc,
                               const char *bearerToken) {
  FetchResult result = fetchJson(url, doc, bearerToken);
  if (result == FetchResult::OK) saveToCache(cacheKey, doc);
  return result;
}

void saveToCache(const char *cacheKey, const String &serialized) {
  Preferences prefs;
  if (prefs.begin(CACHE_NAMESPACE, false)) {
    prefs.putString(cacheKey, serialized);
    prefs.end();
  }
}

void saveToCache(const char *cacheKey, JsonDocument &doc) {
  String serialized;
  serializeJson(doc, serialized);
  saveToCache(cacheKey, serialized);
}

bool loadCached(const char *cacheKey, JsonDocument &doc) {
  Preferences prefs;
  if (!prefs.begin(CACHE_NAMESPACE, true)) return false;
  String raw = prefs.getString(cacheKey, "");
  prefs.end();
  if (raw.length() == 0) return false;
  return deserializeJson(doc, raw) == DeserializationError::Ok;
}

const char *toString(FetchResult result) {
  switch (result) {
    case FetchResult::OK: return "ok";
    case FetchResult::NETWORK_ERROR: return "network error";
    case FetchResult::HTTP_ERROR: return "HTTP error";
    case FetchResult::PARSE_ERROR: return "parse error";
  }
  return "unknown";
}

}  // namespace http_json
