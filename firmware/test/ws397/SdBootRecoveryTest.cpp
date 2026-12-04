#include <cassert>
#include <cstdint>
#include <cstdio>

#include "util/SdBootRecovery.h"

int main() {
  SdBootRecovery recovery;
  assert(!recovery.active());
  assert(!recovery.retryDue(100000));
  assert(!recovery.sleepRequested(0, true));
  assert(!recovery.sleepRequested(3000, false));
  recovery.start(100);
  assert(recovery.active());
  for (uint32_t now = 100; now < 5100; now += 20) assert(!recovery.retryDue(now));
  assert(recovery.retryDue(5100));
  assert(!recovery.retryDue(5100));
  assert(!recovery.retryDue(10099));
  assert(recovery.retryDue(10100));
  // A delayed main loop causes one retry, never a burst of missed attempts.
  assert(recovery.retryDue(1000000));
  assert(!recovery.retryDue(1000001));
  recovery.start(UINT32_MAX - 2000);
  assert(!recovery.retryDue(2998));
  assert(recovery.retryDue(2999));
  assert(!recovery.retryDue(3000));
  assert(!recovery.sleepRequested(100, true));
  assert(!recovery.sleepRequested(200, false));
  assert(!recovery.sleepRequested(2100, false));
  // A short tap released during a blocking mount is not an observed long hold.
  assert(!recovery.sleepRequested(2200, true));
  assert(!recovery.sleepRequested(5200, false));
  recovery.start(0);
  assert(!recovery.sleepRequested(3000, true));
  assert(!recovery.sleepRequested(5000, true));
  assert(recovery.sleepRequested(5001, false));
  assert(!recovery.sleepRequested(5002, false));
  assert(!recovery.sleepRequested(UINT32_MAX - 1000, true));
  assert(!recovery.sleepRequested(999, true));
  assert(recovery.sleepRequested(1000, false));
  std::printf("SD boot recovery passed: pacing, rollover, tap vs hold/release; state %zu bytes\n", sizeof(recovery));
}
