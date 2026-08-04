// PINS_UNVERIFIED — see notes below before first flash.
//
// TFT pins are confirmed: they come from the vendor's own User_Setup.h for
// this exact panel (FNK0104AB_2.8_240x320_ILI9341.h, supplied 2026-08-04) and
// are set as build_flags in platformio.ini so TFT_eSPI picks them up
// directly. They are repeated here as named constants so nothing outside
// this file ever hardcodes a pin number, per the project's own rule — but
// the *source of truth* for the TFT pins is platformio.ini's build_flags,
// not this file. If you ever change one, change both.
//
// Everything else below (touch, I2C, SD, RGB LED) is NOT confirmed. The
// Freenove ESP32-S3 board this panel ships on isn't in front of me, so
// these are best guesses based on common designs for capacitive-touch
// ESP32-S3 display boards (CST8xx-family controller on I2C). Verify against
// the physical board / Freenove's tutorial before relying on touch.
// If wrong, TouchManager fails its init check and disables itself rather
// than crashing — auto page rotation keeps working either way.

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

// --- Capacitive touch (I2C) — UNVERIFIED GUESS -----------------------------
// Freenove's ESP32-S3 display boards commonly wire the touch controller to
// the same I2C bus broken out on the board (shared with any onboard
// sensors). SDA/SCL 1/2 and INT 4 are a common layout on similar boards but
// are NOT confirmed for this one.
constexpr int8_t TOUCH_PIN_SDA = 1;
constexpr int8_t TOUCH_PIN_SCL = 2;
constexpr int8_t TOUCH_PIN_INT = 4;   // active-low touch interrupt
constexpr int8_t TOUCH_PIN_RST = -1;  // -1 = not wired separately / shares TFT reset
constexpr uint8_t TOUCH_I2C_ADDR = 0x15;  // typical CST8xx address — UNVERIFIED

// --- Not used by this build (bins + flights only), listed for completeness
// so nothing downstream needs to invent a number if these get wired up.
constexpr int8_t SD_PIN_CS = -1;    // UNVERIFIED — microSD slot, unused for now
constexpr int8_t RGB_LED_PIN = 48;  // UNVERIFIED guess, unused for now

}  // namespace pins
