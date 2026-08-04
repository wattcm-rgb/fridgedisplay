#include "FlightsPage.h"

#include <WiFi.h>
#include <time.h>

#include "Resilience.h"
#include "assets/logos/LogoTable.h"
#include "config/settings.h"
#include "net/HttpJson.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace {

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
  lastCheckAtMs_ = millis();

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

    JsonObject r = doc["route"].to<JsonObject>();
    r["found"] = route_.found;
    r["airlineName"] = route_.airlineName;
    r["originMunicipality"] = route_.originMunicipality;
    r["originIata"] = route_.originIata;
    r["destMunicipality"] = route_.destMunicipality;
    r["destIata"] = route_.destIata;

    JsonObject t = doc["type"].to<JsonObject>();
    t["found"] = type_.found;
    t["type"] = type_.type;
  }
  http_json::saveToCache(settings::FLIGHTS_CACHE_KEY, doc);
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

    JsonObject r = doc["route"];
    route_ = RouteInfo();
    route_.found = r["found"] | false;
    route_.airlineName = r["airlineName"] | "";
    route_.originMunicipality = r["originMunicipality"] | "";
    route_.originIata = r["originIata"] | "";
    route_.destMunicipality = r["destMunicipality"] | "";
    route_.destIata = r["destIata"] | "";

    JsonObject t = doc["type"];
    type_ = AircraftInfo();
    type_.found = t["found"] | false;
    type_.type = t["type"] | "";
  }
  // No scheduler_.noteSuccess() here — cached, not confirmed live. isStale()
  // should read true until a real fetch succeeds, same reasoning as bins.
}

bool FlightsPage::isStale() const { return scheduler_.isStale(millis()); }

void FlightsPage::render(TFT_eSPI &tft) {
  tft.fillScreen(theme::COLOR_BG);
  widgets::drawPageHeader(tft, "FLIGHTS");

  int top = theme::HEADER_HEIGHT;

  // Never had a successful fetch or cache load — distinct from "checked and
  // the sky is genuinely empty" below. Reachable now via manual swipe even
  // before the first fetch succeeds, so this has to say something useful
  // rather than leave the page blank or falsely claim "no contacts".
  if (!hasData_) {
    tft.setFreeFont(theme::FONT_FLIGHT_HERO);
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
    tft.setFreeFont(theme::FONT_FLIGHT_HERO);
    tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, top + 120);
    tft.print("NO CONTACTS");

    String clock = lastCheckClock();
    tft.setFreeFont(theme::FONT_FLIGHT_DIM);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, top + 160);
    tft.print(clock.length() ? ("Last check " + clock) : "Last check --:--");

    if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, top + 14);
    return;
  }

  int textX = theme::MARGIN + theme::LOGO_SIZE + theme::MARGIN;
  String icaoPrefix =
      aircraft_.callsign.length() >= 3 ? aircraft_.callsign.substring(0, 3) : aircraft_.callsign;
  logos::draw(tft, icaoPrefix, theme::MARGIN, top + theme::MARGIN);
  uint16_t accent = logos::accentColorFor(icaoPrefix);

  // Hero block: callsign / route / type, left-aligned with each other,
  // top-aligned with the logo.
  tft.setFreeFont(theme::FONT_FLIGHT_HERO);
  tft.setTextColor(theme::COLOR_TEXT, theme::COLOR_BG);

  int heroY = top + theme::MARGIN + 22;
  tft.setCursor(textX, heroY);
  tft.print(aircraft_.callsign.length() ? aircraft_.callsign : "UNKNOWN");
  heroY += 26;

  tft.setCursor(textX, heroY);
  if (route_.found && route_.originIata.length() && route_.destIata.length()) {
    tft.print(route_.originIata + "-" + route_.destIata);
  } else {
    tft.print("");  // route line omitted, per spec, when it doesn't resolve
  }
  heroY += 26;

  tft.setCursor(textX, heroY);
  if (type_.found && type_.type.length()) {
    tft.print(type_.type);
  }

  // A thin bar in the airline's own brand colour, spanning the full width —
  // separates the identity block above from the numbers below, and ties the
  // page to that specific airline even where the logo itself is a fallback.
  int dividerY = top + theme::MARGIN + theme::LOGO_SIZE + 14;
  tft.fillRect(0, dividerY, tft.width(), 3, accent);

  // Telemetry as two dense combined lines rather than four separate ones —
  // shrinks to a smaller monospace font if the actual numbers (a 5-digit
  // altitude, say) would otherwise run off the edge of the screen.
  int maxLineWidth = tft.width() - 2 * theme::MARGIN;
  int rowY = dividerY + 34;

  String line1 = "Alt:" + formatAltitude(aircraft_.hasBaroAltitude, aircraft_.baroAltitudeM) +
                 ",Spd:" + formatSpeed(aircraft_.hasVelocity, aircraft_.velocityMps);
  widgets::drawFittedText(tft, line1.c_str(), theme::MARGIN, rowY, maxLineWidth,
                           theme::FONT_FLIGHT_TELEMETRY, theme::FONT_FLIGHT_DIM, theme::COLOR_TEXT);
  rowY += 30;

  String trkStr = aircraft_.hasTrueTrack
                      ? String((int)lround(aircraft_.trueTrackDeg)) + "deg" +
                            cardinalFor(aircraft_.trueTrackDeg)
                      : String("--");
  String line2 =
      "Trk:" + trkStr + ",Vr:" + formatVerticalRate(aircraft_.hasVerticalRate, aircraft_.verticalRateMps);
  widgets::drawFittedText(tft, line2.c_str(), theme::MARGIN, rowY, maxLineWidth,
                           theme::FONT_FLIGHT_TELEMETRY, theme::FONT_FLIGHT_DIM, theme::COLOR_TEXT);

  // Municipality names, small and dimmed, at the bottom.
  if (route_.found && (route_.originMunicipality.length() || route_.destMunicipality.length())) {
    tft.setFreeFont(theme::FONT_FLIGHT_DIM);
    tft.setTextColor(theme::COLOR_TEXT_DIM, theme::COLOR_BG);
    tft.setCursor(theme::MARGIN, tft.height() - theme::MARGIN - 6);
    tft.print(route_.originMunicipality + " -> " + route_.destMunicipality);
  }

  if (isStale()) widgets::drawStaleDot(tft, tft.width() - 14, top + 14);
}
