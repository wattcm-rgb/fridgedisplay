// TFT pins are confirmed: they come from the vendor's own User_Setup.h for
// this exact panel (FNK0104AB_2.8_240x320_ILI9341.h, supplied 2026-08-04) and
// are set as build_flags in platformio.ini so TFT_eSPI picks them up
// directly. They are repeated here as named constants so nothing outside
// this file ever hardcodes a pin number, per the project's own rule — but
// the *source of truth* for the TFT pins is platformio.ini's build_flags,
// not this file. If you ever change one, change both.
//
// Touch pins are also confirmed now: Freenove's own docs for this exact
// product code (fnk0104, matching the FNK0104AB panel) list them —
// https://docs.freenove.com/projects/fnk0104/en/latest/fnk0104/codes/MAIN/11_TFT_Touch.html
// Controller is an FT6336U on I2C.
//
// SD and RGB LED below are still unused/unverified — this build doesn't
// touch either, listed only so nothing downstream has to invent a number
// if they get wired up later.

#pragma once

#include <Arduino.h>

namespace pins {

// --- TFT (SPI) — confirmed, mirrors platformio.ini build_flags ------------
constexpr int8_t TFT_PIN_MISO = 13;
constexpr int8_t TFT_PIN_MOSI = 11;
constexpr int8_t TFT_PIN_SCLK = 12;
constexpr int8_t TFT_PIN_CS   = 10;
constexpr int8_t TFT_PIN_DC   = 46;
constexpr int8_t TFT_PIN_RST  = -1;  // tied to board RESET, not a GPIO
constexpr int8_t TFT_PIN_BL   = 45;  // backlight, driven by LEDC PWM

// --- Capacitive touch (I2C, FT6336U) — confirmed from Freenove's fnk0104 docs
constexpr int8_t TOUCH_PIN_SDA = 16;
constexpr int8_t TOUCH_PIN_SCL = 15;
constexpr int8_t TOUCH_PIN_INT = 17;
constexpr int8_t TOUCH_PIN_RST = 18;
constexpr uint8_t TOUCH_I2C_ADDR = 0x38;  // standard FT6206/FT6336-family address

// --- Not used by this build (bins + flights only), listed for completeness
// so nothing downstream needs to invent a number if these get wired up.
constexpr int8_t SD_PIN_CS = -1;    // UNVERIFIED — microSD slot, unused for now
constexpr int8_t RGB_LED_PIN = 48;  // UNVERIFIED guess, unused for now

}  // namespace pins
