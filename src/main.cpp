#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_task_wdt.h>

#include "PageManager.h"
#include "Resilience.h"
#include "config/pins.h"
#include "config/secrets.h"
#include "config/settings.h"
#include "net/WifiManager.h"
#include "pages/BinsPage.h"
#include "pages/FlightsPage.h"
#include "ui/TouchManager.h"

// Networking here is bounded, synchronous HTTPS calls (settings::HTTP_TIMEOUT_MS)
// on the main loop, not a separate task — see README's "Architecture notes"
// for why that's the deliberate tradeoff rather than an oversight. The
// hardware watchdog below is the backstop if a call somehow wedges past its
// timeout anyway.

TFT_eSPI tft;
WifiManager wifiManager;
TouchManager touchManager;

BinsPage binsPage;
FlightsPage flightsPage;
Page *pageList[] = {&binsPage, &flightsPage};

PageManager pageManager(pageList, sizeof(pageList) / sizeof(pageList[0]), wifiManager);

unsigned long lastBacklightUpdateMs = 0;

void applyBacklight() {
  struct tm t;
  // Default to dim if the clock hasn't synced yet — safer than blasting
  // full brightness at 3am before NTP has had a chance to respond.
  int duty = settings::BACKLIGHT_DIM;
  if (getLocalTime(&t, 50)) {
    bool fullHours = t.tm_hour >= settings::BACKLIGHT_FULL_START_HOUR &&
                      t.tm_hour < settings::BACKLIGHT_DIM_START_HOUR;
    duty = fullHours ? settings::BACKLIGHT_FULL : settings::BACKLIGHT_DIM;
  }
  ledcWrite(settings::BACKLIGHT_PWM_CHANNEL, duty);
}

void setup() {
  Serial.begin(115200);
  delay(200);  // give the USB-CDC host time to attach before we print anything
  Serial.println("boot: start");

  esp_task_wdt_init(settings::WATCHDOG_TIMEOUT_S, true /* panic + reboot on timeout */);
  esp_task_wdt_add(NULL);
  Serial.println("boot: watchdog armed");

  ledcSetup(settings::BACKLIGHT_PWM_CHANNEL, settings::BACKLIGHT_PWM_FREQ_HZ,
            settings::BACKLIGHT_PWM_RESOLUTION_BITS);
  ledcAttachPin(pins::TFT_PIN_BL, settings::BACKLIGHT_PWM_CHANNEL);
  ledcWrite(settings::BACKLIGHT_PWM_CHANNEL, settings::BACKLIGHT_FULL);
  Serial.println("boot: backlight on");

  tft.init();
  tft.setRotation(settings::SCREEN_ROTATION);
  tft.fillScreen(TFT_BLACK);
  // TFT_eSPI's default text wrap will split a word mid-character at the
  // screen edge and keep drawing on the next line, overlapping whatever's
  // already there (bit us on "NO CONTACTS"). Every page here is already
  // responsible for sizing/truncating its own text to fit, so auto-wrap
  // has no upside — off globally, so it can't reintroduce that class of
  // overlap anywhere else either.
  tft.setTextWrap(false);
  Serial.println("boot: tft init done");

  // Confirmed innocent: the earlier boot loop was partitions.csv, not
  // touch (a diagnostic build with this disabled still hung). Re-enabled.
  touchManager.begin();
  Serial.println("boot: touch init done");

  wifiManager.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.println("boot: wifi begin() returned, entering loop()");
}

void loop() {
  esp_task_wdt_reset();

  wifiManager.loop();

  switch (touchManager.poll()) {
    case TouchManager::Gesture::SWIPE_LEFT:
      pageManager.handleSwipe(+1);  // swipe left -> advance to next page
      break;
    case TouchManager::Gesture::SWIPE_RIGHT:
      pageManager.handleSwipe(-1);  // swipe right -> back to previous page
      break;
    case TouchManager::Gesture::TAP:
      pageManager.handleSwipe(+1);  // plain tap behaves like the old tap-to-advance
      break;
    case TouchManager::Gesture::NONE:
      break;
  }

  unsigned long now = millis();
  if (now - lastBacklightUpdateMs > 30000) {
    applyBacklight();
    lastBacklightUpdateMs = now;
  }

  pageManager.loop(tft);

  if (resilience::consecutiveFailures() >= settings::MAX_CONSECUTIVE_FAILURES) {
    Serial.println("5+ consecutive failures across all sources — rebooting.");
    Serial.flush();
    delay(100);
    ESP.restart();
  }
}
