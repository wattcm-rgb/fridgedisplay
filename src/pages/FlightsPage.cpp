#include "FlightsPage.h"

#include <WiFi.h>
#include <math.h>
#include <time.h>

#include "Resilience.h"
#include "assets/logos/LogoTable.h"
#include "config/settings.h"
#include "net/HttpJson.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace {

double greatCircleKm(double lat1, double lon1, double lat2, double lon2) {
  constexpr double R = 6371.0;
  double dLat = radians(lat2 - lat1);
  double dLon = radians(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) * sin(dLon / 2) * sin(dLon / 2);
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}

// Shortens text with a trailing "..." until it fits maxWidth at the
// current font — manufacturer + type strings vary a lot in length
// ("Boeing 737-800" vs a longer name) and this is simpler than a second
// fallback font size, which doesn't exist in the "Free" sans set below 9pt.
String truncateToFit(TFT_eSPI &tft, String text, int maxWidth) {
  if (tft.textWidth(text) <= maxWidth) return text;
  while (text.length() > 1 && tft.textWidth(text + "...") > maxWidth) {
    text.remove(text.length() - 1);
  }
  return text + "...";
}

// --- Unit conversion. OpenSky gives SI; convert only at render time. -----
double metersToFeet(double m) { return m * 3.28084; }
double mpsToMph(double mps) { return mps * 2.23694; }
double mpsToKnots(double mps) { return mps * 1.94384; }
double mpsToKmh(double mps) { return mps * 3.6; }
double mpsToFtPerS(double mps) { return mps * 3.28084; }
double mpsToFpm(double mps) { return mps * 196.850; }

const char *cardinalFor(double deg) {
  static const char *points[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int idx = (int)((deg + 22.5) / 45.0) % 8;
  if (idx < 0) idx += 8;
  return points[idx];
}

String formatAltitude(bool has, double meters) {
  if (!has) return "--";
  char buf[16];
  if (settings::UNITS_ALT == settings::AltUnit::FEET) {
    snprintf(buf, sizeof(buf), "%ldft", lround(metersToFeet(meters)));
  } else {
    snprintf(buf, sizeof(buf), "%ldm", lround(meters));
  }
  return String(buf);
}

String formatSpeed(bool has, double mps) {
  if (!has) return "--";
  char buf[16];
  switch (settings::UNITS_SPD) {
    case settings::SpdUnit::KNOTS:
      snprintf(buf, sizeof(buf), "%ldkn", lround(mpsToKnots(mps)));
      break;
    case settings::SpdUnit::KMH:
      snprintf(buf, sizeof(buf), "%ldkmh", lround(mpsToKmh(mps)));
      break;
    case settings::SpdUnit::MPH:
    default:
      snprintf(buf, sizeof(buf), "%ldmph", lround(mpsToMph(mps)));
      break;
  }
  return String(buf);
}

String formatVerticalRate(bool has, double mps) {
  if (!has) return "0ft/s";  // spec: explicit sign, "0ft/s" level
  double value;
  const char *unit;
  switch (settings::UNITS_VR) {
    case settings::VrUnit::FPM:
      value = mpsToFpm(mps);
      unit = "fpm";
      break;
    case settings::VrUnit::MPS:
      value = mps;
      unit = "m/s";
      break;
    case settings::VrUnit::FEET_PER_S:
    default:
      value = mpsToFtPerS(mps);
      unit = "ft/s";
      break;
  }
  long rounded = lround(value);
  char buf[16];
  snprintf(buf, sizeof(buf), "%s%ld%s", rounded > 0 ? "+" : (rounded < 0 ? "" : ""), rounded, unit);
  return String(buf);
}

String lastCheckClock() {
  struct tm t;
  if (!getLocalTime(&t, 100)) return "";
  char buf[8];
  strftime(buf, sizeof(buf), "%H:%M", &t);
  return String(buf);
}

// FNV-1a, purely to answer "are these bytes the same as the ones already in
// NVS?" without keeping a second copy of the payload in RAM.
uint32_t hashOf(const String &s) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < s.length(); i++) {
    h ^= (uint8_t)s[i];
    h *= 16777619u;
  }
  return h;
}

}  // namespace

FlightsPage::FlightsPage() : scheduler_(settings::FLIGHTS_FETCH_INTERVAL_MS) {}

void FlightsPage::tick(bool isActiveOrNext) {
  unsigned long now = millis();

  if (!hasData_ && !cacheLoadAttempted_) {
    cacheLoadAttempted_ = true;
    loadFromCache();
  }

  // Only fetch flights while this page is the active or next-up one in
  // rotation, per spec — no point burning OpenSky/adsbdb requests for a
  // page nobody's about to look at.
  if (!isActiveOrNext) return;
  if (WiFi.status() != WL_CONNECTED) return;
  if (!scheduler_.dueNow(now)) return;

  doFetch();
}

void FlightsPage::doFetch() {
  scheduler_.noteAttempt(millis());

  AircraftState state;
  if (!aircraftClient_.fetchClosest(state)) {
    scheduler_.noteFailure();
    // Only count toward the device-wide reboot threshold if the API was
    // genuinely unreachable — a rejection is never fixed by rebooting, and
    // shouldn't take bins down with it.
    if (aircraftClient_.lastFailureWasNetworkLevel()) {
      resilience::recordFailure("flights", "airplanes.live unreachable — " + aircraftClient_.lastFailureDetail());
    } else {
      resilience::recordRejection("flights", "airplanes.live rejected — " + aircraftClient_.lastFailureDetail());
    }
    return;
  }

  scheduler_.noteSuccess(millis());
  resilience::recordSuccess();
  hasData_ = true;
  dirty_ = true;
  lastCheckClockText_ = lastCheckClock();  // "" if the clock isn't synced yet

  if (!state.valid) {
    emptySky_ = true;
    aircraft_ = AircraftState();
    route_ = RouteInfo();
    type_ = AircraftInfo();
    saveToCache();
    return;
  }

  // Enrich only the selected aircraft (steps 2/3 in the spec) — never the
  // whole bounding-box list.
  emptySky_ = false;
  aircraft_ = state;
  route_ = state.callsign.length() ? adsbdb_.routeForCallsign(state.callsign) : RouteInfo();
  type_ = adsbdb_.aircraftForIcao24(state.icao24);
  saveToCache();
}

void FlightsPage::saveToCache() {
  JsonDocument doc;
  doc["emptySky"] = emptySky_;
  if (!emptySky_) {
    JsonObject a = doc["aircraft"].to<JsonObject>();
    a["icao24"] = aircraft_.icao24;
    a["callsign"] = aircraft_.callsign;
    a["hasBaroAltitude"] = aircraft_.hasBaroAltitude;
    a["baroAltitudeM"] = aircraft_.baroAltitudeM;
    a["hasVelocity"] = aircraft_.hasVelocity;
    a["velocityMps"] = aircraft_.velocityMps;
    a["hasTrueTrack"] = aircraft_.hasTrueTrack;
    a["trueTrackDeg"] = aircraft_.trueTrackDeg;
    a["hasVerticalRate"] = aircraft_.hasVerticalRate;
    a["verticalRateMps"] = aircraft_.verticalRateMps;
    a["latitude"] = aircraft_.latitude;
    a["longitude"] = aircraft_.longitude;

    JsonObject r = doc["route"].to<JsonObject>();
    r["found"] = route_.found;
    r["airlineName"] = route_.airlineName;
    r["originMunicipality"] = route_.originMunicipality;
    r["originIata"] = route_.originIata;
    r["originLat"] = route_.originLat;
    r["originLon"] = route_.originLon;
    r["destMunicipality"] = route_.destMunicipality;
    r["destIata"] = route_.destIata;
    r["destLat"] = route_.destLat;
    r["destLon"] = route_.destLon;

    JsonObject t = doc["type"].to<JsonObject>();
    t["found"] = type_.found;
    t["type"] = type_.type;
    t["manufacturer"] = type_.manufacturer;
  }
  // NVS is flash, and this used to be written on every successful fetch —
  // every 45 seconds, ~1900 times a day, into the 20KB NVS partition that
  // also holds the WiFi stack's own PHY-calibration data and whose writes
  // are already intermittently failing (see the README's "NVS partition
  // size" note). Each erase/write also briefly suspends the flash cache,
  // which the WiFi task shouldn't be paying for on a 45-second timer.
  //
  // Two guards, in order. Skipping an unchanged payload is the one that
  // matters most: an empty sky serialises to the same bytes every time, so
  // overnight — exactly when nobody is looking and the device most needs to
  // be left alone — this stops writing altogether. The interval floor then
  // bounds the busy daytime case. The cache only exists so something renders
  // after a reboot with no network, and a position ten minutes old serves
  // that just as well as one 45 seconds old.
  String serialized;
  serializeJson(doc, serialized);
  uint32_t hash = hashOf(serialized);
  unsigned long now = millis();

  if (everWroteCache_ && hash == lastCachedHash_) return;
  if (everWroteCache_ && now - lastCacheWriteMs_ < settings::FLIGHTS_CACHE_MIN_WRITE_INTERVAL_MS) {
    return;
  }

  http_json::saveToCache(settings::FLIGHTS_CACHE_KEY, serialized);
  lastCachedHash_ = hash;
  lastCacheWriteMs_ = now;
  everWroteCache_ = true;
}

void FlightsPage::loadFromCache() {
  JsonDocument doc;
  if (!http_json::loadCached(settings::FLIGHTS_CACHE_KEY, doc)) return;

  hasData_ = true;
  dirty_ = true;
  emptySky_ = doc["emptySky"] | true;

  if (!emptySky_) {
    JsonObject a = doc["aircraft"];
    aircraft_ = AircraftState();
    aircraft_.valid = true;
    aircraft_.icao24 = a["icao24"] | "";
    aircraft_.callsign = a["callsign"] | "";
    aircraft_.hasBaroAltitude = a["hasBaroAltitude"] | false;
    aircraft_.baroAltitudeM = a["baroAltitudeM"] | 0.0;
    aircraft_.hasVelocity = a["hasVelocity"] | false;
    aircraft_.velocityMps = a["velocityMps"] | 0.0;
    aircraft_.hasTrueTrack = a["hasTrueTrack"] | false;
    aircraft_.trueTrackDeg = a["trueTrackDeg"] | 0.0;
    aircraft_.hasVerticalRate = a["hasVerticalRate"] | false;
    aircraft_.verticalRateMps = a["verticalRateMps"] | 0.0;
    aircraft_.latitude = a["latitude"] | 0.0;
    aircraft_.longitude = a["longitude"] | 0.0;

    JsonObject r = doc["route"];
    route_ = RouteInfo();
    route_.found = r["found"] | false;
    route_.airlineName = r["airlineName"] | "";
    route_.originMunicipality = r["originMunicipality"] | "";
    route_.originIata = r["originIata"] | "";
    route_.originLat = r["originLat"] | 0.0;
    route_.originLon = r["originLon"] | 0.0;
    route_.destMunicipality = r["destMunicipality"] | "";
    route_.destIata = r["destIata"] | "";
    route_.destLat = r["destLat"] | 0.0;
    route_.destLon = r["destLon"] | 0.0;

    JsonObject t = doc["type"];
    type_ = AircraftInfo();
    type_.found = t["found"] | false;
    type_.type = t["type"] | "";
    type_.manufacturer = t["manufacturer"] | "";
  }
  // No scheduler_.noteSuccess() here — cached, not confirmed live. isStale()
  // should read true until a real fetch succeeds, same reasoning as bins.
}

bool FlightsPage::isStale() const { return scheduler_.isStale(millis()); }

namespace {
// Small logo used throughout this denser layout — 64x64 source, scaled down.
constexpr int kSmallLogo = 40;
constexpr int kRowHeight = 20;  // 9pt label rows — generous vs the font's actual height
}  // namespace

void FlightsPage::render(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);
  widgets::drawPageHeader(tft, "FLIGHTS");

  int top = theme::HEADER_HEIGHT;

  // Never had a successful fetch or cache load — distinct from "checked and
  // the sky is genuinely empty" below. Reachable now via manual swipe even
  // before the first fetch succeeds, so this has to say something useful
  // rather than leave the page blank or falsely claim "no contacts".
  if (!hasData_) {
    tft.setFreeFont(theme::FONT_FLIGHT_BIG);
    tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, top + 120);
    tft.print("NO DATA YET");

    tft.setFreeFont(theme::FONT_FLIGHT_DIM);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    String err = resilience::lastErrorSummary();
    tft.setCursor(theme::MARGIN, top + 160);
    tft.print(err.length() ? err : "Waiting for first fetch...");
    return;
  }

  if (emptySky_) {
    tft.setFreeFont(theme::FONT_FLIGHT_BIG);
    tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, top + 120);
    tft.print("NO CONTACTS");

    // Captured at the last successful fetch, NOT read from the clock here.
    // This used to call lastCheckClock() at render time, which returns the
    // *current* time — so a page that hadn't managed a successful fetch in
    // hours still showed a freshly-ticking "Last check", actively hiding the
    // staleness the amber dot beside it was trying to report. Empty means no
    // successful live fetch this boot (cache-only), which "--:--" says
    // honestly.
    tft.setFreeFont(theme::FONT_FLIGHT_DIM);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, top + 160);
    tft.print(lastCheckClockText_.length() ? ("Last check " + lastCheckClockText_)
                                            : "Last check --:--");

    if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, top + 14);
    return;
  }

  String icaoPrefix =
      aircraft_.callsign.length() >= 3 ? aircraft_.callsign.substring(0, 3) : aircraft_.callsign;
  uint16_t accent = logos::accentColorFor(icaoPrefix);
  int maxWidth = tft.width() - 2 * theme::MARGIN;

  // --- Identity row: logo + airline name --------------------------------
  int logoY = top + 8;
  logos::draw(tft, icaoPrefix, theme::MARGIN, logoY, kSmallLogo);

  int nameX = theme::MARGIN + kSmallLogo + theme::MARGIN;
  tft.setFreeFont(theme::FONT_FLIGHT_NAME);
  tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
  String airlineName = route_.airlineName.length() ? route_.airlineName : icaoPrefix;
  tft.setCursor(nameX, logoY + kSmallLogo / 2 + 7);
  tft.print(truncateToFit(tft, airlineName, tft.width() - nameX - theme::MARGIN));

  int y = logoY + kSmallLogo + 10;
  tft.fillRect(0, y, tft.width(), 3, accent);
  y += 3 + 12;

  // --- Route block: only when adsbdb actually resolved the callsign -----
  if (type_.found || route_.found) {
    String aircraftLine = "Aircraft: ";
    if (type_.manufacturer.length() && type_.type.length()) {
      aircraftLine += type_.manufacturer + " " + type_.type;
    } else if (type_.type.length()) {
      aircraftLine += type_.type;
    } else {
      aircraftLine += "--";
    }
    tft.setFreeFont(theme::FONT_FLIGHT_LABEL);
    tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, y + 15);
    tft.print(truncateToFit(tft, aircraftLine, maxWidth));
    y += kRowHeight;

    if (route_.found) {
      tft.setCursor(theme::MARGIN, y + 15);
      tft.print(truncateToFit(tft, "Origin: " + route_.originMunicipality, maxWidth));
      y += kRowHeight;

      tft.setCursor(theme::MARGIN, y + 15);
      tft.print(truncateToFit(tft, "Dest: " + route_.destMunicipality, maxWidth));
      y += kRowHeight;
    }
    y += 2;  // gap before the next block
  }

  // --- Telemetry block: always available (it's straight off the ADS-B
  // position report, no lookup needed) ------------------------------------
  tft.setFreeFont(theme::FONT_FLIGHT_LABEL);
  tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);

  tft.setCursor(theme::MARGIN, y + 15);
  tft.print("Callsign: " + (aircraft_.callsign.length() ? aircraft_.callsign : String("UNKNOWN")));
  y += kRowHeight;

  tft.setCursor(theme::MARGIN, y + 15);
  tft.print("Altitude: " + formatAltitude(aircraft_.hasBaroAltitude, aircraft_.baroAltitudeM));
  y += kRowHeight;

  tft.setCursor(theme::MARGIN, y + 15);
  tft.print("Speed: " + formatSpeed(aircraft_.hasVelocity, aircraft_.velocityMps));
  y += kRowHeight;

  tft.setCursor(theme::MARGIN, y + 15);
  if (aircraft_.hasTrueTrack) {
    tft.print("Track: " + String((int)lround(aircraft_.trueTrackDeg)) + "deg " +
              cardinalFor(aircraft_.trueTrackDeg));
  } else {
    tft.print("Track: --");
  }
  y += kRowHeight;

  tft.setCursor(theme::MARGIN, y + 15);
  tft.print("VR: " + formatVerticalRate(aircraft_.hasVerticalRate, aircraft_.verticalRateMps));
  y += kRowHeight;

  // --- Flight progress: geometric position along the great-circle route,
  // NOT elapsed-vs-scheduled time -- no free data source gives scheduled
  // flight times, but adsbdb's airport coordinates let this be computed
  // directly from where the aircraft actually is right now, which is
  // arguably more honest than a schedule-based estimate would be anyway.
  bool haveRouteCoords = route_.found && (route_.originLat != 0 || route_.originLon != 0) &&
                         (route_.destLat != 0 || route_.destLon != 0);
  if (haveRouteCoords) {
    y += 4;
    tft.fillRect(0, y, tft.width(), 3, accent);
    y += 3 + 10;

    double totalKm = greatCircleKm(route_.originLat, route_.originLon, route_.destLat, route_.destLon);
    double flownKm = greatCircleKm(route_.originLat, route_.originLon, aircraft_.latitude, aircraft_.longitude);
    double fraction = totalKm > 0 ? flownKm / totalKm : 0.5;
    if (fraction < 0) fraction = 0;
    if (fraction > 1) fraction = 1;

    tft.setFreeFont(theme::FONT_FLIGHT_DIM);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    String origCode = route_.originIata.length() ? route_.originIata : "---";
    String destCode = route_.destIata.length() ? route_.destIata : "---";
    int origW = tft.textWidth(origCode);
    int destW = tft.textWidth(destCode);

    int barY = y + 5;
    int barX1 = theme::MARGIN + origW + 8;
    int barX2 = tft.width() - theme::MARGIN - destW - 8;
    tft.setCursor(theme::MARGIN, barY + 5);
    tft.print(origCode);
    tft.setCursor(tft.width() - theme::MARGIN - destW, barY + 5);
    tft.print(destCode);

    if (barX2 > barX1) {
      tft.drawFastHLine(barX1, barY, barX2 - barX1, theme::COLOR_TEXT_DIM);
      int dotX = barX1 + (int)((barX2 - barX1) * fraction);
      tft.fillCircle(dotX, barY, 5, accent);
      tft.drawCircle(dotX, barY, 5, theme::COLOR_TEXT);
    }
    y += 20;

    String caption = String((int)(fraction * 100)) + "% of route flown";
    tft.setCursor(theme::MARGIN, y + 12);
    tft.print(caption);
  }

  if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, top + 14);
}
