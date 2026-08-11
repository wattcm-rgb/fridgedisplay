#include "AirplanesLiveClient.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_task_wdt.h>

#include "config/settings.h"

namespace {

// airplanes.live (like the dump1090/readsb ecosystem it's built on) reports
// altitude in feet, speed in knots, and vertical rate in feet/minute —
// unlike OpenSky's SI units. Converted to SI immediately on parse so
// AircraftState and everything downstream (FlightsPage) stays unit-agnostic.
constexpr double kFeetToMeters = 0.3048;
constexpr double kKnotsToMps = 0.514444;
constexpr double kFpmToMps = 0.00508;

bool getDouble(JsonObject obj, const char *key, double &out) {
  JsonVariant v = obj[key];
  if (v.isNull() || !v.is<double>()) return false;
  out = v.as<double>();
  return true;
}

}  // namespace

bool AirplanesLiveClient::fetchClosest(AircraftState &out) {
  out = AircraftState();

  if (WiFi.status() != WL_CONNECTED) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "WiFi not connected";
    return false;
  }

  String url = String(settings::AIRCRAFT_API_BASE_URL) + "/" + String(settings::HOME_LAT, 6) + "/" +
               String(settings::HOME_LON, 6) + "/" + String((int)settings::AIRCRAFT_RADIUS_NM);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);
  if (!http.begin(client, url)) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "http.begin() failed";
    return false;
  }

  int status = http.GET();
  // Same reasoning as http_json::fetchJson — this call is the first of up to
  // three chained blocking fetches in a single loop() iteration, and loop()
  // only pets the watchdog once per iteration.
  esp_task_wdt_reset();
  if (status != 200) {
    http.end();
    lastFailureWasNetworkLevel_ = (status <= 0);
    lastFailureDetail_ =
        "GET status " + String(status) + (status <= 0 ? " (" + HTTPClient::errorToString(status) + ")" : "");
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  esp_task_wdt_reset();  // the body read above is blocking too
  if (err) {
    lastFailureWasNetworkLevel_ = false;
    lastFailureDetail_ = String("JSON parse error: ") + err.c_str();
    return false;
  }

  JsonArray ac = doc["ac"];
  if (ac.isNull()) {
    return true;  // no aircraft nearby -- empty sky, not an error
  }

  // The API computes distance from the query point for us (nm) — no need
  // for our own great-circle calculation.
  double bestDistNm = 1e18;
  JsonObject best;
  for (JsonObject a : ac) {
    if (a["alt_baro"].is<const char *>()) continue;  // "ground" -- skip landed aircraft

    double dst;
    if (!getDouble(a, "dst", dst)) continue;
    if (dst < bestDistNm) {
      bestDistNm = dst;
      best = a;
    }
  }

  if (best.isNull()) return true;  // nothing airborne nearby

  out.valid = true;
  out.icao24 = best["hex"] | "";
  String cs = best["flight"] | "";
  cs.trim();
  out.callsign = cs;
  getDouble(best, "lat", out.latitude);
  getDouble(best, "lon", out.longitude);

  double v;
  if (getDouble(best, "alt_baro", v)) {
    out.hasBaroAltitude = true;
    out.baroAltitudeM = v * kFeetToMeters;
  }
  if (getDouble(best, "alt_geom", v)) {
    out.hasGeoAltitude = true;
    out.geoAltitudeM = v * kFeetToMeters;
  }
  if (getDouble(best, "gs", v)) {
    out.hasVelocity = true;
    out.velocityMps = v * kKnotsToMps;
  }
  if (getDouble(best, "track", v)) {
    out.hasTrueTrack = true;
    out.trueTrackDeg = v;
  }
  if (getDouble(best, "baro_rate", v)) {
    out.hasVerticalRate = true;
    out.verticalRateMps = v * kFpmToMps;
  }

  return true;
}
