#include "Resilience.h"

namespace resilience {
namespace {
int g_consecutiveFailures = 0;
String g_lastError = "";
}  // namespace

void recordSuccess() { g_consecutiveFailures = 0; }

void recordFailure(const String &sourceName, const String &message) {
  g_consecutiveFailures++;
  g_lastError = sourceName + ": " + message;
  // Printed directly because the "no data" status screen — the other place
  // this surfaces — only shows when EVERY source has no data. A source
  // that keeps failing while another source works would otherwise be
  // invisible without a serial log.
  Serial.println("[resilience] failure (" + String(g_consecutiveFailures) + " consecutive): " +
                  g_lastError);
}

void recordRejection(const String &sourceName, const String &message) {
  g_lastError = sourceName + ": " + message;  // logged, but doesn't touch the reboot counter
  Serial.println("[resilience] rejected: " + g_lastError);
}

int consecutiveFailures() { return g_consecutiveFailures; }

String lastErrorSummary() { return g_lastError; }

}  // namespace resilience
