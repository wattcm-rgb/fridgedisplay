// FT6336U capacitive touch polling (confirmed chip/pins for this board —
// see config/pins.h). Tracks a press from start to release and classifies
// it as a tap or a horizontal swipe based on how far the touch moved.
#pragma once

#include <Arduino.h>

class TouchManager {
 public:
  enum class Gesture { NONE, TAP, SWIPE_LEFT, SWIPE_RIGHT };

  void begin();

  // Call every loop(). Returns a completed gesture once, on release —
  // NONE the rest of the time, including while a touch is still in progress.
  Gesture poll();

 private:
  bool available_ = false;
  bool wasPressed_ = false;
  int startX_ = 0;
  int lastX_ = 0;
  unsigned long lastPollMs_ = 0;
  int pressedStreak_ = 0;

  // Reads touch-point count and (if pressed) X coordinate. Returns false on
  // an I2C communication failure.
  bool readTouch(int &x, bool &pressed);
};
