// OpenSky states/all client: OAuth2 client-credentials token management
// (cached, refreshed on expiry or 401) plus picking the aircraft closest to
// home from the bounding-box response.
#pragma once

#include <Arduino.h>

struct AircraftState {
  bool valid = false;  // false with no error = empty sky, not a failure
  String icao24;
  String callsign;  // trimmed, space-padding removed
  double latitude = 0;
  double longitude = 0;

  bool hasBaroAltitude = false;
  double baroAltitudeM = 0;
  bool hasVelocity = false;
  double velocityMps = 0;
  bool hasTrueTrack = false;
  double trueTrackDeg = 0;
  bool hasVerticalRate = false;
  double verticalRateMps = 0;
  bool hasGeoAltitude = false;
  double geoAltitudeM = 0;
};

class OpenSkyClient {
 public:
  OpenSkyClient(const char *clientId, const char *clientSecret);

  // Fetches states in the configured bounding box and picks the closest
  // aircraft to home by great-circle distance. Returns true on a successful
  // call even if nothing is airborne (out.valid == false — a clear sky).
  // Returns false only on auth/network/parse failure.
  bool fetchClosest(AircraftState &out);

  // Valid after fetchClosest() returns false. True if the failure means we
  // never got a response at all (no WiFi, connect/DNS failure) — false if
  // we reached the server and it gave a definitive rejection (bad
  // credentials, 429, malformed body). Callers use this to decide whether
  // the failure should count toward a device-wide reboot: only the former
  // plausibly gets fixed by one.
  bool lastFailureWasNetworkLevel() const { return lastFailureWasNetworkLevel_; }

  // Human-readable detail on the last failure — which call failed and with
  // what status — for logging. Valid after fetchClosest() returns false.
  String lastFailureDetail() const { return lastFailureDetail_; }

 private:
  String clientId_;
  String clientSecret_;
  String token_;
  unsigned long tokenExpiresAt_ = 0;  // millis()
  bool lastFailureWasNetworkLevel_ = true;
  String lastFailureDetail_;

  bool ensureToken();
  bool requestToken();
};
