#include "WifiManager.h"

#include <WiFi.h>

#include "config/settings.h"

void WifiManager::begin(const char *ssid, const char *password) {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  WiFi.begin(ssid, password);
}

void WifiManager::loop() {
  unsigned long now = millis();
  if (now - lastCheck_ < settings::WIFI_RECONNECT_CHECK_MS) return;
  lastCheck_ = now;

  // WiFi.setAutoReconnect(true) does the actual reconnect work in the
  // background; there is deliberately nothing else to do here.
  if (WiFi.status() != WL_CONNECTED) return;
  if (timeSynced_) return;

  struct tm t;
  if (getLocalTime(&t, 10)) {
    timeSynced_ = true;
    Serial.println("WifiManager: clock synced");
    return;
  }

  // configTzTime only starts the SNTP client — the sync itself happens in
  // the background — so calling it once should be enough in the normal
  // case. But it used to be called exactly once, ever (latched on a bool
  // that just meant "we asked", not "it worked"): if that single call
  // coincided with any transient hiccup (WiFi reporting connected fractionally
  // before DNS/routing is actually usable, a dropped UDP packet, etc.), the
  // clock would simply never sync for the rest of that boot, with no retry.
  // Keep nudging it every 60s until getLocalTime() actually succeeds above.
  if (now - lastTimeSyncAttemptMs_ > 60000) {
    lastTimeSyncAttemptMs_ = now;
    configTzTime(settings::TZ_EUROPE_LONDON, settings::NTP_SERVER_1, settings::NTP_SERVER_2);
    Serial.println("WifiManager: (re)starting NTP sync");
  }
}

bool WifiManager::isConnected() const { return WiFi.status() == WL_CONNECTED; }
