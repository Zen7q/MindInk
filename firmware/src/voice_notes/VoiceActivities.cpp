#if FREEINK_DEVICE_WS397
#include "VoiceActivities.h"

#include <Bitmap.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Memory.h>
#include <Utf8.h>

#include "NotesLayout.h"
#include "Strings.h"
#include "TextWrap.h"
#include "activities/ActivityManager.h"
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
int measureResult(const char* text, void* context) {
  return static_cast<GfxRenderer*>(context)->getTextWidth(UI_12_FONT_ID, text);
}
struct LabelMeasure {
  GfxRenderer& renderer;
  int font;
  EpdFontFamily::Style style;
};
int measureLabel(const char* text, void* context) {
  auto& m = *static_cast<LabelMeasure*>(context);
  return m.renderer.getTextWidth(m.font, text, m.style);
}
void drawShort(GfxRenderer& renderer, int font, int x, int y, int width, const char* text,
               EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  char line[256];
  LabelMeasure measure{renderer, font, style};
  const size_t next = nextLine(text, 0, line, sizeof(line) - 4, width, measureLabel, &measure);
  if (text[next]) {
    size_t length = strlen(line);
    memcpy(line + length, "…", 4);
    while (length && measureLabel(line, &measure) > width) {
      size_t previous = 0;
      for (size_t at = 0; at < length;) {
        previous = at;
        at = utf8Step(line, at);
      }
      length = previous;
      memcpy(line + length, "…", 4);
    }
  }
  renderer.drawText(font, x, y, line, true, style);
}
int measureTitle(const char* text, void* context) {
  return static_cast<GfxRenderer*>(context)->getTextWidth(UI_12_FONT_ID, text, EpdFontFamily::BOLD);
}
void drawVoiceStatus(GfxRenderer& renderer, const char* label) {
  int width = 0;
  int scale = 768;
  const auto measure = [&](int size) {
    int sum = 0;
    auto p = reinterpret_cast<const unsigned char*>(label);
    while (*p) {
      int32_t advance = 0;
      int top = 0;
      if (renderer.getCodepointMetrics(UI_12_FONT_ID, utf8NextCodepoint(&p), EpdFontFamily::REGULAR, advance, top))
        sum += (advance * size / 256 + 8) / 16;
    }
    return sum;
  };
  while (scale > 256 && measure(scale) > renderer.getScreenWidth() - 40) scale -= 64;
  width = measure(scale);
  int x = (renderer.getScreenWidth() - width) / 2;
  const int y = renderer.getScreenHeight() / 2;
  auto p = reinterpret_cast<const unsigned char*>(label);
  while (*p)
    x += renderer.drawScaledCodepoint(UI_12_FONT_ID, utf8NextCodepoint(&p), EpdFontFamily::REGULAR, x, y, scale);
}
}  // namespace
VoiceActivity::VoiceActivity(GfxRenderer& r, MappedInputManager& i, String id, bool follow)
    : Activity("MindOSVoice", r, i), id(std::move(id)), follow(follow) {}
void VoiceActivity::onEnter() {
  Activity::onEnter();
  VoiceService::instance().setOverlay(true);
  returnToNotes = follow && !id.isEmpty();
  timeoutSeconds = VoiceService::instance().configSnapshot().resultSeconds;
  note = VoiceService::instance().noteCard(id);
  body = note.state == VoiceState::Done ? std::move(note.body) : VoiceService::instance().content(id);
  itemState = VoiceService::instance().noteState(id);
  if (itemState == VoiceState::Done) {
    RenderLock lock;
    ensureCover();
    ensureBody();
  }
  waitingAt = millis();
  version = VoiceService::instance().changeNumber();
  requestUpdate();
}
void VoiceActivity::onExit() {
  VoiceService::instance().setOverlay(false);
  body = "";
  fullBody.reset();
  fullBodyId = "";
  Activity::onExit();
}
bool VoiceActivity::awaiting() const {
  return itemState == VoiceState::Recording || itemState == VoiceState::Finalizing || itemState == VoiceState::Queued ||
         itemState == VoiceState::Accepted;
}
bool VoiceActivity::preventAutoSleep() { return (awaiting() && !waitExpired) || VoiceService::instance().busy(); }
void VoiceActivity::loop() {
  auto& service = VoiceService::instance();
  const bool recording = service.currentState() == VoiceState::Recording;
  if (returnToNotes && !recording) {
    auto screen = makeUniqueNoThrow<NotesListActivity>(renderer, mappedInput, true);
    if (screen) {
      // The list becomes the destination; any reader saves progress on exit.
      activityManager.replaceActivity(std::move(screen));
      return;
    }
    LOG_ERR("VOICE", "Cannot allocate notes list; keeping result view");
    RenderLock lock;
    returnToNotes = false;
  }
  if (version != service.changeNumber()) {
    RenderLock lock;
    version = service.changeNumber();
    const String latest = service.activeId();
    if (recording || (service.currentState() == VoiceState::Failed && latest.isEmpty())) {
      id = latest;
      follow = true;
      returnToNotes = recording;
      mode = Mode::Result;
      scroll = 0;
      resultAt = 0;
      waitingAt = millis();
      waitExpired = false;
    }
    const String previousTitle = note.title;
    const bool previousLinked = !note.book.title.empty();
    const auto previousCover = note.book.cover;
    const auto previousPath = note.book.path;
    note = service.noteCard(id);
    if (note.book.path == previousPath && !previousCover.empty() && Storage.exists(previousCover.c_str()))
      note.book.cover = previousCover;
    String updated = note.state == VoiceState::Done ? std::move(note.body) : service.content(id);
    const auto updatedState = service.noteState(id);
    if (body != updated || itemState != updatedState) {
      layoutDirty = true;
      body = std::move(updated);
      itemState = updatedState;
      resultAt = awaiting() ? 0 : millis();
      if (!awaiting()) waitExpired = false;
      if (itemState != VoiceState::Done) {
        fullBody.reset();
        fullBodyId = "";
      }
      scroll = 0;
    }
    if (itemState == VoiceState::Done) {
      ensureCover();
      ensureBody();
    }
    if (note.title != previousTitle || previousLinked != !note.book.title.empty()) layoutDirty = true;
    requestUpdate();
    if (recording) {
      mode = Mode::Result;
      scroll = 0;
      resultAt = 0;
    }
  }
  if (layoutDirty || layoutWidth != renderer.getScreenWidth() || layoutHeight != renderer.getScreenHeight()) {
    RenderLock lock;
    layoutDirty = false;
    layoutWidth = renderer.getScreenWidth();
    layoutHeight = renderer.getScreenHeight();
    char line[256];
    size_t at = 0;
    int lines = 0;
    const char* message = shownBody();
    while (message[at]) {
      const size_t next =
          nextLine(message, at, line, sizeof(line), renderer.getScreenWidth() - 40, measureResult, &renderer);
      if (next <= at) break;
      at = next;
      if (++lines % 64 == 0) delay(1);
    }
    const int visible =
        std::max(1, (renderer.getScreenHeight() - bodyTop() - 44) / (renderer.getLineHeight(UI_12_FONT_ID) + 5));
    maxScroll = std::max(0, lines - visible);
    scroll = std::min(scroll, maxScroll);
  }
  if (recording) return;
  if (awaiting() && !waitExpired && millis() - waitingAt >= 600000) {
    RenderLock lock;
    waitExpired = true;
    resultAt = millis();
    requestUpdate();
  }
  if (!awaiting() && !resultAt) resultAt = millis();
  if ((!awaiting() || waitExpired) && follow && mode == Mode::Result && timeoutSeconds &&
      millis() - resultAt > timeoutSeconds * 1000) {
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
      action = (action + 1) % (note.book.title.empty() ? 3 : 4);
    else
      scroll = std::min(maxScroll, scroll + 3);
    requestUpdate();
  });
  navigator.onPrevious([this] {
    RenderLock lock;
    if (mode == Mode::Actions)
      action = (action + (note.book.title.empty() ? 2 : 3)) % (note.book.title.empty() ? 3 : 4);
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
          if (service.retry(id)) {
            waitingAt = millis();
            waitExpired = false;
            itemState = VoiceState::Queued;
            mode = Mode::Result;
          }
        }
        if (action == 2) mode = Mode::DeleteConfirm;
        if (action == 3) {
          if (activityManager.goToVoiceBook(note.book)) return;
          bookMissing = true;
          mode = Mode::Result;
        }
        break;
      case Mode::DeleteConfirm:
        service.remove(id);
        finish();
        return;
    }
    requestUpdate();
  }
}
const char* VoiceActivity::shownBody() const {
  return fullBody ? reinterpret_cast<const char*>(fullBody.get()) : body.c_str();
}
void VoiceActivity::ensureBody() {
  if (fullBody && fullBodyId == id) return;
  auto file = Storage.open(("/mindink/notes/" + id + ".body").c_str());
  if (!file || file.size() > MAX_NOTE_BODY_BYTES) return;
  const size_t size = file.size();
  auto data = HalMemory::allocatePsram(size + 1);
  if (!data || file.read(data.get(), size) != int(size)) {
    body = text::BODY_MEMORY_ERROR;
    return;
  }
  data[size] = 0;
  layoutDirty = true;
  fullBody = std::move(data);
  fullBodyId = id;
}
void VoiceActivity::ensureCover() {
  if (note.book.path.empty() || note.book.title.empty() ||
      (!note.book.cover.empty() && Storage.exists(note.book.cover.c_str())))
    return;
  auto book = makeUniqueNoThrow<Epub>(note.book.path, "/.crosspoint");
  if (book && book->generateThumbBmpFromSource(82)) note.book.cover = book->getThumbBmpPath(82);
}
int VoiceActivity::bodyTop() const {
  int y = 100;
  char line[256];
  size_t at = 0;
  for (int i = 0; i < 3 && note.title[at]; ++i) {
    const size_t next =
        nextLine(note.title.c_str(), at, line, sizeof(line), renderer.getScreenWidth() - 40, measureTitle, &renderer);
    if (next <= at) break;
    at = next;
    y += renderer.getLineHeight(UI_12_FONT_ID) + 4;
  }
  if (!note.book.title.empty()) y += 106;
  return y + 12;
}
void VoiceActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (returnToNotes ||
      (VoiceService::instance().currentState() == VoiceState::Recording && id == VoiceService::instance().activeId())) {
    drawVoiceStatus(renderer, text::RECORDING);
    renderer.displayBuffer();
    return;
  }
  if (mode == Mode::Result && awaiting() && !waitExpired) {
    drawVoiceStatus(renderer, text::PROCESSING);
    const char* detail = itemState == VoiceState::Accepted ? text::ACCEPTED : text::CONNECTING;
    renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2 + 48, detail);
    renderer.displayBuffer();
    return;
  }
  GUI.drawHeader(renderer, Rect{0, 0, renderer.getScreenWidth(), 40}, text::NOTES);
  if (mode == Mode::DeleteConfirm)
    renderer.drawText(UI_10_FONT_ID, 20, 90, text::DELETE_CONFIRM);
  else if (mode == Mode::Actions) {
    const auto& actions = text::ACTIONS;
    for (int i = 0; i < (note.book.title.empty() ? 3 : 4); ++i) {
      if (i == action) renderer.drawRect(16, 74 + i * 42, renderer.getScreenWidth() - 32, 38);
      renderer.drawText(UI_10_FONT_ID, 28, 82 + i * 42, i == 3 ? text::OPEN_BOOK : actions[i]);
    }
  } else {
    renderer.drawText(UI_10_FONT_ID, 20, 50, note.timestamp.c_str());
    drawShort(renderer, UI_10_FONT_ID, 20, 76, renderer.getScreenWidth() - 40, note.category.c_str(),
              EpdFontFamily::BOLD);
    char line[256];
    size_t titleAt = 0;
    int titleY = 100;
    for (int i = 0; i < 3 && note.title[titleAt]; ++i) {
      const size_t next = nextLine(note.title.c_str(), titleAt, line, sizeof(line), renderer.getScreenWidth() - 40,
                                   measureTitle, &renderer);
      if (next <= titleAt) break;
      titleAt = next;
      renderer.drawText(UI_12_FONT_ID, 20, titleY, line, true, EpdFontFamily::BOLD);
      titleY += renderer.getLineHeight(UI_12_FONT_ID) + 4;
    }
    if (!note.book.title.empty()) {
      const int y = titleY + 6;
      renderer.drawRoundedRect(20, y, renderer.getScreenWidth() - 40, 98, 1, 12, true);
      bool coverDrawn = false;
      if (!note.book.cover.empty()) {
        auto file = Storage.open(note.book.cover.c_str());
        if (file) {
          Bitmap bitmap(file);
          if (bitmap.parseHeaders() == BmpReaderError::Ok) coverDrawn = renderer.drawBitmap(bitmap, 28, y + 6, 52, 82);
        }
      }
      if (!coverDrawn) renderer.drawRect(28, y + 6, 52, 82);
      drawShort(renderer, UI_10_FONT_ID, 92, y + 8, renderer.getScreenWidth() - 134, note.book.title.c_str(),
                EpdFontFamily::BOLD);
      drawShort(renderer, UI_10_FONT_ID, 92, y + 32, renderer.getScreenWidth() - 134, note.book.author.c_str());
      const String page = String(text::PAGE_LABEL) + note.book.page;
      renderer.drawText(UI_10_FONT_ID, 92, y + 58, bookMissing ? text::BOOK_MISSING : page.c_str());
    }
    size_t at = 0;
    int row = 0, y = bodyTop();
    const char* message = waitExpired ? text::WAITING_TIMEOUT : shownBody();
    while (message[at] && y < renderer.getScreenHeight() - 45) {
      const size_t next =
          nextLine(message, at, line, sizeof(line), renderer.getScreenWidth() - 40, measureResult, &renderer);
      if (next <= at) break;
      at = next;
      if (++row % 64 == 0) delay(1);
      if (row <= scroll) continue;
      renderer.drawText(UI_12_FONT_ID, 20, y, line);
      y += renderer.getLineHeight(UI_12_FONT_ID) + 5;
    }
    renderer.drawText(UI_10_FONT_ID, 20, renderer.getScreenHeight() - 30, text::STICK_HINT);
  }
  renderer.displayBuffer();
}
void NotesListActivity::reload() {
  auto& service = VoiceService::instance();
  ids = service.notes();
  version = service.changeNumber();
  cachedTop = -1;
}
void NotesListActivity::onEnter() {
  captureWaitAt = millis();
  reload();
  UiListActivity::onEnter();
}
bool NotesListActivity::preventAutoSleep() {
  auto& service = VoiceService::instance();
  const auto state = service.currentState();
  const bool waiting = state == VoiceState::Recording || state == VoiceState::Finalizing ||
                       state == VoiceState::Queued || state == VoiceState::Accepted;
  return service.busy() || (followCapture && waiting && millis() - captureWaitAt < 600000);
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
void NotesListActivity::provideRow(void*, uint16_t index, freeink::ui::ListItem& row) {
  row.label = "";
  row.actionValue = index;
}
void NotesListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(
      freeink::ui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight + 10), 0, 44, 0});
  const auto layout = notesRowLayout(renderer.getLineHeight(UI_10_FONT_ID), renderer.getLineHeight(UI_12_FONT_ID));
  const int smallLine = layout.smallLine, titleLine = layout.titleLine;
  const int dateHeight = layout.dateHeight, pitch = layout.pitch;
  freeink::ui::ListProps props;
  props.rowProvider = provideRow;
  props.count = ids.size();
  props.action = ACTION_ROW;
  props.inputMask = freeink::ui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.rowHeight = pitch;
  props.rowGap = 0;
  props.rowInset = 0;
  props.sidePadding = 0;
  props.rowPaddingY = 0;
  props.scrollIndicatorWidth = 0;
  props.rowStyles.explicitlySet = true;
  syncListViewport(screen, props);
  props.partialTrailingRow = false;
  screen.list(props);
  const auto bounds = screen.body();
  const int visible = std::min(int(cards.size()), int(bounds.height / pitch));
  const int top = nav.top;
  if (cachedTop != top || cachedVisible != visible) {
    for (int i = 0; i < visible && top + i < int(ids.size()); ++i)
      cards[i] = VoiceService::instance().noteCard(ids[top + i], true);
    cachedTop = top;
    cachedVisible = visible;
  }
  if (ids.empty()) renderer.drawCenteredText(UI_10_FONT_ID, bounds.y + 48, text::EMPTY_NOTES);
  static constexpr StrId months[] = {StrId::STR_NOTES_MONTH_1,  StrId::STR_NOTES_MONTH_2,  StrId::STR_NOTES_MONTH_3,
                                     StrId::STR_NOTES_MONTH_4,  StrId::STR_NOTES_MONTH_5,  StrId::STR_NOTES_MONTH_6,
                                     StrId::STR_NOTES_MONTH_7,  StrId::STR_NOTES_MONTH_8,  StrId::STR_NOTES_MONTH_9,
                                     StrId::STR_NOTES_MONTH_10, StrId::STR_NOTES_MONTH_11, StrId::STR_NOTES_MONTH_12};
  const int left = bounds.x + 16, right = bounds.x + bounds.width - 22;
  const int gutter = std::max(64, renderer.getTextWidth(UI_10_FONT_ID, "00:00") + 14);
  const int rule = left + gutter, content = rule + 16, width = right - content;
  for (int i = 0; i < visible && top + i < int(ids.size()); ++i) {
    const auto& card = cards[i];
    const int y = bounds.y + i * pitch;
    const bool selected = top + i == nav.selected;
    if (selected)
      renderer.fillRectDither(left - 4, y + dateHeight - 3, right - left + 8, pitch - dateHeight - 1, Color::LightGray);
    if (!i || strncmp(card.timestamp.c_str(), cards[i - 1].timestamp.c_str(), 10) != 0) {
      char date[64];
      const unsigned month = card.timestamp.length() >= 10 ? atoi(card.timestamp.c_str() + 5) : 0;
      if (month >= 1 && month <= 12)
        snprintf(date, sizeof(date), "%u %s", unsigned(atoi(card.timestamp.c_str() + 8)), I18N.get(months[month - 1]));
      else
        snprintf(date, sizeof(date), "%s", tr(STR_NOTES_NO_DATE));
      drawShort(renderer, UI_10_FONT_ID, left, y, right - left, date, EpdFontFamily::BOLD);
      const int lineX = left + renderer.getTextWidth(UI_10_FONT_ID, date, EpdFontFamily::BOLD) + 16;
      if (lineX < right) renderer.drawLine(lineX, y + smallLine / 2, right, y + smallLine / 2);
    }
    const int rowY = y + dateHeight;
    const char* time = strrchr(card.timestamp.c_str(), ' ');
    drawShort(renderer, UI_10_FONT_ID, left, rowY, gutter - 8, time ? time + 1 : "—");
    drawShort(renderer, UI_10_FONT_ID, content, rowY, width, card.category.c_str());
    char line[256];
    size_t at = 0;
    int titleRows = 0;
    LabelMeasure titleMeasure{renderer, UI_12_FONT_ID, EpdFontFamily::BOLD};
    for (int row = 0; row < 2 && card.title[at]; ++row) {
      const size_t next = nextLine(card.title.c_str(), at, line, sizeof(line), width, measureLabel, &titleMeasure);
      if (next <= at) break;
      at = next;
      if (row == 1 && card.title[at]) {
        const size_t length = strlen(line);
        if (length + 4 < sizeof(line)) memcpy(line + length, "…", 4);
      }
      drawShort(renderer, UI_12_FONT_ID, content, rowY + smallLine + row * titleLine, width, line, EpdFontFamily::BOLD);
      ++titleRows;
    }
    at = 0;
    const int titleBottom = rowY + smallLine + std::max(1, titleRows) * titleLine;
    if (selected) renderer.drawLine(content, titleBottom + 2, right, titleBottom + 2);
    const int bodyY = titleBottom + 8;
    for (int row = 0; row < 2 && card.body[at]; ++row) {
      const size_t next = nextLine(card.body.c_str(), at, line, sizeof(line) - 4, width, measure, &renderer);
      if (next <= at) break;
      at = next;
      if (row == 1 && card.body[at]) memcpy(line + strlen(line), "…", 4);
      drawShort(renderer, UI_10_FONT_ID, content, bodyY + row * smallLine, width, line);
    }
    if (!card.book.title.empty()) {
      renderer.fillRect(content, bodyY + 2 * smallLine + 9, 6, 6);
      char page[32];
      snprintf(page, sizeof(page), tr(STR_NOTES_PAGE_FORMAT), unsigned(card.book.page));
      const int pageWidth = renderer.getTextWidth(UI_10_FONT_ID, page);
      drawShort(renderer, UI_10_FONT_ID, content + 14, bodyY + 2 * smallLine + 3, width - pageWidth - 14,
                card.book.title.c_str());
      if (pageWidth < width) renderer.drawText(UI_10_FONT_ID, right - pageWidth, bodyY + 2 * smallLine + 3, page);
    }
    renderer.drawLine(left, y + pitch - 2, right, y + pitch - 2);
  }
  if (int(ids.size()) > visible && visible > 0) {
    const int railX = bounds.x + bounds.width - 8;
    const int railHeight = visible * pitch;
    renderer.drawLine(railX, bounds.y, railX, bounds.y + railHeight);
    const int thumbHeight = std::max(12, railHeight * visible / int(ids.size()));
    const int thumbY = bounds.y + (railHeight - thumbHeight) * top / std::max(1, int(ids.size()) - visible);
    renderer.fillRect(railX - 2, thumbY, 5, thumbHeight);
  }
}
void NotesListActivity::drawFooter() {
  char position[40];
  const unsigned total = ids.size();
  const unsigned first = total ? unsigned(nav.top + 1) : 0;
  const unsigned last = std::min(total, unsigned(nav.top + std::max(0, int(nav.drawnRows))));
  snprintf(position, sizeof(position), "%02u — %02u / %u", first, last, total);
  renderer.drawText(UI_10_FONT_ID, 16, renderer.getScreenHeight() - 32, position);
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
            value.recordSeconds ? std::to_string(value.recordSeconds) : tr(STR_NOTES_NO_TIMER),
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
          value.recordSeconds >= MAX_RECORD_SECONDS ? 0 : std::min(MAX_RECORD_SECONDS, value.recordSeconds + 10);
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
