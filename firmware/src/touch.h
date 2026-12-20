// Gestures on one capacitive pad. No Arduino dependencies: feed it readings.
#pragma once
#include <stdint.h>

#include "config.h"

class TouchPad {
 public:
  enum Event { NONE, TAPS, HOLD_START, HOLDING, HOLD_END };
  int taps = 0;  // valid with TAPS

  Event update(uint32_t raw, uint32_t now) {
    if (!base_) base_ = raw;
    // Hysteresis: releasing needs a clearly lower reading than touching.
    uint32_t percent = down_ ? TOUCH_PERCENT / 2 : TOUCH_PERCENT;
    bool touched = raw > base_ + (uint64_t)base_ * percent / 100;

    if (touched && down_ && now - since_ > TOUCH_STUCK_MS) {
      base_ = raw;  // surroundings changed, not a finger
      touched = false;
    }
    if (!touched) {
      // Follow drift: quickly downwards, slowly upwards.
      if (raw < base_) base_ -= (base_ - raw + 3) / 4;
      else base_ += (raw - base_) / 64;
    }

    if (touched && !down_) {
      down_ = true;
      since_ = now;
    } else if (!touched && down_) {
      down_ = false;
      if (holding_) {
        holding_ = false;
        return HOLD_END;
      }
      pending_++;
      since_ = now;
    } else if (down_) {
      if (holding_) return HOLDING;
      if (now - since_ >= HOLD_MS) {
        holding_ = true;
        pending_ = 0;
        return HOLD_START;
      }
    } else if (pending_ && now - since_ >= MULTITAP_MS) {
      taps = pending_;
      pending_ = 0;
      return TAPS;
    }
    return NONE;
  }

 private:
  uint32_t base_ = 0, since_ = 0;
  int pending_ = 0;
  bool down_ = false, holding_ = false;
};
