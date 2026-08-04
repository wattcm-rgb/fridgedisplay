// adsbdb lookups for route (by callsign) and aircraft type (by icao24), each
// with a small in-memory LRU so repeated polls of the same aircraft don't
// re-hit the API every 45s.
#pragma once

#include <Arduino.h>
#include <vector>

struct RouteInfo {
  bool found = false;
  String airlineName;
  String originMunicipality;
  String originIata;
  double originLat = 0;
  double originLon = 0;
  String destMunicipality;
  String destIata;
  double destLat = 0;
  double destLon = 0;
};

struct AircraftInfo {
  bool found = false;
  String type;
  String manufacturer;
  String registration;
};

class AdsbdbClient {
 public:
  // A 404 (callsign/airframe doesn't resolve) is normal and gets cached as
  // found=false, same as a successful lookup — it's not treated as an
  // error. Network/parse failures are NOT cached, so they're retried on the
  // next lookup rather than being remembered as "not found" forever.
  RouteInfo routeForCallsign(const String &callsign);
  AircraftInfo aircraftForIcao24(const String &icao24);

 private:
  enum class LookupStatus { FOUND, NOT_FOUND, ERROR };

  struct RouteEntry {
    String callsign;
    RouteInfo info;
  };
  struct AircraftEntry {
    String icao24;
    AircraftInfo info;
  };

  std::vector<RouteEntry> routeCache_;
  std::vector<AircraftEntry> aircraftCache_;

  LookupStatus fetchRoute(const String &callsign, RouteInfo &out);
  LookupStatus fetchAircraft(const String &icao24, AircraftInfo &out);
};
