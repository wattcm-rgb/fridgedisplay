# Airline logos

`LogoTable::draw()` looks up a 64x64 PROGMEM RGB565 bitmap by ICAO callsign
prefix (`BAW`, `EZY`, `RYR`, ...) and falls back to a deterministic
hashed-colour circle with the prefix lettered on it when no bitmap is
registered — see `FRIDGE-DISPLAY-SPEC.md`'s "Fallback when there's no logo"
section. That fallback is the spec's own design, not a stopgap: it's
colour-hashed rather than brand-derived specifically so it doesn't need any
airline artwork at all.

**The table currently ships empty.** I didn't source real airline logo
files for it — this repo (`fridgedisplay`) is public, and embedding
trademarked logo bitmaps as committed, redistributed assets in a public repo
isn't something I'll do automatically. Two ways to get real logos in:

1. Make this repo private, then add real logos here yourself, or
2. Keep the repo public and keep using the hashed-colour fallback — it's
   deterministic and was explicitly designed to "never leave a blank gap",
   so this is a legitimate long-term option, not just a placeholder.

## Adding a real logo

1. Get a square-ish PNG of the logo, ideally with a transparent or solid
   background.
2. Run it through the converter:
   ```
   python tools/png_to_rgb565.py path/to/logo.png BAW
   ```
   This writes `src/assets/logos/LogoBAW.h` containing a `kLogoBAW` PROGMEM
   `uint16_t[4096]` array (64x64 RGB565).
3. In `LogoTable.cpp`, `#include "LogoBAW.h"` and add a row to `kTable`:
   ```cpp
   {"BAW", kLogoBAW},
   ```

Repeat per airline. ICAO prefixes covered by the spec's reference list:
`BAW EZY RYR LOG KLM DLH AFR UAE QTR TAP EIN VIR AAL UAL DAL ACA WUK JBU NAX SAS`.
