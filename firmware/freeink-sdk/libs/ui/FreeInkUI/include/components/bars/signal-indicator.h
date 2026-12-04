#pragma once

#include "../../FreeInkUICore.h"

namespace freeink::ui {
inline constexpr int8_t SIGNAL_HIDDEN = -2;
inline constexpr int16_t SIGNAL_WIDTH = 22;
inline constexpr int16_t SIGNAL_GAP = 5;

inline void drawSignalBars(DrawTarget& target, int16_t x, int16_t centerY, int8_t level, Color color = Color::Black) {
  if (level == SIGNAL_HIDDEN) return;
  const auto ink = Paint::solid(color);
  if (level < 0 || level > 4) {
    const int16_t middle = static_cast<int16_t>(x + SIGNAL_WIDTH / 2);
    const int16_t left = static_cast<int16_t>(middle - 4);
    const int16_t right = static_cast<int16_t>(middle + 4);
    const int16_t top = static_cast<int16_t>(centerY - 4);
    const int16_t bottom = static_cast<int16_t>(centerY + 4);
    target.line(Point{left, top}, Point{right, bottom}, 1, ink);
    target.line(Point{left, bottom}, Point{right, top}, 1, ink);
    return;
  }
  for (int16_t i = 0; i < 4; ++i) {
    const int16_t height = static_cast<int16_t>(4 + 2 * i);
    const Rect bar{static_cast<int16_t>(x + i * 6), static_cast<int16_t>(centerY + 5 - height), 4, height};
    if (i < level) {
      target.fill(bar, ink);
    } else {
      target.stroke(bar, ink, 1);
    }
  }
}
}  // namespace freeink::ui
