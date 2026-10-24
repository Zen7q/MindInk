#include <cassert>
#include <cstdint>
#include <cstdio>

#include "Ws397ButtonState.h"

int main() {
  using S = Ws397ButtonState;
  constexpr uint8_t LEFT = 1u << 2, RIGHT = 1u << 3;
  S s;
  s.update(0, 0);
  s.update(S::CONFIRM, 10, true);
  assert(s.state == 0 && s.pressed == 0);
  s.update(S::CONFIRM, 708, true);
  assert(s.pressed == 0);
  s.update(0, 709);
  assert(s.pressed == S::CONFIRM && s.released == S::CONFIRM && s.state == 0);
  s.update(0, 711);
  assert(s.pressed == 0 && s.released == 0);
  s.update(S::CONFIRM, 1000, true);
  s.update(S::CONFIRM, 1700, true);
  assert(s.pressed == S::BACK && s.released == S::BACK && s.state == 0);
  s.update(S::CONFIRM, 2000, true);
  assert(s.pressed == 0 && s.released == 0);
  s.update(0, 2050);
  assert(s.released == 0 && s.pressed == 0);
  s.update(LEFT, 2100);
  assert(s.state == LEFT && s.pressed == LEFT);
  s.update(RIGHT, 2150);
  assert(s.pressed == RIGHT && s.released == LEFT);
  s.update(0, 2200);
  assert(s.released == RIGHT);

  s.update(RIGHT, 3000);
  s.update(RIGHT, 4500);
  s.update(0, 4510);
  assert(s.heldTime(4510) == 1510);
  s.update(S::CONFIRM, 5000, true);
  s.update(S::CONFIRM, 5700, true);
  assert(s.pressed == S::BACK && s.heldTime(5700) == 0);
  s.update(0, 5710);
  s.update(S::CONFIRM, 5800, true);
  s.update(0, 5900);
  assert(s.pressed == S::CONFIRM && s.heldTime(5900) == 0);

  S wake;
  // The raw contact can be closed before InputManager's first debounce commit.
  wake.update(0, 0, true);
  wake.update(S::CONFIRM, 10, true);
  wake.update(S::CONFIRM, 1500, true);
  wake.update(0, 1510);
  assert(wake.pressed == 0 && wake.released == 0);
  wake.update(S::CONFIRM, 2000, true);
  wake.update(0, 2100);
  assert(wake.pressed == S::CONFIRM);

  S wrap;
  wrap.update(0, UINT32_MAX - 200);
  wrap.update(S::CONFIRM, UINT32_MAX - 100, true);
  wrap.update(S::CONFIRM, 599, true);
  assert(wrap.pressed == S::BACK);
  wrap.update(0, 610);
  assert(wrap.pressed == 0 && wrap.released == 0);
  std::puts("WS397 gesture cases passed");
}
