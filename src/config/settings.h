// Non-secret configuration. Anything that identifies you (WiFi password, API
// keys) goes in secrets.h instead — see secrets.h.example.
#pragma once

#include <Arduino.h>

namespace settings {

// --- Display ----------------------------------------------------------
constexpr int SCREEN_WIDTH = 240;
constexpr int SCREEN_HEIGHT = 320;
constexpr int SCREEN_ROTATION = 0;  // portrait; TFT_eSPI rotation value

// --- Page rotation ------------------------------------------------------
constexpr unsigned long ROTATION_INTERVAL_MS = 15UL * 1000;
constexpr unsigned long TOUCH_PAUSE_MS = 60UL * 1000;
// Ceiling on how often PageManager redraws an otherwise-unchanged screen —
// real content changes (new fetch, page switch) redraw immediately
// regardless. This just bounds how stale the stale-dot/clock can visibly
// get on a static page, without repainting every loop() call. Kept long
// (minutes, not seconds) because every redraw does a full fillScreen()
// first — anything much shorter is visible as a flicker for no benefit,
// since nothing here actually needs sub-minute freshness.
constexpr unsigned long PAGE_REFRESH_MS = 2UL * 60 * 1000;

// Minimum horizontal drag, in raw touch-panel units, to count as a swipe
// rather than a tap.
constexpr int SWIPE_THRESHOLD_PX = 30;

// Touch polling is rate-limited and debounced: a single noisy I2C read
// otherwise registers as a full tap/swipe gesture in one loop() iteration,
// visibly flickering the page. Requiring TOUCH_DEBOUNCE_SAMPLES consecutive
// confirmed-pressed polls, spaced TOUCH_POLL_INTERVAL_MS apart, means a
// touch has to be real and held for at least ~40ms before it does anything.
constexpr unsigned long TOUCH_POLL_INTERVAL_MS = 20;
constexpr int TOUCH_DEBOUNCE_SAMPLES = 2;

// --- Backlight / standby ---------------------------------------------------
// PWM 0-255. Single "on" brightness now — the old separate dim tier (23:00-
// 06:00 at ~15%) is superseded by the screen-off window below, which is
// wider (21:00-07:00) and covers it entirely; there's no time of day left
// where "dim but not off" would ever apply.
constexpr int BACKLIGHT_FULL = 255;
constexpr int BACKLIGHT_PWM_FREQ_HZ = 5000;
constexpr int BACKLIGHT_PWM_RESOLUTION_BITS = 8;
constexpr int BACKLIGHT_PWM_CHANNEL = 0;

// Screen goes fully off (backlight 0) every night in this window — wraps
// midnight since START > END. A screen that never goes off/on on schedule
// is as clear a "something's stuck" signal as the old dimming was.
constexpr int SCREEN_OFF_START_HOUR = 21;  // 21:00 local
constexpr int SCREEN_OFF_END_HOUR = 7;     // 07:00 local

// Also goes off after this long with no touch interaction, regardless of
// time of day. A tap while off wakes the screen but is consumed by the
// wake itself — you can't see what you're navigating to on a dark screen,
// so the first tap just turns the light on; the next one actually navigates.
constexpr unsigned long IDLE_TIMEOUT_MS = 60UL * 60 * 1000;

// --- Clock / NTP ------------------------------------------------------
// POSIX TZ string: Europe/London with automatic BST handling.
constexpr const char *TZ_EUROPE_LONDON = "GMT0BST,M3.5.0/1,M10.5.0";
constexpr const char *NTP_SERVER_1 = "pool.ntp.org";
constexpr const char *NTP_SERVER_2 = "time.google.com";

// How long BinsPage will wait for the clock to sync before falling back to
// its best guess anyway (see BinsPage::parseInto) — a backstop so a clock
// that genuinely never syncs (e.g. NTP blocked on this network) can't leave
// the page stuck on "SYNCING CLOCK..." forever.
constexpr unsigned long CLOCK_SYNC_FALLBACK_MS = 5UL * 60 * 1000;

// --- WiFi -------------------------------------------------------------
constexpr unsigned long WIFI_RECONNECT_CHECK_MS = 5UL * 1000;

// The ESP32's own setAutoReconnect() is the first line of defence, but it
// is not reliable on its own: after certain disconnect reasons (the AP
// rebooting underneath us, a beacon timeout) the supplicant can stop
// retrying altogether and simply sit there reporting "not connected"
// forever. Nothing else in this firmware notices that state — both pages
// skip fetching entirely while the link is down, so no failures are
// recorded and the "5 consecutive failures -> reboot" rule below never
// moves — so the display would silently freeze on its last screen until
// someone power-cycles it. Force a fresh association attempt this often
// while the link is down.
constexpr unsigned long WIFI_REASSOCIATE_AFTER_MS = 60UL * 1000;

// Last resort, if repeated forced re-associations still haven't brought the
// link back. Kept deliberately long: while the network is genuinely down
// (router off, power cut) a reboot cannot help, and rebooting every few
// minutes just means hundreds of half-finished associations at the AP over
// a night. Half an hour is long enough that this only fires for a link
// that's actually wedged rather than a network that's simply absent.
constexpr unsigned long WIFI_DOWN_REBOOT_MS = 30UL * 60 * 1000;

// --- Watchdog / resilience ---------------------------------------------
constexpr unsigned long WATCHDOG_TIMEOUT_S = 30;
constexpr int MAX_CONSECUTIVE_FAILURES = 5;  // across all sources -> reboot
constexpr unsigned long BACKOFF_INITIAL_MS = 10UL * 1000;
constexpr unsigned long BACKOFF_CAP_MS = 15UL * 60 * 1000;
constexpr int STALE_MULTIPLIER = 2;  // stale indicator shown past 2x interval
constexpr unsigned long HTTP_TIMEOUT_MS = 8000;  // bounds a single HTTPS call;
// the watchdog (above) is the backstop if a call somehow wedges past this.

// --- Bins ---------------------------------------------------------------
constexpr const char *BINS_JSON_URL =
    "https://raw.githubusercontent.com/wattcm-rgb/fridgedisplay/main/bins.json";
constexpr unsigned long BINS_FETCH_INTERVAL_MS = 12UL * 60 * 60 * 1000;
constexpr const char *BINS_CACHE_KEY = "bins";

// --- Flights --------------------------------------------------------------
// Home location (Lenzie, central Scotland).
constexpr double HOME_LAT = 55.924806452113664;
constexpr double HOME_LON = -4.171899231778254;

constexpr unsigned long FLIGHTS_FETCH_INTERVAL_MS = 45UL * 1000;
constexpr const char *FLIGHTS_CACHE_KEY = "flights";

// Floor on how often the flights view model is written to NVS. NVS is
// flash: this used to be written on every successful fetch, i.e. every 45s,
// ~1900 times a day, into the 20KB NVS partition that also holds the WiFi
// stack's own PHY-calibration data (see the "NVS partition size" section of
// the README — bins' writes are already failing in there). Each erase/write
// also briefly suspends the flash cache, which the WiFi task doesn't
// benefit from being starved by. The cache only exists so something renders
// after a reboot with no network, and an aircraft position minutes old is
// no less useful than one seconds old, so writing this often bought
// nothing.
constexpr unsigned long FLIGHTS_CACHE_MIN_WRITE_INTERVAL_MS = 10UL * 60 * 1000;

// api.airplanes.live — community-run, no API key, explicitly permits
// personal/non-commercial use (unlike OpenSky's REST API, which turned out
// to require a written agreement for any "operational" — i.e. continuous,
// automated — use, even non-commercial). Root URL for the point+radius
// query; AirplanesLiveClient appends /{lat}/{lon}/{radius}.
constexpr const char *AIRCRAFT_API_BASE_URL = "https://api.airplanes.live/v2/point";
// The airplanes.live API takes nautical miles; 8 statute miles (the unit
// requested) = 6.95nm. Rate limit is 1 req/s, generous next to our 45s
// polling interval, so there's no credit-cost pressure to keep this tiny
// the way there was with OpenSky.
constexpr double AIRCRAFT_RADIUS_NM = 6.95;

constexpr const char *ADSBDB_CALLSIGN_URL = "https://api.adsbdb.com/v0/callsign/";
constexpr const char *ADSBDB_AIRCRAFT_URL = "https://api.adsbdb.com/v0/aircraft/";

constexpr int ADSBDB_ROUTE_CACHE_SIZE = 32;
constexpr int ADSBDB_AIRCRAFT_CACHE_SIZE = 32;

// Units for display. Do all conversion at render time; store SI internally
// (OpenSky gives metres / m/s).
enum class AltUnit { FEET, METRES };
enum class SpdUnit { MPH, KNOTS, KMH };
enum class VrUnit { FEET_PER_S, FPM, MPS };

constexpr AltUnit UNITS_ALT = AltUnit::FEET;
constexpr SpdUnit UNITS_SPD = SpdUnit::MPH;
constexpr VrUnit UNITS_VR = VrUnit::FEET_PER_S;

}  // namespace settings
