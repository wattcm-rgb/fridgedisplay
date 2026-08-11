#include "WifiManager.h"

#include <WiFi.h>

#include "config/settings.h"

void WifiManager::begin(const char *ssid, const char *password) {
  ssid_ = ssid;
  password_ = password;

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // persistent(false), deliberately. The credentials come from secrets.h and
  // are baked into the binary, so there is nothing to be gained from the
  // WiFi stack also keeping a copy in NVS — and with it on, every
  // WiFi.begin() (including the periodic re-association below) is a
  // potential flash write into the same small NVS partition the page caches
  // are already straining. Flash writes briefly suspend the flash cache,
  // which is not something the WiFi task should be paying for on a timer.
  WiFi.persistent(false);
  WiFi.begin(ssid_, password_);
}

void WifiManager::loop() {
  unsigned long now = millis();
  if (now - lastCheck_ < settings::WIFI_RECONNECT_CHECK_MS) return;
  lastCheck_ = now;

  // setAutoReconnect(true) handles the ordinary case in the background, but
  // it cannot be the whole story: after some disconnect reasons (the AP
  // rebooting under us, a beacon timeout) the supplicant stops retrying and
  // just reports "not connected" indefinitely. This used to `return` here
  // and trust auto-reconnect alone, which meant a wedged link was completely
  // silent — both pages skip fetching while WiFi is down, so no failures are
  // recorded, main.cpp's failure-count reboot never fires, the watchdog is
  // still being fed every loop(), and the display simply sat frozen on its
  // last screen until someone power-cycled it.
  if (WiFi.status() != WL_CONNECTED) {
    if (!down_) {
      down_ = true;
      downSinceMs_ = now;
      lastReassociateMs_ = now;  // give auto-reconnect one full interval first
      Serial.println("WifiManager: link down");
      return;
    }
    if (now - lastReassociateMs_ >= settings::WIFI_REASSOCIATE_AFTER_MS) {
      lastReassociateMs_ = now;
      Serial.println("WifiManager: still down after " + String((now - downSinceMs_) / 1000) +
                      "s — forcing re-association");
      // Tear the association down explicitly before re-begin()ing: a
      // supplicant stuck mid-handshake ignores a bare begin(), whereas
      // disconnect() puts it back in a known state. Radio stays on and the
      // stored config is left alone (false, false) — we only want to drop
      // the association, not reset the interface.
      WiFi.disconnect(false, false);
      WiFi.begin(ssid_, password_);
    }
    return;
  }

  if (down_) {
    Serial.println("WifiManager: link back up after " + String((now - downSinceMs_) / 1000) + "s");
    down_ = false;
  }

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
  //
  // everAttempted_ matters here: lastTimeSyncAttemptMs_ starts at 0, so
  // without it the very first call below only fires once millis() has
  // passed 60000 — i.e. the first NTP attempt was silently delayed until
  // the device had been up for over a minute.
  if (!everAttempted_ || now - lastTimeSyncAttemptMs_ > 60000) {
    everAttempted_ = true;
    lastTimeSyncAttemptMs_ = now;
    configTzTime(settings::TZ_EUROPE_LONDON, settings::NTP_SERVER_1, settings::NTP_SERVER_2);
    Serial.println("WifiManager: (re)starting NTP sync");
  }
}

bool WifiManager::isConnected() const { return WiFi.status() == WL_CONNECTED; }

unsigned long WifiManager::downForMs() const { return down_ ? millis() - downSinceMs_ : 0; }

bool WifiManager::isDownTooLong() const {
  return down_ && (millis() - downSinceMs_) > settings::WIFI_DOWN_REBOOT_MS;
}
