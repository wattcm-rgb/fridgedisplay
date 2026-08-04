#include "AdsbdbClient.h"

#include "config/settings.h"
#include "net/HttpJson.h"

RouteInfo AdsbdbClient::routeForCallsign(const String &callsign) {
  for (size_t i = 0; i < routeCache_.size(); i++) {
    if (routeCache_[i].callsign == callsign) {
      RouteEntry hit = routeCache_[i];
      routeCache_.erase(routeCache_.begin() + i);
      routeCache_.insert(routeCache_.begin(), hit);  // move to front (MRU)
      return hit.info;
    }
  }

  RouteInfo info;
  LookupStatus status = fetchRoute(callsign, info);
  if (status != LookupStatus::ERROR) {
    routeCache_.insert(routeCache_.begin(), {callsign, info});
    if ((int)routeCache_.size() > settings::ADSBDB_ROUTE_CACHE_SIZE) routeCache_.pop_back();
  }
  return info;
}

AircraftInfo AdsbdbClient::aircraftForIcao24(const String &icao24) {
  for (size_t i = 0; i < aircraftCache_.size(); i++) {
    if (aircraftCache_[i].icao24 == icao24) {
      AircraftEntry hit = aircraftCache_[i];
      aircraftCache_.erase(aircraftCache_.begin() + i);
      aircraftCache_.insert(aircraftCache_.begin(), hit);
      return hit.info;
    }
  }

  AircraftInfo info;
  LookupStatus status = fetchAircraft(icao24, info);
  if (status != LookupStatus::ERROR) {
    aircraftCache_.insert(aircraftCache_.begin(), {icao24, info});
    if ((int)aircraftCache_.size() > settings::ADSBDB_AIRCRAFT_CACHE_SIZE) aircraftCache_.pop_back();
  }
  return info;
}

AdsbdbClient::LookupStatus AdsbdbClient::fetchRoute(const String &callsign, RouteInfo &out) {
  String url = String(settings::ADSBDB_CALLSIGN_URL) + callsign;
  JsonDocument doc;
  int httpStatus = 0;
  http_json::FetchResult result = http_json::fetchJson(url.c_str(), doc, nullptr, &httpStatus);

  if (httpStatus == 404) return LookupStatus::NOT_FOUND;
  if (result != http_json::FetchResult::OK) return LookupStatus::ERROR;

  JsonVariant route = doc["response"]["flightroute"];
  if (route.isNull()) return LookupStatus::NOT_FOUND;

  out.found = true;
  out.airlineName = route["airline"]["name"] | "";
  out.originMunicipality = route["origin"]["municipality"] | "";
  out.originIata = route["origin"]["iata_code"] | "";
  out.originLat = route["origin"]["latitude"] | 0.0;
  out.originLon = route["origin"]["longitude"] | 0.0;
  out.destMunicipality = route["destination"]["municipality"] | "";
  out.destIata = route["destination"]["iata_code"] | "";
  out.destLat = route["destination"]["latitude"] | 0.0;
  out.destLon = route["destination"]["longitude"] | 0.0;
  return LookupStatus::FOUND;
}

AdsbdbClient::LookupStatus AdsbdbClient::fetchAircraft(const String &icao24, AircraftInfo &out) {
  String url = String(settings::ADSBDB_AIRCRAFT_URL) + icao24;
  JsonDocument doc;
  int httpStatus = 0;
  http_json::FetchResult result = http_json::fetchJson(url.c_str(), doc, nullptr, &httpStatus);

  if (httpStatus == 404) return LookupStatus::NOT_FOUND;
  if (result != http_json::FetchResult::OK) return LookupStatus::ERROR;

  JsonVariant aircraft = doc["response"]["aircraft"];
  if (aircraft.isNull()) return LookupStatus::NOT_FOUND;

  out.found = true;
  out.type = aircraft["type"] | "";
  out.manufacturer = aircraft["manufacturer"] | "";
  out.registration = aircraft["registration"] | "";
  return LookupStatus::FOUND;
}
