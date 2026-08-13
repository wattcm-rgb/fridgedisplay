// Why did the device last restart, and how many times has it done so?
//
// This exists because the interesting failures happen when the board is on
// the fridge under USB power alone, with no laptop attached — the one
// situation where the serial log, the only record this firmware kept, goes
// nowhere. esp_reset_reason() is captured once at boot and surfaced on
// screen instead, so the morning-after question ("did it reboot overnight,
// and why?") can be answered by walking up to it.
//
// The reason returned is for the CURRENT boot, which is to say it describes
// how the PREVIOUS run ended. It discriminates the failure modes that
// otherwise look identical from across the kitchen:
//
//   BROWN  brownout — the 5V supply sagged, typically on a WiFi TX peak.
//          A charger/cable problem, not a firmware one.
//   TWDT   task watchdog — something blocked the main loop past
//          WATCHDOG_TIMEOUT_S. Blocking USB-CDC writes with no host
//          attached would look exactly like this.
//   PANIC  a crash (exception, assert, stack overflow).
//   SW     ESP.restart() — one of main.cpp's own deliberate reboots, so
//          either the failure counter or the WiFi-down timeout fired.
//   PWR    a clean power-on. If the device was frozen rather than
//          rebooting, this is what you'll see, because it never restarted.
#pragma once

#include <Arduino.h>

namespace diagnostics {

// Call once, early in setup(), before anything else can restart the device.
// Reads the reset reason and bumps the persisted boot counter (one small NVS
// write per boot — negligible next to the per-fetch writes this project
// deliberately removed).
void begin();

// Compact tag for the reset reason: "PWR", "SW", "PANIC", "TWDT", "BROWN"...
const char *resetReasonShort();

// Fuller wording for the status screen, e.g. "brownout (power dipped)".
const char *resetReasonLong();

// Total boots ever recorded, surviving power loss. A number climbing
// overnight is the whole answer by itself.
uint32_t bootCount();

// "4h12m" / "12m" / "45s". Wraps with millis() at ~49.7 days.
String uptimeShort();

// One compact line for the page header: "#7 TWDT 4h12m".
String headerSummary();

}  // namespace diagnostics
