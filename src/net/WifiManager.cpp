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
  // background; there is deliberately nothing else to do here. Re-checking
  // periodically rather than every loop() keeps this call cheap.
  if (WiFi.status() == WL_CONNECTED && !timeStarted_) {
    startTimeSync();
  }
}

void WifiManager::startTimeSync() {
  // configTzTime only starts the SNTP client; the sync itself happens in
  // the background, so this does not block.
  configTzTime(settings::TZ_EUROPE_LONDON, settings::NTP_SERVER_1, settings::NTP_SERVER_2);
  timeStarted_ = true;
}

bool WifiManager::isConnected() const { return WiFi.status() == WL_CONNECTED; }
