#include "AboutActivity.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalTiltSensor.h>
#include <esp_mac.h>

#include <cstdio>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

#if !FREEINK_DEVICE_WS397
namespace fui = freeink::ui;

namespace {
enum MenuItem {
  ITEM_DEVICE = 0,
  ITEM_FIRMWARE,
  ITEM_CHIP,
  ITEM_FLASH,
  ITEM_DISPLAY,
  ITEM_RESOLUTION,
  ITEM_TOUCH,
  ITEM_FRONTLIGHT,
  ITEM_RTC,
  ITEM_IMU,
  ITEM_MAC,
};

// Deliberately hardcoded English, exempt from the tr() rule: support reads
// these screenshots across every device language, so the labels must be
// identical on every unit.
const char* const menuNames[AboutActivity::ITEM_COUNT] = {
    "Device", "Firmware",          "Chip",        "Flash", "Display Controller", "Resolution", "Touch", "Frontlight",
    "RTC",    "Tilt Sensor (IMU)", "MAC Address",
};

// Chip part numbers, not user prose — deliberately untranslated.
const char* displayControllerName(const BoardConfig::DisplayController c) {
  switch (c) {
    case BoardConfig::DisplayController::SSD1677:
      return "SSD1677";
    case BoardConfig::DisplayController::UC8253:
      return "UC8253";
    case BoardConfig::DisplayController::ED2208:
      return "ED2208";
    case BoardConfig::DisplayController::LgfxEpd:
      return "LovyanGFX EPD";
    case BoardConfig::DisplayController::IT8951:
      return "IT8951";
    case BoardConfig::DisplayController::UC8279:
      return "UC8279";
    case BoardConfig::DisplayController::UC8179:
      return "UC8179";
    case BoardConfig::DisplayController::UC8279C:
      return "UC8279C";
  }
  return "?";
}

const char* touchControllerName(const BoardConfig::TouchController c) {
  switch (c) {
    case BoardConfig::TouchController::None:
      return nullptr;
    case BoardConfig::TouchController::Chsc6x:
      return "CHSC6X";
    case BoardConfig::TouchController::Gt911:
      return "GT911";
    case BoardConfig::TouchController::Ft5x06:
      return "FT5x06";
    case BoardConfig::TouchController::Ft6336u:
      return "FT6336U";
    case BoardConfig::TouchController::Gslx680:
      return "GSLX680";
  }
  return nullptr;
}
}  // namespace

AboutActivity::AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("About", renderer, mappedInput) {}

const char* AboutActivity::headerTitle() const { return "About"; }

void AboutActivity::onEnter() {
  UiListActivity::onEnter();
  for (int i = 0; i < ITEM_COUNT; i++) {
    rowItems_[i].label = menuNames[i];
    rowItems_[i].actionValue = static_cast<int16_t>(i);
  }

  char buf[32];
  // Hardware and firmware information is fixed after boot; fill it once here.
  // BoardConfig::ACTIVE reflects RUNTIME detection: selectDevice() picked the
  // profile and applyXteinkDisplayController() may have promoted the display
  // controller to the panel actually found on the bus.
  rowValues_[ITEM_DEVICE] = BoardConfig::ACTIVE.name;
  rowValues_[ITEM_FIRMWARE] = CROSSPOINT_VERSION;
  snprintf(buf, sizeof(buf), "%s rev %u", ESP.getChipModel(), static_cast<unsigned>(ESP.getChipRevision()));
  rowValues_[ITEM_CHIP] = buf;
  snprintf(buf, sizeof(buf), "%u MB", static_cast<unsigned>(ESP.getFlashChipSize() / (1024u * 1024u)));
  rowValues_[ITEM_FLASH] = buf;
  rowValues_[ITEM_DISPLAY] = displayControllerName(BoardConfig::ACTIVE.displayController);
  snprintf(buf, sizeof(buf), "%ux%u", static_cast<unsigned>(BoardConfig::ACTIVE.displayWidth),
           static_cast<unsigned>(BoardConfig::ACTIVE.displayHeight));
  rowValues_[ITEM_RESOLUTION] = buf;
  const char* touch = touchControllerName(BoardConfig::ACTIVE.touch.controller);
  rowValues_[ITEM_TOUCH] = touch ? touch : "No";
  rowValues_[ITEM_FRONTLIGHT] = Frontlight.present() ? "Yes" : "No";
  rowValues_[ITEM_RTC] = halClock.isAvailable() ? "Yes" : "No";
  rowValues_[ITEM_IMU] = halTiltSensor.isAvailable() ? "Yes" : "No";
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  rowValues_[ITEM_MAC] = buf;
}

void AboutActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  for (int i = 0; i < ITEM_COUNT; i++) {
    rowItems_[i].value = rowValues_[i].c_str();
  }

  fui::ListProps props;
  props.items = rowItems_;
  props.count = ITEM_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}

#endif
#if FREEINK_DEVICE_WS397
#include "../../../include/config.h"
#include "util/QrUtils.h"
#include "voice_notes/AboutLayout.h"
#include "voice_notes/Branding.h"
#include "voice_notes/Strings.h"
#include "voice_notes/TextWrap.h"
void AboutActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}
void AboutActivity::loop() {
  if (details.isActive()) {
    RenderLock lock;
    details.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    RenderLock lock;
    const char* options[] = {mindos::text::CLOSE};
    details.showMessage(mindos::text::FIRMWARE_BASE, mindos::text::UPSTREAM_CREDIT, options, 1, 0, nullptr);
    requestUpdate();
  }
}
void AboutActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const int width = renderer.getScreenWidth(), height = renderer.getScreenHeight();
  const auto layout = mindos::aboutLayout(width, height);
  GUI.drawHeader(renderer, Rect{0, 0, width, 40}, mindos::text::ABOUT);
  const auto& logo = layout.logo;
  mindos::drawBrand(renderer, logo.x, logo.y, logo.width, logo.height);
  renderer.drawCenteredText(SMALL_FONT_ID, layout.authorY, mindos::text::ABOUT_AUTHOR);
  char info[128];
  snprintf(info, sizeof(info), "MindOS %s", mindos::VERSION);
  renderer.drawCenteredText(UI_12_FONT_ID, layout.versionY, info, true, EpdFontFamily::BOLD);
  renderer.drawCenteredText(SMALL_FONT_ID, layout.boardY, mindos::text::BOARD_NAME);
  snprintf(info, sizeof(info), mindos::text::MEMORY_FORMAT, ESP.getFreeHeap() / 1024, ESP.getFreePsram() / 1024,
           __DATE__);
  renderer.drawCenteredText(SMALL_FONT_ID, layout.memoryY, info);
  for (int index = 0; index < 2; ++index) {
    const auto& card = layout.cards[index];
    renderer.drawRect(card.x, card.y, card.width, card.height);
    const int qrSize = layout.portrait ? std::min(144, card.width - 40) : 104;
    const int qrX = layout.portrait ? card.x + (card.width - qrSize) / 2 : card.x + card.width - qrSize - 16;
    const int qrY = card.y + (layout.portrait ? 104 : 22);
    QrUtils::drawQrCode(renderer, Rect{qrX, qrY, qrSize, qrSize}, index ? mindos::BLOG_URL : mindos::GITHUB_URL);
    const int iconX = layout.portrait ? card.x + (card.width - 32) / 2 : card.x + 16;
    if (index)
      mindos::drawBlog(renderer, iconX, card.y + 16, 32);
    else
      mindos::drawGithub(renderer, iconX, card.y + 16, 32);
    const char* title = index ? mindos::text::BLOG_TITLE : mindos::text::GITHUB_TITLE;
    const char* caption = index ? mindos::text::BLOG_CAPTION : mindos::text::GITHUB_CAPTION;
    const int titleX =
        layout.portrait ? card.x + (card.width - renderer.getTextWidth(UI_10_FONT_ID, title)) / 2 : card.x + 60;
    renderer.drawText(UI_10_FONT_ID, titleX, card.y + (layout.portrait ? 58 : 22), title);
    const int captionX =
        layout.portrait ? card.x + (card.width - renderer.getTextWidth(SMALL_FONT_ID, caption)) / 2 : card.x + 16;
    renderer.drawText(SMALL_FONT_ID, captionX, card.y + (layout.portrait ? 276 : 94), caption);
  }
  const auto& button = layout.details;
  renderer.drawRect(button.x, button.y, button.width, button.height);
  renderer.drawCenteredText(UI_10_FONT_ID, button.y + 8, mindos::text::DETAILS);
  renderer.drawCenteredText(SMALL_FONT_ID, height - 26, mindos::text::ABOUT_HINT);
  details.render(renderer);
  renderer.displayBuffer();
}
#endif
