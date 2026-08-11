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
  // Wall-clock "HH:MM" captured at the last successful live fetch, empty if
  // there hasn't been one this boot (or the clock wasn't synced yet). Stored
  // rather than derived at render time: render() used to ask for the current
  // time instead, so the "Last check" line ticked along happily even when
  // nothing had actually been fetched for hours.
  String lastCheckClockText_;

  // NVS write throttling — see saveToCache().
  unsigned long lastCacheWriteMs_ = 0;
  uint32_t lastCachedHash_ = 0;
  bool everWroteCache_ = false;

  AircraftState aircraft_;
  RouteInfo route_;
  AircraftInfo type_;

  void doFetch();
  void loadFromCache();
  void saveToCache();
};
