// Bin collection page. Fetches bins.json (spreadsheet-generated, see
// FRIDGE-DISPLAY-SPEC.md for the schema this parses), works out the next
// collection date, and renders it.
#pragma once

#include <ArduinoJson.h>
#include <vector>

#include "Page.h"
#include "net/FetchScheduler.h"

class BinsPage : public Page {
 public:
  BinsPage();

  const char *name() const override { return "Bins"; }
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
  struct Entry {
    String binKey;
    String colourHex;
  };

  FetchScheduler scheduler_;
  bool hasData_ = false;
  bool cacheLoadAttempted_ = false;
  bool dirty_ = false;
  bool scheduleOutOfDate_ = false;
  String nextDate_;  // "YYYY-MM-DD" of the next upcoming collection
  std::vector<Entry> nextGroup_;  // all bins sharing nextDate_

  void doFetch();
  void loadFromCache();
  void parseInto(JsonDocument &doc);

  static String todayIso();
  static String dayWordFor(const String &isoDate);
  static String prettyDateFor(const String &isoDate);
};
