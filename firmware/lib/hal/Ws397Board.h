#pragma once

#include <BoardConfig.h>

#if FREEINK_DEVICE_WS397
namespace ws397 {
void configure();
void beginPowerKey();
void pollPowerKey();
void onReservedVoiceNotePowerPressed();
uint8_t takeVoiceKeyEdges();
bool voicePowerSafe();
bool fullPowerOff();
struct BatterySnapshot {
  uint16_t millivolts;
  uint16_t percent;
  bool charging;
  bool externalPower;
};
BatterySnapshot readBattery();
void logMemory();
#if CROSSPOINT_WS397_SELFTEST
bool takePowerKeyEvent();
#endif
void sleepWithStickWake();
}  // namespace ws397
#endif
