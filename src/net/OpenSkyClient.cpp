#include "OpenSkyClient.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <math.h>

#include "config/settings.h"

namespace {

bool getDouble(JsonArray row, size_t idx, double &out) {
  if (idx >= row.size() || row[idx].isNull()) return false;
  out = row[idx].as<double>();
  return true;
}

double greatCircleKm(double lat1, double lon1, double lat2, double lon2) {
  constexpr double R = 6371.0;
  double dLat = radians(lat2 - lat1);
  double dLon = radians(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) * sin(dLon / 2) * sin(dLon / 2);
  double c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}

}  // namespace

OpenSkyClient::OpenSkyClient(const char *relayBaseUrl, const char *relayKey)
    : relayBaseUrl_(relayBaseUrl), relayKey_(relayKey) {}

bool OpenSkyClient::fetchClosest(AircraftState &out) {
  out = AircraftState();

  if (WiFi.status() != WL_CONNECTED) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "relay: WiFi not connected";
    return false;
  }

  String url = relayBaseUrl_ + "/states?lamin=" + String(settings::BOX_LAMIN, 6) +
               "&lomin=" + String(settings::BOX_LOMIN, 6) +
               "&lamax=" + String(settings::BOX_LAMAX, 6) +
               "&lomax=" + String(settings::BOX_LOMAX, 6);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);
  if (!http.begin(client, url)) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "relay: http.begin() failed";
    return false;
  }
  http.addHeader("X-Relay-Key", relayKey_);

  int status = http.GET();
  if (status != 200) {
    http.end();
    lastFailureWasNetworkLevel_ = (status <= 0);
    lastFailureDetail_ =
        "relay: GET status " + String(status) + (status <= 0 ? " (" + HTTPClient::errorToString(status) + ")" : "");
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    lastFailureWasNetworkLevel_ = false;
    lastFailureDetail_ = String("relay: JSON parse error: ") + err.c_str();
    return false;
  }

  JsonVariant states = doc["states"];
  if (!states.is<JsonArray>()) {
    return true;  // "states": null -> empty sky, not an error
  }

  double bestDistKm = 1e18;
  JsonArray best;
  for (JsonArray row : states.as<JsonArray>()) {
    bool onGround = row.size() > 8 && !row[8].isNull() && row[8].as<bool>();
    if (onGround) continue;

    double lon, lat;
    if (!getDouble(row, 5, lon) || !getDouble(row, 6, lat)) continue;

    double d = greatCircleKm(settings::HOME_LAT, settings::HOME_LON, lat, lon);
    if (d < bestDistKm) {
      bestDistKm = d;
      best = row;
    }
  }

  if (best.isNull()) return true;  // nothing airborne in the box

  out.valid = true;
  out.icao24 = best[0].as<const char *>();
  String cs = best[1].as<const char *>();
  cs.trim();
  out.callsign = cs;
  getDouble(best, 5, out.longitude);
  getDouble(best, 6, out.latitude);
  out.hasBaroAltitude = getDouble(best, 7, out.baroAltitudeM);
  out.hasVelocity = getDouble(best, 9, out.velocityMps);
  out.hasTrueTrack = getDouble(best, 10, out.trueTrackDeg);
  out.hasVerticalRate = getDouble(best, 11, out.verticalRateMps);
  out.hasGeoAltitude = getDouble(best, 13, out.geoAltitudeM);

  return true;
}
