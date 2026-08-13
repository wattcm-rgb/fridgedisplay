#include <Arduino.h>
#include <TFT_eSPI.h>
#include <esp_task_wdt.h>

#include "Diagnostics.h"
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
unsigned long lastInteractionMs = 0;
bool backlightOn = true;
bool wasInNightWindow = false;  // edge-detects crossing the 21:00/07:00 boundary

bool inScreenOffWindow(const struct tm &t) {
  int h = t.tm_hour;
  // Wraps midnight: START (21) > END (7), so "off" is h >= 21 OR h < 7.
  if (settings::SCREEN_OFF_START_HOUR > settings::SCREEN_OFF_END_HOUR) {
    return h >= settings::SCREEN_OFF_START_HOUR || h < settings::SCREEN_OFF_END_HOUR;
  }
  return h >= settings::SCREEN_OFF_START_HOUR && h < settings::SCREEN_OFF_END_HOUR;
}

// Both night-window and daytime-idle "off" ultimately come down to the same
// question -- has it been more than IDLE_TIMEOUT_MS since the last touch?
// Night mode doesn't need to be a separate always-off rule on top of that;
// it just needs to force that clock to read "expired" the moment night
// begins (so it starts dark and a tap wakes it for up to an hour, repeating
// as needed), and force it to read "fresh" the moment night ends (so it's
// reliably on at 07:00 and then follows the same idle pattern as daytime).
// The previous version treated night as an unconditional override instead,
// which meant a tap at night would wake the screen only for the ~30s until
// the next check, not the full hour this is supposed to give you.
void applyBacklight() {
  struct tm t;
  bool timeKnown = getLocalTime(&t, 50);
  // If the clock hasn't synced yet, don't guess it's night — better to
  // stay lit than accidentally sit dark before NTP has had a chance to
  // respond.
  bool inNightWindow = timeKnown && inScreenOffWindow(t);

  if (inNightWindow && !wasInNightWindow) {
    Serial.println("standby: entering night window, forcing off");
    lastInteractionMs = millis() - settings::IDLE_TIMEOUT_MS - 1;  // treat as already idle
  } else if (!inNightWindow && wasInNightWindow) {
    Serial.println("standby: leaving night window, forcing on");
    lastInteractionMs = millis();  // fresh hour, same as a just-happened touch
  }
  wasInNightWindow = inNightWindow;

  bool idleTooLong = millis() - lastInteractionMs > settings::IDLE_TIMEOUT_MS;
  backlightOn = !idleTooLong;
  ledcWrite(settings::BACKLIGHT_PWM_CHANNEL, backlightOn ? settings::BACKLIGHT_FULL : 0);
}

void setup() {
  Serial.begin(115200);
  // With ARDUINO_USB_CDC_ON_BOOT=1, Serial *is* the native USB CDC
  // peripheral — not a UART that quietly discards bytes into a disconnected
  // wire. On the fridge the board is USB-powered but no host ever enumerates
  // or drains the TX buffer, so once that buffer fills, each write can block
  // for the CDC tx timeout. That happens on the main loop, which is also the
  // task feeding the hardware watchdog, so heavy logging with nobody
  // listening can stall the loop and eventually trip the watchdog — a
  // failure that by construction only ever appears when the laptop is NOT
  // attached. A zero timeout makes writes drop instead of block; it costs
  // nothing when a monitor IS attached.
  Serial.setTxTimeoutMs(0);
  delay(200);  // give the USB-CDC host time to attach before we print anything

  // Before anything else can restart the device, record why the last run
  // ended. This is the only record that survives running unattended.
  diagnostics::begin();
  Serial.println("boot: start (boot #" + String(diagnostics::bootCount()) +
                  ", last reset: " + diagnostics::resetReasonLong() + ")");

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

  TouchManager::Gesture gesture = touchManager.poll();
  if (gesture != TouchManager::Gesture::NONE) {
    lastInteractionMs = millis();
    if (!backlightOn) {
      // Screen was off (idle timeout or night window) — this tap just
      // wakes it. You can't see what you'd be navigating to on a dark
      // screen, so don't also treat it as a page-change gesture; the next
      // tap, once lit, behaves normally.
      applyBacklight();
      lastBacklightUpdateMs = lastInteractionMs;
    } else {
      switch (gesture) {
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
    }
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

  // The failure counter above cannot catch a WiFi outage, and that is worth
  // spelling out because it looks like it should: both pages return early
  // from tick() when WiFi.status() != WL_CONNECTED, so while the link is
  // down nothing fetches, nothing fails, and the counter stays at zero
  // forever. The watchdog doesn't help either — loop() is still running
  // normally and still petting it. A wedged link was therefore completely
  // invisible: the display just sat on its last-rendered screen
  // indefinitely. WifiManager has already spent WIFI_DOWN_REBOOT_MS
  // forcing re-associations by the time this reads true.
  if (wifiManager.isDownTooLong()) {
    Serial.println("WiFi down for " + String(wifiManager.downForMs() / 1000) +
                    "s despite repeated re-association attempts — rebooting.");
    Serial.flush();
    delay(100);
    ESP.restart();
  }
}
