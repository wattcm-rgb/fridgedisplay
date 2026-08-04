# Airline logos

`LogoTable::draw()` looks up a 64x64 PROGMEM RGB565 bitmap by ICAO callsign
prefix (`BAW`, `EZY`, `RYR`, ...) and falls back to a deterministic
hashed-colour circle with the prefix lettered on it when no bitmap is
registered — see `FRIDGE-DISPLAY-SPEC.md`'s "Fallback when there's no logo"
section.

**The table ships with 40 generated badges**, not scraped logo artwork —
each is a rounded rect in the airline's real brand colour with its ICAO
code on it (`tools/svg_badges_to_headers.py`, source SVGs in
`glasgow_airspace_airlines_logos_bundle.zip`). Safe to commit to a public
repo since there's no actual trademarked imagery involved, just colour +
text. `logos::accentColorFor()` exposes each badge's brand colour
separately too, e.g. for the divider bar on the flights page.

## Adding a real logo (actual artwork, not a generated badge)

1. Get a square-ish PNG of the logo, ideally with a transparent or solid
   background.
2. Run it through the converter:
   ```
   python tools/png_to_rgb565.py path/to/logo.png BAW
   ```
   This writes `src/assets/logos/LogoBAW.h` containing a `kLogoBAW` PROGMEM
   `uint16_t[4096]` array (64x64 RGB565).
3. In `LogoTable.cpp`, `#include "LogoBAW.h"` and add a row to `kTable`
   (fourth field is the brand colour hex, used for the accent bar):
   ```cpp
   {"BAW", kLogoBAW, "#01295C"},
   ```

Since this replaces committed artwork with *real* trademarked logo images,
consider whether you want the repo private before doing this — unlike the
generated badges above, actual logo files are a different call.

## Regenerating/extending the generated badge set

`tools/svg_badges_to_headers.py path/to/logos_svg_dir` batch-converts a
folder of the simple `<rect>` + `<text>` badge SVGs (see any file in
`glasgow_airspace_airlines_logos_bundle.zip` for the expected shape) into
headers, and prints the `#include`/`kTable` lines to paste into
`LogoTable.cpp`.
