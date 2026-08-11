// Thin wrapper around WiFi station mode: connect, actively nurse the link
// back up if it drops, and kick off NTP as soon as we're up. Nothing in here
// blocks — loop() just checks status and returns.
#pragma once

#include <Arduino.h>

class WifiManager {
 public:
  void begin(const char *ssid, const char *password);
  void loop();
  bool isConnected() const;

  // True once the link has been down continuously for longer than
  // settings::WIFI_DOWN_REBOOT_MS — i.e. repeated forced re-associations
  // have already failed to bring it back and a reboot is the only thing
  // left to try. main.cpp acts on this; see the comment there for why
  // nothing else in the firmware would otherwise ever notice.
  bool isDownTooLong() const;

  // How long the link has been continuously down, or 0 while it's up.
  unsigned long downForMs() const;

 private:
  // Retained so loop() can re-issue WiFi.begin() without main.cpp having to
  // hand the credentials over again. These point at the string literals in
  // secrets.h, which live for the whole program.
  const char *ssid_ = nullptr;
  const char *password_ = nullptr;

  unsigned long lastCheck_ = 0;
  unsigned long lastTimeSyncAttemptMs_ = 0;

  // down_ is the flag rather than "downSinceMs_ == 0" because millis() is
  // legitimately 0 for the first millisecond after boot.
  bool down_ = false;
  unsigned long downSinceMs_ = 0;
  unsigned long lastReassociateMs_ = 0;

  bool everAttempted_ = false;
  bool timeSynced_ = false;
};
