# Fridge Display

ESP32-S3 firmware for a fridge-mounted display. Currently implements the
**Bins** and **Flights** pages from `FRIDGE-DISPLAY-SPEC.md`. Calendar is not
built yet.

## Flashing

1. Install [PlatformIO](https://platformio.org/) (CLI or the VS Code
   extension).
2. **Deploy the OpenSky relay first** — see `cloudflare-relay/README.md`.
   The device can't talk to OpenSky directly (see "OpenSky relay" below for
   why); flights won't work without this deployed.
3. Copy the secrets template and fill in real values:
   ```
   cp src/config/secrets.h.example src/config/secrets.h
   ```
   Edit `src/config/secrets.h`:
   - `WIFI_SSID` / `WIFI_PASSWORD` — your network
   - `OPENSKY_RELAY_BASE_URL` / `OPENSKY_RELAY_KEY` — from deploying the
     relay in step 2

   `src/config/secrets.h` is gitignored — it will never be committed.
4. `platformio.ini` is already set for `upload_port`/`monitor_port` `COM9`.
   Change that if your board enumerates on a different port.
5. Build and flash:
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

## OpenSky relay

Flights doesn't call OpenSky directly. The ESP32's TLS client gets its
connection killed immediately after a successful handshake when talking to
`opensky-network.org` — 100% reproducible, including after an immediate
retry with a fresh connection — while `auth.opensky-network.org` (a
different host) never once failed. That's the signature of CDN/WAF
bot-protection rejecting an embedded TLS client's fingerprint post-handshake,
not something fixable with more firmware-side retries.

`cloudflare-relay/` is a small Cloudflare Worker that does the real OpenSky
fetch server-side (holding the OAuth client credentials itself) and hands
back the JSON verbatim; the device just talks to this Worker instead. See
`cloudflare-relay/README.md` to deploy it.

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
- **Flights stuck failing** — check the serial monitor for a
  `[resilience] ... relay ...` line. `rejected` (not `unreachable`) with a
  401 from the relay means `OPENSKY_RELAY_KEY` in `secrets.h` doesn't match
  what you set with `wrangler secret put RELAY_KEY` on the Worker. A 502
  from the relay means the Worker's own `OPENSKY_CLIENT_ID`/
  `OPENSKY_CLIENT_SECRET` secrets are wrong — check those OpenSky
  credentials (Account -> API Client on opensky-network.org), not the relay
  key.
- **Blank/stuck page** — a page with no valid data is skipped in rotation,
  not shown blank; if you're seeing genuinely nothing, check the status
  screen's "Last error" line. A small amber dot in the top-right corner of
  bins/flights means that page's data is stale (older than 2x its refresh
  interval) — expected right after boot until the first live fetch
  succeeds, a problem if it never clears.
