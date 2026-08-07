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

// api.airplanes.live — community-run, no API key, explicitly permits
// personal/non-commercial use (unlike OpenSky's REST API, which turned out
// to require a written agreement for any "operational" — i.e. continuous,
// automated — use, even non-commercial). Root URL for the point+radius
// query; AirplanesLiveClient appends /{lat}/{lon}/{radius}.
constexpr const char *AIRCRAFT_API_BASE_URL = "https://api.airplanes.live/v2/point";
// Nautical miles. Keep small — this is "what's overhead", not "what's
// nearby in general". Rate limit is 1 req/s, generous next to our 45s
// polling interval, so there's no credit-cost pressure to keep this tiny
// the way there was with OpenSky. 15nm was wide enough to pick up
// high-altitude overflights on entirely unrelated routes (e.g. Aberdeen-
// Dublin passing nearby at cruise altitude) rather than genuinely local
// traffic — narrowed down.
constexpr double AIRCRAFT_RADIUS_NM = 6.0;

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
