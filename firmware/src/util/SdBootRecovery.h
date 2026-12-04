#pragma once

#include <cstdint>

// Only active after a failed boot mount; normal operation never retries here.
class SdBootRecovery {
 public:
  void start(uint32_t now) {
    waiting = true;
    lastAttempt = now;
    confirmHeld = false;
    sleepArmed = false;
  }
  bool active() const { return waiting; }
  bool retryDue(uint32_t now) {
    if (!waiting || static_cast<uint32_t>(now - lastAttempt) < RETRY_MS) return false;
    lastAttempt = now;
    return true;
  }
  bool sleepRequested(uint32_t now, bool confirmPressed) {
    if (!waiting) return false;
    if (confirmPressed) {
      if (!confirmHeld) holdStarted = now;
      confirmHeld = true;
      if (static_cast<uint32_t>(now - holdStarted) >= SLEEP_HOLD_MS) sleepArmed = true;
      return false;
    }
    const bool request = confirmHeld && sleepArmed;
    confirmHeld = false;
    sleepArmed = false;
    return request;
  }

 private:
  static constexpr uint32_t RETRY_MS = 5000;
  static constexpr uint32_t SLEEP_HOLD_MS = 2000;
  uint32_t lastAttempt = 0;
  uint32_t holdStarted = 0;
  bool waiting = false;
  bool confirmHeld = false;
  bool sleepArmed = false;
};
