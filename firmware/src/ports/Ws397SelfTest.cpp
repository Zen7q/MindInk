#include "Ws397SelfTest.h"

#if CROSSPOINT_WS397_SELFTEST
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Ws397Board.h>

#include <atomic>
#include <cstring>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "fontIds.h"

namespace ws397 {
namespace {
class SelfTestActivity final : public Activity {
  bool sdPassed = false;
  bool firstPaint = true;
  std::atomic<StrId> lastEvent{StrId::STR_WS397_TEST_KEYS};
  uint32_t lastPaintRequest = 0;

 public:
  SelfTestActivity(GfxRenderer& renderer, MappedInputManager& input) : Activity("Ws397SelfTest", renderer, input) {}

  void onEnter() override {
    Activity::onEnter();
    constexpr char PATH[] = "/.crosspoint/ws397-selftest.tmp";
    constexpr char CONTENT[] = "CrossPoint WS397 read/write test\n";
    if (Storage.ready() && Storage.ensureDirectoryExists("/.crosspoint") && !Storage.exists(PATH)) {
      auto file = Storage.open(PATH, O_WRONLY | O_CREAT | O_EXCL);
      if (file) {
        const bool wrote =
            file.write(reinterpret_cast<const uint8_t*>(CONTENT), sizeof(CONTENT) - 1) == sizeof(CONTENT) - 1;
        file.close();
        char readback[sizeof(CONTENT)]{};
        sdPassed = wrote && Storage.readFileToBuffer(PATH, readback, sizeof(readback)) == sizeof(CONTENT) - 1 &&
                   strcmp(readback, CONTENT) == 0;
        if (!Storage.remove(PATH)) LOG_ERR("TEST", "Cannot remove own test file");
      }
    }
    LOG_INF("TEST", "TF read/write: %s (existing test files are never overwritten)", sdPassed ? "PASS" : "FAIL");
    logMemory();
    requestUpdate();
  }

  void loop() override {
    StrId event = StrId::STR_WS397_TEST_KEYS;
    if (takePowerKeyEvent())
      event = StrId::STR_WS397_TEST_PWR;
    else if (gpio.wasPressed(HalGPIO::BTN_LEFT))
      event = StrId::STR_WS397_TEST_UP;
    else if (gpio.wasPressed(HalGPIO::BTN_RIGHT))
      event = StrId::STR_WS397_TEST_DOWN;
    else if (gpio.wasPressed(HalGPIO::BTN_CONFIRM))
      event = StrId::STR_WS397_TEST_SHORT;
    else if (gpio.wasPressed(HalGPIO::BTN_BACK))
      event = StrId::STR_WS397_TEST_LONG;
    else if (millis() - lastPaintRequest < 5000)
      return;
    if (event != StrId::STR_WS397_TEST_KEYS) {
      lastEvent.store(event, std::memory_order_relaxed);
      LOG_INF("TEST", "%s", I18N.get(event));
    }
    lastPaintRequest = millis();
    requestUpdate();
  }

  void render(RenderLock&&) override {
    char line[96];
    renderer.clearScreen();
    renderer.drawText(UI_12_FONT_ID, 16, 20, tr(STR_WS397_TEST_TITLE));
    renderer.drawText(UI_10_FONT_ID, 16, 65, sdPassed ? tr(STR_WS397_TEST_SD_PASS) : tr(STR_WS397_TEST_SD_FAIL));
    const auto battery = readBattery();
    snprintf(line, sizeof(line), tr(STR_WS397_TEST_BATTERY), battery.millivolts, battery.percent, battery.charging);
    renderer.drawText(UI_10_FONT_ID, 16, 100, line);
    LOG_INF("TEST", "%s", line);
    char clock[16];
    const bool rtcOk = halClock.formatTime(clock, sizeof(clock), false);
    snprintf(line, sizeof(line), tr(STR_WS397_TEST_RTC), rtcOk ? clock : tr(STR_WS397_TEST_RTC_INVALID));
    renderer.drawText(UI_10_FONT_ID, 16, 135, line);
    LOG_INF("TEST", "%s", line);
    renderer.drawText(UI_10_FONT_ID, 16, 180, I18N.get(lastEvent.load(std::memory_order_relaxed)));
    renderer.drawText(UI_10_FONT_ID, 16, 225, tr(STR_WS397_TEST_POWER_NOTE));
    renderer.drawText(UI_10_FONT_ID, 16, 260, firstPaint ? tr(STR_WS397_TEST_FULL) : tr(STR_WS397_TEST_PARTIAL));
    LOG_INF("TEST", "Panel %s refresh", firstPaint ? "full" : "partial");
    renderer.displayBuffer(firstPaint ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
    firstPaint = false;
  }
};
}  // namespace

void beginSelfTest(GfxRenderer& renderer, MappedInputManager& input) {
  auto activity = makeUniqueNoThrow<SelfTestActivity>(renderer, input);
  if (!activity) {
    LOG_ERR("TEST", "OOM: self-test activity");
    return;
  }
  activityManager.replaceActivity(std::move(activity));
}

void loopSelfTest(GfxRenderer&) { activityManager.loop(); }
}  // namespace ws397
#endif
