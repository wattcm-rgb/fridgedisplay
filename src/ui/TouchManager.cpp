#include "TouchManager.h"

#include <Wire.h>

#include "config/pins.h"

void TouchManager::begin() {
  Wire.begin(pins::TOUCH_PIN_SDA, pins::TOUCH_PIN_SCL);
  Wire.beginTransmission(pins::TOUCH_I2C_ADDR);
  available_ = (Wire.endTransmission() == 0);
  if (!available_) {
    Serial.println("TouchManager: no device acked at the configured I2C address — "
                    "touch disabled. Pins/address in config/pins.h are unverified guesses; "
                    "auto-rotation is unaffected.");
  }
}

bool TouchManager::wasTapped() {
  if (!available_) return false;

  // CST8xx-family register layout: 0x02 holds the current touch point
  // count (0 = released, 1 = pressed for a single-touch panel).
  Wire.beginTransmission(pins::TOUCH_I2C_ADDR);
  Wire.write((uint8_t)0x02);
  if (Wire.endTransmission(false) != 0) {
    available_ = false;  // device stopped acking — disable rather than spam retries
    return false;
  }
  if (Wire.requestFrom((int)pins::TOUCH_I2C_ADDR, 1) != 1) return false;

  bool pressed = Wire.read() > 0;
  bool tapped = pressed && !lastPressed_;
  lastPressed_ = pressed;
  return tapped;
}
