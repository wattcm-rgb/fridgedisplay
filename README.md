# Fridge Display

ESP32-S3 firmware for a fridge-mounted display. Currently implements the
**Bins** and **Flights** pages from `FRIDGE-DISPLAY-SPEC.md`. Calendar is not
built yet.

## Flashing

1. Install [PlatformIO](https://platformio.org/) (CLI or the VS Code
   extension).
2. Copy the secrets template and fill in real values:
   ```
   cp src/config/secrets.h.example src/config/secrets.h
   ```
   Edit `src/config/secrets.h` — just `WIFI_SSID`/`WIFI_PASSWORD`. Neither
   bins nor flights needs an API key (see "Flights data" below).

   `src/config/secrets.h` is gitignored — it will never be committed.
3. `platformio.ini` is already set for `upload_port`/`monitor_port` `COM9`.
   Change that if your board enumerates on a different port.
4. Build and flash:
   ```
   pio run --target upload
   pio device monitor
   ```

## Verify the pinout before first flash

The TFT pins in `platformio.ini` and `src/config/pins.h` come from the
vendor's own `User_Setup.h` for this panel
(`FNK0104AB_2.8_240x320_ILI9341.h`) and are trusted as-is.

Touch pins are also confirmed, from Freenove's own docs for this exact
product code (fnk0104): an FT6336U on I2C, GPIO 16/15 (SDA/SCL), reset on
18, interrupt on 17, address `0x38`. If it's still ever wrong on a
different board revision, it fails gracefully — `TouchManager::begin()`
checks for an I2C ack at startup and just disables itself (logged once
over serial) if nothing answers; auto page rotation is unaffected either
way, only swipe/tap won't work.

Unconfirmed and unused by this build: **SD, RGB LED** pins in
`src/config/pins.h` — still marked as guesses, listed only so nothing
downstream has to invent a number if they get wired up later.

## Flights data

Flights uses **api.airplanes.live**, not OpenSky. Two reasons OpenSky's
REST API was dropped, in order:

1. The ESP32's TLS client got its connection killed immediately after a
   successful handshake when talking to `opensky-network.org` directly —
   100% reproducible, including after an immediate retry with a fresh
   connection, while `auth.opensky-network.org` (a different host) never
   once failed. A Cloudflare Worker relay was built to route around this
   (do the fetch from Cloudflare's network instead), but that hit the
   *same* wall from a different angle — the Worker's own calls to
   `auth.opensky-network.org` failed identically, strongly suggesting
   OpenSky blocks Cloudflare's IP ranges too.
2. More fundamentally: OpenSky's Terms of Use require a **prior written
   agreement** for any "operational" REST API use — defined as
   "integration into a live product, service, or automated system (even
   if only internal)" — even for non-profit/personal use. A fridge display
   polling every 45 seconds, 24/7, is exactly that. Continuing to find ways
   to route around a connection block would have meant circumventing an
   access restriction OpenSky explicitly documents, license terms aside —
   not something worth doing for a hobby project when a better-fitting
   alternative exists.

`api.airplanes.live` (community-run, built on the dump1090/readsb
ecosystem) needs **no API key**, explicitly permits personal/non-commercial
use, and rate-limits at 1 req/s — generous next to the 45s polling interval
here. `AirplanesLiveClient` calls its `/v2/point/{lat}/{lon}/{radius}`
endpoint directly, no relay needed. Note its units differ from OpenSky's SI
(feet, knots, feet/minute) — converted to SI immediately on parse so
`AircraftState` and `FlightsPage` stay unit-agnostic.

## Bins data

`bins.json` is refreshed daily by `.github/workflows/bins.yml`, which runs
`scripts/update_bins.py` against the council's collection page. It needs a
repository secret `BIN_UPRN`. Only the first date for each bin comes from the
council; later ones are projected. If a run fails, the last good file stays.

`bins.json` lives in this same repo
(https://github.com/wattcm-rgb/fridgedisplay/blob/main/bins.json) and is
fetched over `raw.githubusercontent.com` — no auth, no rate limit. The URL is
in `src/config/settings.h` as `BINS_JSON_URL`.

Note the schema actually in use differs slightly from the shape shown in
`FRIDGE-DISPLAY-SPEC.md`: it's keyed `"colours"` (not `"bins"`), and each
entry is a bare hex string with no `label` field. `BinsPage` parses this
actual shape — on-screen bin labels are the capitalised key (`grey` ->
"Grey") since there's no label text in the source data.

## Architecture notes

- **Fetches are bounded, synchronous HTTPS calls, not truly async.** The
  spec asks that `loop()` never block on a network call. Doing that for real
  would mean a FreeRTOS task per source with mutex-guarded shared state —
  more moving parts than a hobby fridge display (and someone learning C++
  reading it) needs. Instead: every fetch has a short timeout
  (`settings::HTTP_TIMEOUT_MS`, 8s) and only runs when a page's own
  `FetchScheduler` says it's due, so in the common case `loop()` returns
  in microseconds. A fetch in progress can visibly pause rendering for up
  to the timeout — the hardware watchdog (`settings::WATCHDOG_TIMEOUT_S`,
  30s) is the real backstop against a call that somehow wedges past that.
- **Per-source scheduling** lives in `net/FetchScheduler.h`, one instance
  per page. It tracks next-due time, exponential backoff after failures
  (capped at 15 min), and whether the last good data has gone stale
  (older than 2x the source's refresh interval).
- **NVS caching**: `net/HttpJson.cpp` saves the last good payload for bins;
  `FlightsPage` caches its own assembled view model (selected aircraft +
  route + type) rather than the three raw API responses, since that's what
  actually needs to survive a reboot with no network.
- **WiFi is nursed, not merely hoped for.** `WifiManager` doesn't just trust
  `setAutoReconnect(true)`: it times how long the link has been down, forces
  a `disconnect()` + `begin()` every 60s while it stays down, and reports
  `isDownTooLong()` after 30 minutes so `main.cpp` can reboot. This matters
  because the failure counter below **cannot** see a WiFi outage — both
  pages return early from `tick()` when the link is down, so nothing
  fetches, nothing fails, the counter stays at zero, and `loop()` keeps
  petting the watchdog quite happily. Before this, a wedged supplicant meant
  the display silently froze on its last screen until someone pulled the
  power.
- **NVS writes are rationed.** The flights view model used to be written on
  every successful fetch — every 45s, ~1900 times a day — into a 20KB NVS
  partition shared with the WiFi stack's own PHY-calibration data. It's now
  skipped entirely when the payload is unchanged (which is every time
  overnight, when the sky is empty) and otherwise rate-limited to once every
  10 minutes. `WiFi.persistent(false)` for the same reason: the credentials
  are compiled in, so there was nothing to gain from the WiFi stack writing
  its own copy to flash.
- **The watchdog is petted around every blocking network call**, not just
  once per `loop()`. One iteration can chain four fetches (bins, plus
  flights' position query and its two adsbdb lookups), each able to block
  for its full connect *and* read timeout — comfortably past
  `WATCHDOG_TIMEOUT_S`. Without this a merely slow network panic-rebooted
  the device instead of just failing the fetch.
- **Global failure tracking** (`src/Resilience.h`) is separate from each
  page's own backoff — it's a simple consecutive-failure counter across all
  sources, reset on any success anywhere. Only failures that suggest the
  device/network itself may be stuck count toward this (`recordFailure`);
  a definitive rejection from a reachable server (`recordRejection`, e.g. a
  bad credential) doesn't — rebooting can't fix that, and doing so would
  disrupt every other working page over one misconfigured source.
  `main.cpp` reboots once the counter hits 5.

## Known open issue: NVS partition size

`platformio.ini` is currently back on the stock `default_16MB.csv`
partition table, which gives NVS only 20KB — not reliably enough for the
~11KB `bins.json` cache (writes intermittently fail: `nvs_set_str fail:
bins` in the serial log). A custom `partitions.csv` with a larger NVS
partition was tried and caused a boot loop that reflashing the stock table
resolved; the exact cause wasn't root-caused before moving on to get
flights working. Bins still works fine live (it just may not reliably
survive a reboot with no network) — revisit this if that matters to you.

## Airline logos

`src/assets/logos/LogoTable.cpp` ships with 40 generated brand-coloured
badges (rounded rect + real brand colour + ICAO code — not scraped logo
artwork, so safe in a public repo) covering airlines commonly seen over
central Scotland. Anything not in the table falls back to the spec's own
deterministic hashed-colour circle. See `src/assets/logos/README.md` for
how the badge set was generated and how to add real logo artwork or extend
the badge set further.

## Troubleshooting

- **White screen at boot** — almost always a wrong TFT pin, most likely
  `TFT_CS` or `TFT_DC`. Double-check against
  `FNK0104AB_2.8_240x320_ILI9341.h` / the physical board. `TFT_RST` should
  be `-1` (tied to the board's own reset, not a separate GPIO) — setting an
  actual pin number there when none is wired will also produce a white or
  frozen screen.
- **WiFi won't connect** — check `WIFI_SSID`/`WIFI_PASSWORD` in
  `secrets.h`, and that it's 2.4GHz (the ESP32-S3 doesn't do 5GHz). The
  status screen (shown when no page has data yet) prints connection state.
- **Flights stuck failing** — check the serial monitor for a
  `[resilience] ... airplanes.live ...` line with the actual HTTP
  status/error. `api.airplanes.live` needs no auth, so a persistent
  failure here is a real connectivity or upstream-availability issue, not
  a credentials problem.
- **Blank/stuck page** — a page with no valid data is skipped in rotation,
  not shown blank; if you're seeing genuinely nothing, check the status
  screen's "Last error" line. A small amber dot in the top-right corner of
  bins/flights means that page's data is stale (older than 2x its refresh
  interval) — expected right after boot until the first live fetch
  succeeds, a problem if it never clears.
