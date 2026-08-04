// Trivial always-has-data page, purely for testing swipe/rotation without
// depending on any network source. Not part of the spec — remove once
// touch is confirmed working.
#pragma once

#include "Page.h"

class TestPage : public Page {
 public:
  const char *name() const override { return "Test"; }
  void tick(bool /*isActiveOrNext*/) override {}
  void render(TFT_eSPI &tft) override;
  bool hasData() const override { return true; }
  bool isStale() const override { return false; }
  bool consumeDirty() override { return false; }
};
