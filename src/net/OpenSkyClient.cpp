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

// A single attempt: connect, GET, parse. Returns the HTTP status (or a
// negative HTTPClient error code) and, on 200, deserializes into doc.
int getStatesAttempt(const String &url, const String &bearerToken, JsonDocument &doc) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);
  if (!http.begin(client, url)) return -1;
  http.addHeader("Authorization", "Bearer " + bearerToken);

  int status = http.GET();
  if (status == 200) {
    DeserializationError err = deserializeJson(doc, http.getStream());
    http.end();
    return err ? -2 : 200;
  }
  http.end();
  return status;
}

// opensky-network.org's main domain has intermittently failed at the "send
// header" stage right after a successful connect — a known flaky pattern
// with ESP32's TLS stack against some CDN-fronted hosts, not something a
// single dropped connection should be treated as a hard failure for. One
// immediate retry with a fresh connection clears it in most cases; if it
// still fails, that's a genuine failure and gets reported as such.
int getStatesOnce(const String &url, const String &bearerToken, JsonDocument &doc) {
  if (WiFi.status() != WL_CONNECTED) return -1;
  int status = getStatesAttempt(url, bearerToken, doc);
  if (status <= 0) status = getStatesAttempt(url, bearerToken, doc);
  return status;
}

}  // namespace

OpenSkyClient::OpenSkyClient(const char *clientId, const char *clientSecret)
    : clientId_(clientId), clientSecret_(clientSecret) {}

bool OpenSkyClient::requestToken() {
  if (WiFi.status() != WL_CONNECTED) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "token: WiFi not connected";
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(settings::HTTP_TIMEOUT_MS);
  http.setTimeout(settings::HTTP_TIMEOUT_MS);
  if (!http.begin(client, settings::OPENSKY_TOKEN_URL)) {
    lastFailureWasNetworkLevel_ = true;
    lastFailureDetail_ = "token: http.begin() failed";
    return false;
  }
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String body = "grant_type=client_credentials&client_id=" + clientId_ +
                "&client_secret=" + clientSecret_;
  int status = http.POST(body);
  if (status != 200) {
    http.end();
    // status <= 0 means we never got a response at all (connect/DNS/TLS
    // failure). A positive status means the auth server responded and
    // rejected us — almost always a wrong client_id/client_secret.
    lastFailureWasNetworkLevel_ = (status <= 0);
    lastFailureDetail_ = "token: POST status " + String(status) +
                         (status <= 0 ? " (" + HTTPClient::errorToString(status) + ")" : "");
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    lastFailureWasNetworkLevel_ = false;  // got a response, just couldn't parse it
    lastFailureDetail_ = String("token: JSON parse error: ") + err.c_str();
    return false;
  }

  const char *tok = doc["access_token"];
  long expiresIn = doc["expires_in"] | 1800L;
  if (!tok) {
    lastFailureWasNetworkLevel_ = false;  // valid JSON, just not shaped as expected
    lastFailureDetail_ = "token: response had no access_token field";
    return false;
  }

  token_ = tok;
  // Refresh a little early rather than racing the actual expiry.
  long refreshInSeconds = expiresIn > 60 ? expiresIn - 60 : expiresIn;
  tokenExpiresAt_ = millis() + (unsigned long)refreshInSeconds * 1000UL;
  return true;
}

bool OpenSkyClient::ensureToken() {
  if (token_.length() > 0 && millis() < tokenExpiresAt_) return true;
  return requestToken();
}

bool OpenSkyClient::fetchClosest(AircraftState &out) {
  out = AircraftState();
  if (!ensureToken()) return false;

  String url = String(settings::OPENSKY_STATES_URL) + "?lamin=" + String(settings::BOX_LAMIN, 6) +
               "&lomin=" + String(settings::BOX_LOMIN, 6) +
               "&lamax=" + String(settings::BOX_LAMAX, 6) +
               "&lomax=" + String(settings::BOX_LOMAX, 6);

  JsonDocument doc;
  int status = getStatesOnce(url, token_, doc);

  if (status == 401) {
    // Token expired/rejected early — force a refresh and retry once.
    token_ = "";
    if (!ensureToken()) return false;
    status = getStatesOnce(url, token_, doc);
  }

  if (status != 200) {
    lastFailureWasNetworkLevel_ = (status <= 0);  // includes 429 — a reachable-but-rejected response
    lastFailureDetail_ = "states: GET status " + String(status) +
                         (status <= 0 ? " (" + HTTPClient::errorToString(status) + ")" : "") +
                         ", free heap " + String(ESP.getFreeHeap());
    return false;  // generic backoff (FetchScheduler) handles retry pacing either way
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
