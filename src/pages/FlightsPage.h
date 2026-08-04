// Flight tracker page: closest aircraft to home, enriched with route and
// type. Terminal/departure-board look — dark background, monospace only.
#pragma once

#include "Page.h"
#include "net/AdsbdbClient.h"
#include "net/AirplanesLiveClient.h"
#include "net/FetchScheduler.h"

class FlightsPage : public Page {
 public:
  FlightsPage();

  const char *name() const override { return "Flights"; }
  void tick(bool isActiveOrNext) override;
  void render(TFT_eSPI &tft) override;
  bool hasData() const override { return hasData_; }
  bool isStale() const override;
  bool consumeDirty() override {
    bool d = dirty_;
    dirty_ = false;
    return d;
  }

 private:
  FetchScheduler scheduler_;
  AirplanesLiveClient aircraftClient_;
  AdsbdbClient adsbdb_;

  bool hasData_ = false;
  bool cacheLoadAttempted_ = false;
  bool dirty_ = false;
  bool emptySky_ = true;
  unsigned long lastCheckAtMs_ = 0;  // millis() at last successful fetch (live or cache load)

  AircraftState aircraft_;
  RouteInfo route_;
  AircraftInfo type_;

  void doFetch();
  void loadFromCache();
  void saveToCache();
};
