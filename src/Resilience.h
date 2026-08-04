// Global (cross-source) failure counter and last-error message, so
// PageManager's status screen and main.cpp's "5 failures -> reboot" rule
// don't need every page wired directly together.
#pragma once

#include <Arduino.h>

namespace resilience {

void recordSuccess();
void recordFailure(const String &sourceName, const String &message);

int consecutiveFailures();
String lastErrorSummary();  // e.g. "flights: HTTP 401" — empty if none yet

}  // namespace resilience
