#pragma once
#include <string>

#include "activities/UiListActivity.h"

#if FREEINK_DEVICE_WS397
#include "activities/Activity.h"
#include "components/OptionPopup.h"
class AboutActivity final : public Activity {
  OptionPopup details;

 public:
  AboutActivity(GfxRenderer& renderer, MappedInputManager& input) : Activity("About", renderer, input) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
#else
// Read-only device information: detected hardware (device profile, display
// controller, touch, frontlight, RTC, IMU), firmware version, and MAC address.
// Rows are informational; activating one does nothing.
class AboutActivity final : public UiListActivity {
 public:
  explicit AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  static constexpr int ITEM_COUNT = 11;

  void onEnter() override;

 private:
  int listCount() const override { return ITEM_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int) override {}
  const char* headerTitle() const override;

  std::string rowValues_[ITEM_COUNT];
  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};

#endif
