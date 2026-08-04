// Best-effort capacitive touch polling. Pins/I2C address are UNVERIFIED
// (see config/pins.h) — if they're wrong, begin() simply finds no device on
// the bus and wasTapped() always returns false. Auto page rotation keeps
// working either way; only tap-to-pause is affected.
#pragma once

#include <Arduino.h>

class TouchManager {
 public:
  void begin();

  // Edge-triggered: true once per new press, not while held.
  bool wasTapped();

 private:
  bool available_ = false;
  bool lastPressed_ = false;
};
