#include "Diagnostics.h"

#include <Preferences.h>
#include <esp_system.h>

namespace diagnostics {
namespace {

// Separate NVS namespace from the page caches, so the counter can't be lost
// to a cache eviction and can't be confused for cached payload data.
constexpr const char *kNamespace = "fridge_diag";
constexpr const char *kBootCountKey = "boots";

esp_reset_reason_t g_reason = ESP_RST_UNKNOWN;
uint32_t g_bootCount = 0;

}  // namespace

void begin() {
  g_reason = esp_reset_reason();

  Preferences prefs;
  if (prefs.begin(kNamespace, false)) {
    g_bootCount = prefs.getUInt(kBootCountKey, 0) + 1;
    prefs.putUInt(kBootCountKey, g_bootCount);
    prefs.end();
  }
}

const char *resetReasonShort() {
  switch (g_reason) {
    case ESP_RST_POWERON: return "PWR";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "IWDT";
    case ESP_RST_TASK_WDT: return "TWDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_DEEPSLEEP: return "DSLP";
    case ESP_RST_BROWNOUT: return "BROWN";
    case ESP_RST_SDIO: return "SDIO";
    default: return "?";
  }
}

const char *resetReasonLong() {
  switch (g_reason) {
    case ESP_RST_POWERON: return "power-on (clean start)";
    case ESP_RST_EXT: return "external reset pin";
    case ESP_RST_SW: return "software restart (our own)";
    case ESP_RST_PANIC: return "crash / panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog (loop blocked)";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "woke from deep sleep";
    case ESP_RST_BROWNOUT: return "brownout (power dipped)";
    case ESP_RST_SDIO: return "SDIO reset";
    default: return "unknown";
  }
}

uint32_t bootCount() { return g_bootCount; }

String uptimeShort() {
  unsigned long seconds = millis() / 1000;
  unsigned long hours = seconds / 3600;
  unsigned long minutes = (seconds % 3600) / 60;
  char buf[16];
  if (hours > 0) {
    snprintf(buf, sizeof(buf), "%luh%02lum", hours, minutes);
  } else if (minutes > 0) {
    snprintf(buf, sizeof(buf), "%lum", minutes);
  } else {
    snprintf(buf, sizeof(buf), "%lus", seconds);
  }
  return String(buf);
}

String headerSummary() {
  return "#" + String(g_bootCount) + " " + resetReasonShort() + " " + uptimeShort();
}

}  // namespace diagnostics
