// Global (cross-source) failure counter and last-error message, so
// PageManager's status screen and main.cpp's "5 failures -> reboot" rule
// don't need every page wired directly together.
#pragma once

#include <Arduino.h>

namespace resilience {

void recordSuccess();

// Failure that suggests the device/network itself may be stuck (couldn't
// reach the host at all — no WiFi, DNS/connect failure). Counts toward the
// "reboot after N consecutive failures" threshold, since a reboot can
// plausibly fix this.
void recordFailure(const String &sourceName, const String &message);

// Failure where we successfully reached the server and it gave a
// definitive rejection (401/403/429/malformed response). Logged for the
// status screen but does NOT count toward reboot — a reboot can't fix a
// bad credential or a rate limit, and rebooting the whole device over one
// misconfigured source would just disrupt every other page that's working
// fine.
void recordRejection(const String &sourceName, const String &message);

int consecutiveFailures();
String lastErrorSummary();  // e.g. "flights: HTTP 401" — empty if none yet

}  // namespace resilience
