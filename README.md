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
   Edit `src/config/secrets.h`:
   - `WIFI_SSID` / `WIFI_PASSWORD` — your network
   - `OPENSKY_CLIENT_ID` / `OPENSKY_CLIENT_SECRET` — from an OpenSky Network
     account, Account -> API Client. This is OAuth2 client-credentials, not
     the old username/password login.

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

Everything else in `src/config/pins.h` — **touch (I2C pins + address), SD,
RGB LED** — is an unverified guess, clearly marked `PINS_UNVERIFIED` in that
file. Touch fails gracefully if wrong: `TouchManager::begin()` checks for an
I2C ack at startup and just disables itself (logged once over serial) if
nothing answers. Auto page rotation is unaffected either way — only
tap-to-pause won't work until the real pins are confirmed.

## Bins data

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
- **Global failure tracking** (`src/Resilience.h`) is separate from each
  page's own backoff — it's a simple consecutive-failure counter across all
  sources, reset on any success anywhere. `main.cpp` reboots once it hits 5.

## Airline logos

`src/assets/logos/LogoTable.cpp`'s lookup table starts **empty** — see
`src/assets/logos/README.md` for why (short version: this repo is public,
and embedding trademarked logo bitmaps as committed assets isn't something
done automatically). Every airline currently renders via the spec's own
hashed-colour fallback circle, which was designed to need no artwork at all.
`tools/png_to_rgb565.py` is ready for you to add real ones later, privately
or otherwise — see that README for the exact steps.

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
- **OpenSky 401** — usually an expired/wrong `OPENSKY_CLIENT_ID`/
  `OPENSKY_CLIENT_SECRET`, or using old basic-auth credentials instead of an
  OAuth2 API Client. `OpenSkyClient` retries once on a 401 by forcing a
  fresh token; a persistent 401 across many polls means the credentials
  themselves are wrong.
- **Blank/stuck page** — a page with no valid data is skipped in rotation,
  not shown blank; if you're seeing genuinely nothing, check the status
  screen's "Last error" line. A small amber dot in the top-right corner of
  bins/flights means that page's data is stale (older than 2x its refresh
  interval) — expected right after boot until the first live fetch
  succeeds, a problem if it never clears.
