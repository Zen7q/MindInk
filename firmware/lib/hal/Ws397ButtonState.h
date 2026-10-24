#pragma once

#include <cstdint>

// InputManager owns electrical debounce. This classifier owns the shared click/hold gesture.
class Ws397ButtonState {
 public:
  static constexpr uint32_t BACK_HOLD_MS = 700;
  static constexpr uint8_t BACK = 1u << 0;
  static constexpr uint8_t CONFIRM = 1u << 1;
  static constexpr uint8_t DIRECTIONS = (1u << 2) | (1u << 3);

  void update(uint8_t physical, uint32_t now, bool centerContactClosed = false) {
    const bool center = (physical & CONFIRM) != 0;
    const uint8_t next = physical & DIRECTIONS;
    pressed = next & ~state;
    released = state & ~next;
    clickThisFrame = false;
    switch (gesture) {
      case Gesture::WaitForRelease:
        if (!center && !centerContactClosed) gesture = Gesture::Idle;
        break;
      case Gesture::Idle:
        if (center) {
          centerStart = now;
          gesture = Gesture::Pressed;
        }
        break;
      case Gesture::Pressed:
        if (center && now - centerStart < BACK_HOLD_MS) break;
        // Synthetic clicks carry both edges in one frame, like the SDK's shared keys.
        // Consuming the remaining hold prevents a second Back in the parent screen.
        clickThisFrame = true;
        pressed |= now - centerStart >= BACK_HOLD_MS ? BACK : CONFIRM;
        released |= now - centerStart >= BACK_HOLD_MS ? BACK : CONFIRM;
        gesture = center ? Gesture::WaitForRelease : Gesture::Idle;
        break;
    }
    if (next && !state) heldStart = now;
    if (!next && state) heldFinish = now;
    state = next;
  }

  uint32_t heldTime(uint32_t now) const { return clickThisFrame ? 0 : (state ? now : heldFinish) - heldStart; }
  uint8_t state = 0;
  uint8_t pressed = 0;
  uint8_t released = 0;

 private:
  enum class Gesture : uint8_t { WaitForRelease, Idle, Pressed };
  // A wake click belongs to waking; it must not also activate the first screen.
  Gesture gesture = Gesture::WaitForRelease;
  bool clickThisFrame = false;
  uint32_t centerStart = 0;
  uint32_t heldStart = 0;
  uint32_t heldFinish = 0;
};
