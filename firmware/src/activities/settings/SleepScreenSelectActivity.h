#pragma once
#if FREEINK_DEVICE_WS397
#include <I18n.h>

#include <array>
#include <span>

#include "CrossPointSettings.h"
#include "activities/UiListActivity.h"

// The ten sleep modes need a scrolling list on landscape screens.
class SleepScreenSelectActivity final : public UiListActivity {
  std::array<StrId, CrossPointSettings::SLEEP_SCREEN_MODE_COUNT> labels{};
  int count = 0;
  uint8_t initialSelection;
  static void provideRow(void* context, uint16_t index, freeink::ui::ListItem& row);

 public:
  SleepScreenSelectActivity(GfxRenderer& r, MappedInputManager& input, std::span<const StrId> options,
                            uint8_t selected);
  void onEnter() override;

 protected:
  int listCount() const override { return count; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
};
#endif
