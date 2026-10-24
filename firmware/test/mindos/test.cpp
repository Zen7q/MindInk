#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "../../src/modem/AtParser.h"
#include "../../src/network/ProtectedPaths.h"
#include "../../src/voice_notes/RadioLease.h"
#include "../../src/voice_notes/TextWrap.h"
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
  for (auto path : {"/mindink/config.json", "/MINDINK/notes/x.wav", "//./mindink/settings.json",
                    "/foo/../mindink/config.json", "/mindink./config.json", "/MINDIN~1/CONFIG.JSON"})
    assert(protectedpaths::isSensitivePath(path));
  assert(!protectedpaths::isSensitivePath("/books/test.epub"));
}
