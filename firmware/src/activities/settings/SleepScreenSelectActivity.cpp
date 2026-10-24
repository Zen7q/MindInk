#if FREEINK_DEVICE_WS397
#include "SleepScreenSelectActivity.h"

#include <algorithm>

#include "components/UITheme.h"

SleepScreenSelectActivity::SleepScreenSelectActivity(GfxRenderer& r, MappedInputManager& input,
                                                     std::span<const StrId> options, uint8_t selected)
    : UiListActivity("SleepScreenSelect", r, input), initialSelection(selected) {
  count = std::min(options.size(), labels.size());
  std::copy_n(options.begin(), count, labels.begin());
}
void SleepScreenSelectActivity::onEnter() {
  UiListActivity::onEnter();
  RenderLock lock;
  nav.selected = count ? std::min<int>(initialSelection, count - 1) : 0;
  requestUpdate();
}
const char* SleepScreenSelectActivity::headerTitle() const { return tr(STR_SLEEP_SCREEN); }
void SleepScreenSelectActivity::provideRow(void* context, uint16_t index, freeink::ui::ListItem& row) {
  const auto* self = static_cast<SleepScreenSelectActivity*>(context);
  if (index >= self->count) return;
  row.label = I18N.get(self->labels[index]);
  row.value = index == self->initialSelection ? tr(STR_SELECTED) : "";
  row.actionValue = index;
}
void SleepScreenSelectActivity::buildScreen(UiScreen& screen) {
  const auto& m = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(freeink::ui::Insets{static_cast<int16_t>(m.topPadding + m.headerHeight), 0,
                                                        static_cast<int16_t>(m.buttonHintsHeight), 0});
  screen.spacer(m.verticalSpacing);
  freeink::ui::ListProps props;
  props.rowProvider = &SleepScreenSelectActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = count;
  props.action = ACTION_ROW;
  props.inputMask = freeink::ui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
void SleepScreenSelectActivity::activateIndex(int index) {
  if (index < 0 || index >= count) return;
  setResult(MenuResult{.action = index});
  finish();
}
#endif
