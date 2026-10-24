#if FREEINK_DEVICE_WS397
#include "VoiceActivities.h"

#include <HalStorage.h>
#include <Memory.h>

#include "Strings.h"
#include "TextWrap.h"
#include "components/UITheme.h"
#include "fontIds.h"
namespace mindos {
namespace {
bool fullPowerOffRequested = false;
void margins(UiAppHost::UiScreen& screen) {
  const auto& m = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(freeink::ui::Insets{static_cast<int16_t>(m.topPadding + m.headerHeight), 0,
                                                        static_cast<int16_t>(m.buttonHintsHeight), 0});
  screen.spacer(m.verticalSpacing);
}
int measure(const char* text, void* context) {
  return static_cast<GfxRenderer*>(context)->getTextWidth(UI_10_FONT_ID, text);
}
}  // namespace
VoiceActivity::VoiceActivity(GfxRenderer& r, MappedInputManager& i, String id, bool follow)
    : Activity("MindOSVoice", r, i), id(std::move(id)), follow(follow) {}
void VoiceActivity::onEnter() {
  Activity::onEnter();
  VoiceService::instance().setOverlay(true);
  timeoutSeconds = VoiceService::instance().configSnapshot().resultSeconds;
  body = VoiceService::instance().content(id);
  version = VoiceService::instance().changeNumber();
  requestUpdate();
}
void VoiceActivity::onExit() {
  VoiceService::instance().setOverlay(false);
  body = "";
  Activity::onExit();
}
bool VoiceActivity::preventAutoSleep() { return VoiceService::instance().busy(); }
void VoiceActivity::loop() {
  auto& service = VoiceService::instance();
  bool recording = service.currentState() == VoiceState::Recording;
  if (version != service.changeNumber()) {
    RenderLock lock;
    version = service.changeNumber();
    const String latest = service.activeId();
    if (recording || (service.currentState() == VoiceState::Failed && latest.isEmpty())) {
      id = latest;
      follow = true;
      mode = Mode::Result;
      scroll = 0;
      resultAt = 0;
    }
    String updated = service.content(id);
    if (body != updated) {
      body = std::move(updated);
      resultAt = recording ? 0 : millis();
      scroll = 0;
    }
    requestUpdate();
    if (recording) {
      mode = Mode::Result;
      scroll = 0;
      resultAt = 0;
    }
  }
  {
    RenderLock lock;
    char line[256];
    size_t at = 0;
    int lines = 0;
    while (body[at]) {
      const size_t next =
          nextLine(body.c_str(), at, line, sizeof(line), renderer.getScreenWidth() - 40, measure, &renderer);
      if (next <= at) break;
      at = next;
      ++lines;
    }
    const int visible = std::max(1, (renderer.getScreenHeight() - 117) / (renderer.getLineHeight(UI_10_FONT_ID) + 5));
    maxScroll = std::max(0, lines - visible);
    scroll = std::min(scroll, maxScroll);
  }
  if (recording) return;
  if (!resultAt) resultAt = millis();
  if (follow && mode == Mode::Result && timeoutSeconds && millis() - resultAt > timeoutSeconds * 1000) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mode == Mode::Result) {
      finish();
      return;
    }
    {
      RenderLock lock;
      mode = Mode::Result;
    }
    requestUpdate();
    return;
  }
  navigator.onNext([this] {
    RenderLock lock;
    if (mode == Mode::Actions)
      action = (action + 1) % 3;
    else
      scroll = std::min(maxScroll, scroll + 3);
    requestUpdate();
  });
  navigator.onPrevious([this] {
    RenderLock lock;
    if (mode == Mode::Actions)
      action = (action + 2) % 3;
    else
      scroll = std::max(0, scroll - 3);
    requestUpdate();
  });
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    RenderLock lock;
    switch (mode) {
      case Mode::Result:
        if (id.isEmpty()) {
          finish();
          return;
        }
        mode = Mode::Actions;
        break;
      case Mode::Actions:
        if (action == 0) mode = Mode::Result;
        if (action == 1) {
          service.retry(id);
          mode = Mode::Result;
        }
        if (action == 2) mode = Mode::DeleteConfirm;
        break;
      case Mode::DeleteConfirm:
        service.remove(id);
        finish();
        return;
    }
    requestUpdate();
  }
}
void VoiceActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (VoiceService::instance().currentState() == VoiceState::Recording && id == VoiceService::instance().activeId()) {
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, text::RECORDING);
    renderer.displayBuffer();
    return;
  }
  GUI.drawHeader(renderer, Rect{0, 0, renderer.getScreenWidth(), 40}, text::NOTES);
  if (mode == Mode::DeleteConfirm)
    renderer.drawText(UI_10_FONT_ID, 20, 90, text::DELETE_CONFIRM);
  else if (mode == Mode::Actions) {
    const auto& actions = text::ACTIONS;
    for (int i = 0; i < 3; ++i) {
      if (i == action) renderer.drawRect(16, 74 + i * 42, renderer.getScreenWidth() - 32, 38);
      renderer.drawText(UI_10_FONT_ID, 28, 82 + i * 42, actions[i]);
    }
  } else {
    char line[256];
    size_t at = 0;
    int row = 0, y = 72;
    while (body[at] && y < renderer.getScreenHeight() - 45) {
      size_t next = nextLine(body.c_str(), at, line, sizeof(line), renderer.getScreenWidth() - 40, measure, &renderer);
      if (next <= at) break;
      at = next;
      if (row++ < scroll) continue;
      renderer.drawText(UI_10_FONT_ID, 20, y, line);
      y += renderer.getLineHeight(UI_10_FONT_ID) + 5;
    }
    renderer.drawText(UI_10_FONT_ID, 20, renderer.getScreenHeight() - 30, text::RESULT_HINT);
  }
  renderer.displayBuffer();
}
void NotesListActivity::reload() {
  auto& service = VoiceService::instance();
  ids = service.notes();
  version = service.changeNumber();
  for (size_t i = 0; i < ids.size(); ++i) {
    String label = service.summary(ids[i]);
    label.replace("\n", " ");
    size_t end = 0;
    while (label[end] && end < 120) end = utf8Step(label.c_str(), end);
    labels[i] = std::string(label.c_str(), end);
    rows[i].label = labels[i].c_str();
    rows[i].actionValue = i;
  }
}
void NotesListActivity::onEnter() {
  reload();
  UiListActivity::onEnter();
}
void NotesListActivity::loop() {
  if (version != VoiceService::instance().changeNumber()) {
    RenderLock lock;
    reload();
    requestUpdate();
  }
  UiListActivity::loop();
}
const char* NotesListActivity::headerTitle() const { return text::NOTES; }
void NotesListActivity::buildScreen(UiScreen& screen) {
  margins(screen);
  freeink::ui::ListProps props;
  props.items = rows.data();
  props.count = ids.size();
  props.action = ACTION_ROW;
  props.inputMask = freeink::ui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
void NotesListActivity::activateIndex(int index) {
  if (index < 0 || index >= int(ids.size())) return;
  auto screen = makeUniqueNoThrow<VoiceActivity>(renderer, mappedInput, ids[index], false);
  if (screen)
    startActivityForResult(std::move(screen), [this](const ActivityResult&) {
      RenderLock lock;
      reload();
      requestUpdate();
    });
}
void HelpActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm))
    finish();
}
void HelpActivity::render(RenderLock&&) {
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, 0, renderer.getScreenWidth(), 40}, I18N.get(title));
  const char* message = I18N.get(body);
  size_t at = 0;
  char line[256];
  for (int y = 70; message[at] && y < renderer.getScreenHeight() - 44; y += 28) {
    at = nextLine(message, at, line, sizeof(line), renderer.getScreenWidth() - 40, measure, &renderer);
    renderer.drawText(UI_10_FONT_ID, 20, y, line);
  }
  renderer.displayBuffer();
}
void VoiceSettingsActivity::onEnter() {
  value = VoiceService::instance().configSnapshot();
  UiListActivity::onEnter();
}
const char* VoiceSettingsActivity::headerTitle() const { return text::VOICE_SETTINGS; }
void VoiceSettingsActivity::buildScreen(UiScreen& screen) {
  values = {text::TRANSPORT_NAMES[int(value.transport)],
            std::to_string(value.resultSeconds),
            std::to_string(value.recordSeconds),
            std::to_string(value.gain * 6) + " dB",
            std::to_string(value.adcVolume),
            std::to_string(value.minimumMv),
            value.language.c_str(),
            ""};
  for (int i = 0; i < listCount(); ++i) {
    rows[i].label = i == 7 ? tr(STR_MINDOS_CONFIG_PATH) : text::SETTINGS_LABELS[i];
    rows[i].value = values[i].c_str();
    rows[i].actionValue = i;
  }
  margins(screen);
  freeink::ui::ListProps props;
  props.items = rows.data();
  props.count = listCount();
  props.action = ACTION_ROW;
  props.inputMask = freeink::ui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
void VoiceSettingsActivity::activateIndex(int index) {
  RenderLock lock;
  switch (index) {
    case 0:
      value.transport = static_cast<TransportKind>((int(value.transport) + 1) % 3);
      break;
    case 1:
      value.resultSeconds = (value.resultSeconds + 10) % 70;
      break;
    case 2:
      value.recordSeconds =
          value.recordSeconds >= MAX_RECORD_SECONDS ? 10 : std::min(MAX_RECORD_SECONDS, value.recordSeconds + 10);
      break;
    case 3:
      value.gain = (value.gain + 1) % 8;
      break;
    case 4:
      value.adcVolume = value.adcVolume >= 240 ? 0 : value.adcVolume + 16;
      break;
    case 5:
      value.minimumMv = value.minimumMv >= 3900 ? 3300 : value.minimumMv + 100;
      break;
    case 6:
      value.language = value.language == "en"   ? "uk"
                       : value.language == "uk" ? "ru"
                       : value.language == "ru" ? "pl"
                                                : "en";
      break;
    case 7:
      return;
  }
  if (!VoiceService::instance().applySettings(value)) LOG_ERR("VOICE", "Cannot save voice settings");
  requestUpdate();
}
bool takeFullPowerOffRequest() {
  bool requested = fullPowerOffRequested;
  fullPowerOffRequested = false;
  return requested;
}
void PowerOffActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) finish();
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) fullPowerOffRequested = true;
}
void PowerOffActivity::render(RenderLock&&) {
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, 0, renderer.getScreenWidth(), 40}, text::POWER_OFF);
  renderer.drawText(UI_10_FONT_ID, 20, 100, text::CONFIRM_OFF);
  renderer.displayBuffer();
}
}  // namespace mindos

#endif
