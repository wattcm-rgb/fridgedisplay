// Fetches the closest-to-home aircraft from api.airplanes.live — a
// community-run ADS-B aggregator that needs no API key and explicitly
// permits personal/non-commercial use (unlike OpenSky's REST API, whose
// terms require a written agreement for any "operational" — i.e.
// continuous, automated — use, which this project's 24/7 polling is).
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

class AirplanesLiveClient {
 public:
  // Fetches aircraft within settings::AIRCRAFT_RADIUS_NM of home and picks
  // the closest by the distance the API already computes for us. Returns
  // true on a successful call even if nothing is airborne nearby
  // (out.valid == false — a clear sky). Returns false only on network/parse
  // failure.
  bool fetchClosest(AircraftState &out);

  bool lastFailureWasNetworkLevel() const { return lastFailureWasNetworkLevel_; }
  String lastFailureDetail() const { return lastFailureDetail_; }

 private:
  bool lastFailureWasNetworkLevel_ = true;
  String lastFailureDetail_;
};
