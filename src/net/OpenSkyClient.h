// Fetches the closest-to-home aircraft via the Cloudflare Worker relay
// (see cloudflare-relay/README.md for why a relay exists at all — direct
// HTTPS to opensky-network.org gets killed by something at the network
// edge specifically for this device's TLS client). The relay handles
// OpenSky's OAuth entirely server-side, so this class is now just a plain
// authenticated GET against the relay's /states endpoint.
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
  OpenSkyClient(const char *relayBaseUrl, const char *relayKey);

  // Fetches states in the configured bounding box and picks the closest
  // aircraft to home by great-circle distance. Returns true on a successful
  // call even if nothing is airborne (out.valid == false — a clear sky).
  // Returns false only on relay/network/parse failure.
  bool fetchClosest(AircraftState &out);

  bool lastFailureWasNetworkLevel() const { return lastFailureWasNetworkLevel_; }
  String lastFailureDetail() const { return lastFailureDetail_; }

 private:
  String relayBaseUrl_;
  String relayKey_;
  bool lastFailureWasNetworkLevel_ = true;
  String lastFailureDetail_;
};
