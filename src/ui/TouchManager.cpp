#include "TouchManager.h"

#include <Wire.h>

#include "config/pins.h"
#include "config/settings.h"

void TouchManager::begin() {
  // FT6336U wants a reset pulse before it'll respond on I2C.
  pinMode(pins::TOUCH_PIN_RST, OUTPUT);
  digitalWrite(pins::TOUCH_PIN_RST, LOW);
  delay(10);
  digitalWrite(pins::TOUCH_PIN_RST, HIGH);
  delay(50);

  Wire.begin(pins::TOUCH_PIN_SDA, pins::TOUCH_PIN_SCL);
  // A stuck/absent I2C device must never be able to hang setup() — that
  // would starve the hardware watchdog (nothing pets it until loop()
  // starts) and reboot-loop the whole board over a touch panel that just
  // isn't answering. Bound every I2C call explicitly.
  Wire.setTimeOut(50);
  Wire.beginTransmission(pins::TOUCH_I2C_ADDR);
  available_ = (Wire.endTransmission() == 0);
  if (!available_) {
    Serial.println("TouchManager: no ack from FT6336U at configured pins/address — "
                    "touch disabled, auto-rotation is unaffected.");
  }
}

bool TouchManager::readTouch(int &x, bool &pressed) {
  // TD_STATUS (0x02): number of touch points currently down.
  //
  // A failed transaction here just means "no reading this poll" — it does
  // NOT permanently disable touch. It used to (available_ = false), on the
  // theory that a device that stops acking is gone for good. In practice
  // that meant a single transient I2C hiccup — plausible over hours of
  // uptime on a bus sharing space with an LCD's SPI traffic — killed touch
  // for the rest of the session with no way to recover short of a reboot,
  // which would explain taps doing nothing to wake the display overnight.
  // Retrying every poll is cheap (bounded by the 50ms I2C timeout) even if
  // the device is genuinely gone.
  Wire.beginTransmission(pins::TOUCH_I2C_ADDR);
  Wire.write((uint8_t)0x02);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)pins::TOUCH_I2C_ADDR, 1) != 1) return false;

  // Strictly 1, not just "> 0" — this is a single-touch controller, so any
  // other value (including a noisy/glitched read like 0xFF) isn't a real
  // press.
  uint8_t touchCount = Wire.read();
  pressed = touchCount == 1;
  if (!pressed) return true;

  // TOUCH1_XH/XL (0x03/0x04): 12-bit X coordinate, top 4 bits of XH are
  // event flags and must be masked off.
  Wire.beginTransmission(pins::TOUCH_I2C_ADDR);
  Wire.write((uint8_t)0x03);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)pins::TOUCH_I2C_ADDR, 2) != 2) return false;

  uint8_t xh = Wire.read();
  uint8_t xl = Wire.read();
  x = ((xh & 0x0F) << 8) | xl;
  return true;
}

TouchManager::Gesture TouchManager::poll() {
  if (!available_) return Gesture::NONE;

  // Rate-limit: no need to hammer the I2C bus every single loop()
  // iteration (thousands of times/sec), and less polling means less
  // exposure to noise glitches in the first place.
  unsigned long now = millis();
  if (now - lastPollMs_ < settings::TOUCH_POLL_INTERVAL_MS) return Gesture::NONE;
  lastPollMs_ = now;

  int x = 0;
  bool pressed = false;
  if (!readTouch(x, pressed)) return Gesture::NONE;

  pressedStreak_ = pressed ? pressedStreak_ + 1 : 0;

  // Debounce the START of a press: require several consecutive confirmed
  // reads before believing it, so one glitchy sample can't register as a
  // full tap/swipe by itself.
  bool debouncedPress = pressedStreak_ >= settings::TOUCH_DEBOUNCE_SAMPLES;

  if (debouncedPress && !wasPressed_) {
    startX_ = x;
    lastX_ = x;
    wasPressed_ = true;
    return Gesture::NONE;
  }

  if (pressed && wasPressed_) {
    lastX_ = x;
    return Gesture::NONE;
  }

  if (!pressed && wasPressed_) {
    wasPressed_ = false;
    int delta = lastX_ - startX_;
    if (abs(delta) < settings::SWIPE_THRESHOLD_PX) return Gesture::TAP;
    // If left/right come out reversed on the real hardware, the touch
    // panel's X axis runs opposite to the display's — just flip this.
    return delta < 0 ? Gesture::SWIPE_LEFT : Gesture::SWIPE_RIGHT;
  }

  return Gesture::NONE;
}
