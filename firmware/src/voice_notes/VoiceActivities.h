#pragma once
#include <I18n.h>

#include <array>

#include "VoiceService.h"
#include "activities/UiListActivity.h"
namespace mindos {
class VoiceActivity final : public Activity {
  enum class Mode { Result, Actions, DeleteConfirm };
  String id, body;
  bool follow;
  Mode mode = Mode::Result;
  int action = 0, scroll = 0, maxScroll = 0;
  uint32_t version = 0, resultAt = 0;
  unsigned timeoutSeconds = 20;
  ButtonNavigator navigator;

 public:
  VoiceActivity(GfxRenderer& r, MappedInputManager& i, String id, bool follow = false);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;
};
class NotesListActivity final : public UiListActivity {
  std::vector<String> ids;
  std::array<std::string, MAX_LOCAL_NOTES> labels;
  std::array<freeink::ui::ListItem, MAX_LOCAL_NOTES> rows{};
  uint32_t version = 0;
  void reload();

 public:
  NotesListActivity(GfxRenderer& r, MappedInputManager& i) : UiListActivity("MindOSNotes", r, i) {}
  void onEnter() override;
  void loop() override;

 protected:
  int listCount() const override { return ids.size(); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
};
class HelpActivity final : public Activity {
  StrId title, body;

 public:
  HelpActivity(GfxRenderer& r, MappedInputManager& i, StrId title, StrId body)
      : Activity("MindOSHelp", r, i), title(title), body(body) {}
  void onEnter() override {
    Activity::onEnter();
    requestUpdate();
  }
  void loop() override;
  void render(RenderLock&&) override;
};
class VoiceSettingsActivity final : public UiListActivity {
  VoiceConfig value;
  std::array<std::string, 8> values;
  std::array<freeink::ui::ListItem, 8> rows{};

 public:
  VoiceSettingsActivity(GfxRenderer& r, MappedInputManager& i) : UiListActivity("MindOSVoiceSettings", r, i) {}
  void onEnter() override;

 protected:
  int listCount() const override { return 8; }
  void buildScreen(UiScreen&) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
};
class PowerOffActivity final : public Activity {
 public:
  PowerOffActivity(GfxRenderer& r, MappedInputManager& i) : Activity("MindOSPowerOff", r, i) {}
  void loop() override;
  void render(RenderLock&&) override;
};
bool takeFullPowerOffRequest();
}  // namespace mindos
