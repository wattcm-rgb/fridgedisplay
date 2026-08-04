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
}

int consecutiveFailures() { return g_consecutiveFailures; }

String lastErrorSummary() { return g_lastError; }

}  // namespace resilience
