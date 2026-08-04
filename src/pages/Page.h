// The interface every page implements. Adding a fourth page means writing a
// new class against this interface and adding one line to main.cpp's page
// list — PageManager and the rotation/fetch scheduling around it don't
// change.
#pragma once

#include <TFT_eSPI.h>

class Page {
 public:
  virtual ~Page() = default;

  virtual const char *name() const = 0;

  // Called every loop(). The page decides internally (via its own
  // FetchScheduler) whether a fetch is actually due; this just gives it a
  // chance to check. `isActiveOrNext` is true while this page is the one
  // currently shown or the one rotation will land on next — pages that only
  // want to fetch while visible (flights) use it to skip fetching otherwise.
  // A fetch triggered here is a bounded, synchronous HTTPS call
  // (settings::HTTP_TIMEOUT_MS) rather than truly async; see README for why.
  virtual void tick(bool isActiveOrNext) = 0;

  virtual void render(TFT_eSPI &tft) = 0;

  // False until at least one fetch has ever succeeded (cache load counts).
  virtual bool hasData() const = 0;

  // True once the last known-good data is older than
  // settings::STALE_MULTIPLIER x this source's refresh interval.
  virtual bool isStale() const = 0;

  // Returns true exactly once after this page's underlying data changes
  // (a fetch completed, cache loaded), then clears back to false — PageManager
  // uses this to know when a redraw is actually needed, so a static page
  // doesn't get repainted (and flicker) every loop() call.
  virtual bool consumeDirty() = 0;
};
