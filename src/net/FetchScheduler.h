// Tracks, per data source, when the next fetch attempt is due, exponential
// backoff after failures, and whether the last good data has gone stale.
// Each page owns one of these rather than PageManager owning a generic
// scheduler, so each source's interval/backoff state stays independent, per
// the spec's "non-blocking, independent intervals per source".
#pragma once

#include <Arduino.h>

#include "config/settings.h"

class FetchScheduler {
 public:
  explicit FetchScheduler(unsigned long intervalMs) : interval_(intervalMs) {}

  bool dueNow(unsigned long now) const {
    if (lastAttempt_ == 0) return true;  // never attempted yet — fetch immediately
    unsigned long wait = backoffMs_ > 0 ? backoffMs_ : interval_;
    return now - lastAttempt_ >= wait;
  }

  void noteAttempt(unsigned long now) { lastAttempt_ = now; }

  void noteSuccess(unsigned long now) {
    lastSuccess_ = now;
    consecutiveFailures_ = 0;
    backoffMs_ = 0;
  }

  void noteFailure() {
    consecutiveFailures_++;
    backoffMs_ = backoffMs_ == 0 ? settings::BACKOFF_INITIAL_MS
                                  : min(backoffMs_ * 2, settings::BACKOFF_CAP_MS);
  }

  bool everSucceeded() const { return lastSuccess_ != 0; }

  bool isStale(unsigned long now) const {
    if (!everSucceeded()) return true;
    return (now - lastSuccess_) > interval_ * (unsigned long)settings::STALE_MULTIPLIER;
  }

  unsigned long lastSuccessAt() const { return lastSuccess_; }

 private:
  unsigned long interval_;
  unsigned long lastAttempt_ = 0;
  unsigned long lastSuccess_ = 0;
  unsigned long backoffMs_ = 0;
  int consecutiveFailures_ = 0;
};
