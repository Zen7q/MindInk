#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "../../src/modem/AtParser.h"
#include "../../src/modem/CellularSignal.h"
#include "../../src/network/ProtectedPaths.h"
#include "../../src/voice_notes/RadioLease.h"
#include "../../src/voice_notes/TextWrap.h"
#include "../../src/voice_notes/VoiceBook.h"
#include "../../src/voice_notes/VoiceQueueOrder.h"
#include "../../src/voice_notes/Wav.h"
int measure(const char* s, void*) {
  int chars = 0;
  for (size_t at = 0; s[at]; at = mindos::utf8Step(s, at)) ++chars;
  return chars;
}
std::vector<std::string> wrap(const char* s, int width) {
  std::vector<std::string> lines;
  char buf[256];
  size_t at = 0;
  while (s[at]) {
    auto next = mindos::nextLine(s, at, buf, sizeof(buf), width, measure, nullptr);
    assert(next > at);
    at = next;
    lines.emplace_back(buf);
  }
  return lines;
}
int main() {
  assert(mindos::voiceNoteTimeKey("2026-11-26T12:34:56+00:00") == 1795696496ULL);
  assert(mindos::voiceNoteTimeKey("2026-11-26T11:00:00+0200") < mindos::voiceNoteTimeKey("2026-11-26T10:00:00+00:00"));
  assert(mindos::voiceNoteTimeKey("2026-11-26T11:00:00+0200") ==
         mindos::voiceNoteTimeKey("2026-11-26T09:00:00.123456Z"));
  assert(mindos::voiceNoteTimeKey("") == 0);
  assert(mindos::voiceNoteTimeKey("not-a-valid-timestamp") == 0);
  assert((mindos::VoiceNoteOrder{0, 0, 20261126000000ULL}.newerThan({0, 99, 20261125000000ULL})));
  // New captures stay first even when FAT timestamps are missing or incorrect.
  assert((mindos::VoiceNoteOrder{2, 0}.newerThan({1, UINT32_MAX})));
  assert((mindos::VoiceNoteOrder{1, 0}.newerThan({0, UINT32_MAX})));
  assert((mindos::VoiceNoteOrder{0, 100}.newerThan({0, 50})));
  assert(!(mindos::VoiceNoteOrder{3, 0}.newerThan({3, 0})));

  assert(mindos::validVoiceBookPath("/Books/Книга..epub"));
  assert(mindos::validVoiceBookPath("/.crosspoint/cache/thumb.bmp"));
  for (const auto& path : {std::string("relative.epub"), std::string("/Books/../private.epub"),
                           std::string("/Books/./book.epub"), std::string("/a\nb.epub"), std::string("/a\0b.epub", 9)})
    assert(!mindos::validVoiceBookPath(path));
  const std::string title = std::string(201, 'x') + "ґ";
  assert(mindos::utf8PrefixBytes(title.c_str(), 200) == 200);
  assert(mindos::utf8PrefixBytes("іїєґ", 3) == 6);
  mindos::RadioLease radio;
  assert(radio.acquireBackground());
  assert(!radio.requestForeground());
  radio.releaseBackground();
  assert(radio.requestForeground());
  assert(!radio.acquireBackground());
  radio.allowBackground();
  assert(radio.acquireBackground());
  radio.releaseBackground();
  auto lines = wrap("Нотатка і ї є ґ", 9);
  assert(lines.size() == 2 && lines[0] == "Нотатка і" && lines[1] == "ї є ґ");
  lines = wrap("one\n\ntwo", 20);
  assert(lines.size() == 3 && lines[1].empty());
  lines = wrap("superlongunbreakableword", 5);
  for (auto& line : lines) assert(line.size() <= 5);
  lines = wrap("🙂🙂🙂", 1);
  assert(lines.size() == 3 && lines[0] == "🙂");
  lines = wrap("bad\xff UTF8", 3);
  assert(!lines.empty());
  char small[2] = {1, 1};
  assert(mindos::nextLine("ґ", 0, small, 2, 3, measure, nullptr) == 0 && small[0] == 0);
  uint8_t wav[44];
  mindos::wavHeader(wav, 1920000);
  assert(std::string(reinterpret_cast<char*>(wav), 4) == "RIFF");
  assert(wav[22] == 1 && wav[34] == 16 && wav[40] == 0 && wav[41] == 0x4c && wav[42] == 0x1d);
  mindos::AtAction action;
  assert(mindos::parseAction("+HTTPACTION: 1,202,71", action) && action.status == 202 && action.bytes == 71);
  assert(!mindos::parseAction("+HTTPACTION: 1,202,71trailing", action));
  assert(!mindos::parseAction("+HTTPACTION: 1,202,-1", action));
  assert(mindos::terminalError("+CME ERROR: 10") && !mindos::terminalError("ERRORS"));
  assert(mindos::registered("+CEREG: 0,1") && mindos::registered("+CEREG: 2,5,\"01\""));
  assert(!mindos::registered("+CEREG: 0,2") && !mindos::registered("+CEREG: 0,11"));
  int rssi = -1;
  assert(mindos::parseSignal("+CSQ: 24,99", rssi) && rssi == 24);
  for (const char* invalid : {"+CSQ: 24,99x", "+CSQ: 32,0", "+CSQ: 24,8", "+CSQ: 240,7", "+CSQ: 24", "OK"}) {
    assert(!mindos::parseSignal(invalid, rssi) && rssi == 24);
  }
  using mindos::CellularSignal;
  using mindos::signalFromRssi;
  assert(signalFromRssi(-1) == CellularSignal::Unavailable);
  assert(signalFromRssi(0) == CellularSignal::Empty && signalFromRssi(99) == CellularSignal::Empty);
  assert(signalFromRssi(1) == CellularSignal::One && signalFromRssi(7) == CellularSignal::One);
  assert(signalFromRssi(8) == CellularSignal::Two && signalFromRssi(15) == CellularSignal::Two);
  assert(signalFromRssi(16) == CellularSignal::Three && signalFromRssi(23) == CellularSignal::Three);
  assert(signalFromRssi(24) == CellularSignal::Four && signalFromRssi(31) == CellularSignal::Four);
  int registration = -1;
  assert(mindos::parseRegistration("+CEREG: 0,2", registration) && registration == 2);
  assert(mindos::parseRegistration("+CEREG: 0,11", registration) && registration == 11);
  assert(!mindos::parseRegistration("+CEREG: 5", registration) && registration == 11);
  for (auto path : {"/mindink/config.json", "/MINDINK/notes/x.wav", "//./mindink/settings.json",
                    "/foo/../mindink/config.json", "/mindink./config.json", "/MINDIN~1/CONFIG.JSON"})
    assert(protectedpaths::isSensitivePath(path));
  assert(!protectedpaths::isSensitivePath("/books/test.epub"));
}
