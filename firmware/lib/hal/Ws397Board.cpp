#include "Ws397Board.h"

#include "../../include/config.h"

#if FREEINK_DEVICE_WS397
#include <Axp2101.h>
#include <BatteryMonitor.h>
#include <HalMemory.h>
#include <Logging.h>
#include <PowerManager.h>
#include <SPI.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>

namespace ws397 {
namespace {
constexpr uint8_t KEY_IRQ_ENABLE = 0x41;
constexpr uint8_t KEY_IRQ_STATUS = 0x49;
constexpr uint8_t KEY_FALLING = 1u << 1;
constexpr int STICK_PRESS = mindos::STICK_PRESS;
bool powerKeyAvailable = false;
bool safeVoicePower = false;
uint8_t voiceEdges = 0;
uint32_t lastPowerPoll = 0;
#if CROSSPOINT_WS397_SELFTEST
bool powerKeyEvent = false;
#endif
}  // namespace

void configure() {
  auto& board = BoardConfig::ACTIVE;
  // Keep the pinned SDK's buses and drivers; replace only its BOOT-based controls.
  board.input = {BoardConfig::PIN_UNASSIGNED,
                 mindos::STICK_PRESS,
                 mindos::STICK_UP,
                 mindos::STICK_DOWN,
                 BoardConfig::PIN_UNASSIGNED,
                 BoardConfig::PIN_UNASSIGNED,
                 BoardConfig::PIN_UNASSIGNED,
                 false};
  for (const int pin : mindos::PORT_UNUSED_INPUTS) pinMode(pin, INPUT);
  rtc_gpio_deinit(static_cast<gpio_num_t>(STICK_PRESS));
  // Release the RTC route left by the previous Down-wake firmware.
  rtc_gpio_deinit(static_cast<gpio_num_t>(mindos::STICK_DOWN));
  gpio_hold_dis(static_cast<gpio_num_t>(mindos::EPD_RESET));
}

void beginPowerKey() {
  using namespace freeink::axp2101;
  if (!ensureBooted()) {
    LOG_ERR("WS397", "TG28 initialization failed; battery/power key unavailable");
    return;
  }
  // Clear only our own stale edges. Preserve unrelated pending PMIC interrupts.
  powerKeyAvailable =
      detail::writeReg(KEY_IRQ_STATUS, KEY_FALLING | 1) && detail::updateReg(KEY_IRQ_ENABLE, 0, KEY_FALLING | 1);
  // TG28 V1.0 p25 REG10[2] is a separate 16s cutoff; REG22[1] controls OFFLEVEL.
  // Preserve protection sources and the menu's soft-power-off command REG10[0].
  uint8_t common = 0, policy = 0;
  const bool cutoffSafe = detail::updateReg(0x10, 4, 0) && detail::readReg(0x10, common) && !(common & 4);
  const bool offLevelSafe = detail::updateReg(0x22, 2, 0) && detail::readReg(0x22, policy) && !(policy & 2);
  safeVoicePower = cutoffSafe && offLevelSafe;
  LOG_INF("WS397", "TG28 PWR cutoff: 16s_enabled=%u offlevel_enabled=%u verified=%u", (common >> 2) & 1,
          (policy >> 1) & 1, safeVoicePower);
  if (!safeVoicePower) LOG_ERR("WS397", "Cannot disable held-PWR cutoff; voice recording blocked");
  if (!powerKeyAvailable) LOG_ERR("WS397", "Cannot enable TG28 PWR edge logging");
  uint8_t offEnable = 0, timing = 0;
  if (detail::readReg(0x22, offEnable) && detail::readReg(0x27, timing)) {
    LOG_INF("WS397", "TG28 PWR hardware: off_enable=%u action=%s hold=%us (MindOS hold-to-record)",
            (offEnable >> 1) & 1, (offEnable & 1) ? "restart" : "power-off", 4 + 2 * ((timing >> 2) & 3));
  }
}

void onReservedVoiceNotePowerPressed() {
  LOG_INF("WS397", "PWR pressed (reserved for voice notes)");
#if CROSSPOINT_WS397_SELFTEST
  powerKeyEvent = true;
#endif
}
#if CROSSPOINT_WS397_SELFTEST
bool takePowerKeyEvent() {
  const bool event = powerKeyEvent;
  powerKeyEvent = false;
  return event;
}
#endif

void pollPowerKey() {
  const uint32_t now = millis();
  if (!powerKeyAvailable || now - lastPowerPoll < 100) return;
  lastPowerPoll = now;
  uint8_t status = 0;
  if (!freeink::axp2101::detail::readReg(KEY_IRQ_STATUS, status)) return;
  const uint8_t edges = status & (KEY_FALLING | 1);
  if (!edges) return;
  if (!freeink::axp2101::detail::writeReg(KEY_IRQ_STATUS, edges)) {
    LOG_ERR("WS397", "Cannot acknowledge TG28 PWR edge");
    return;
  }
  voiceEdges |= edges;
  if (edges & KEY_FALLING) onReservedVoiceNotePowerPressed();
}

uint8_t takeVoiceKeyEdges() {
  const uint8_t edges = voiceEdges;
  voiceEdges = 0;
  return edges;
}
bool voicePowerSafe() { return safeVoicePower; }
bool fullPowerOff() { return freeink::axp2101::detail::updateReg(0x10, 0, 1); }

BatterySnapshot readBattery() {
  const BatteryMonitor battery;
  return {battery.readMillivolts(), battery.readPercentage(), battery.isCharging(), freeink::axp2101::isVbusPresent()};
}

void logMemory() {
  const auto internal = HalMemory::getInternalHeap();
  const auto psram = HalMemory::getPsramHeap();
  LOG_INF("WS397", "internal free=%u largest=%u; PSRAM free=%u total=%u largest=%u", internal.freeBytes,
          internal.largestBlockBytes, psram.freeBytes, psram.totalBytes, psram.largestBlockBytes);
}

void sleepWithStickWake() {
  // SDMMC has already stopped and the panel has received its sleep command.
  // Its supply is controlled by TG28 ALDO3; avoid a held HIGH reset back-feeding it.
  SPI.end();
  for (const int pin : mindos::EPD_SLEEP_INPUTS) {
    gpio_hold_dis(static_cast<gpio_num_t>(pin));
    pinMode(pin, INPUT);
  }
  const uint32_t waitStart = millis();
  while (digitalRead(STICK_PRESS) == LOW && millis() - waitStart < 2000) delay(10);
  const bool held = digitalRead(STICK_PRESS) == LOW;
  const esp_err_t result =
      esp_sleep_enable_ext1_wakeup(1ULL << STICK_PRESS, held ? ESP_EXT1_WAKEUP_ANY_HIGH : ESP_EXT1_WAKEUP_ANY_LOW);
  if (result != ESP_OK) {
    LOG_ERR("WS397", "Cannot arm stick wake: %d", result);
    ESP.restart();
  }
  freeink::PowerManager::deepSleep();
}
}  // namespace ws397
#endif
