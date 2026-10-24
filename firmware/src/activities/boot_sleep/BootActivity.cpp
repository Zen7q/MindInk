#if FREEINK_DEVICE_WS397
#include "voice_notes/Branding.h"
#endif
#include <GfxRenderer.h>
#include <I18n.h>

#include "BootActivity.h"
#include "fontIds.h"
#include "images/Logo120.h"

void BootActivity::onEnter() {
  Activity::onEnter();

  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();
#if FREEINK_DEVICE_WS397
  mindos::drawBrand(renderer, (pageWidth - 320) / 2, (pageHeight - 142) / 2);
#else
  renderer.drawImage(Logo120, (pageWidth - 120) / 2, (pageHeight - 120) / 2, 120, 120);
#endif
#if !FREEINK_DEVICE_WS397
  renderer.drawCenteredText(UI_10_FONT_ID, pageHeight / 2 + 70, tr(STR_CROSSPOINT), true, EpdFontFamily::BOLD);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight / 2 + 95, tr(STR_BOOTING));
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, CROSSPOINT_VERSION);
#endif
  renderer.displayBuffer();
}
