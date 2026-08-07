// Thin wrapper around WiFi station mode: connect once, let the built-in
// auto-reconnect handle drops, and kick off NTP as soon as we're up. Nothing
// in here blocks — loop() just checks status and returns.
#pragma once

#include <Arduino.h>

class WifiManager {
 public:
  void begin(const char *ssid, const char *password);
  void loop();
  bool isConnected() const;

 private:
  unsigned long lastCheck_ = 0;
  unsigned long lastTimeSyncAttemptMs_ = 0;
  bool everAttempted_ = false;
  bool timeSynced_ = false;
};
