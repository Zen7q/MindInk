#include <cassert>
#include <cstdio>

#include "../../src/voice_notes/AboutLayout.h"
int main() {
  for (auto size : {std::pair<int, int>{480, 800}, {800, 480}}) {
    const auto layout = mindos::aboutLayout(size.first, size.second);
    auto inside = [&](mindos::AboutRect r) {
      assert(r.x >= 0 && r.y >= 40 && r.width > 0 && r.height > 0 && r.x + r.width <= size.first &&
             r.y + r.height <= size.second);
    };
    inside(layout.logo);
    inside(layout.cards[0]);
    inside(layout.cards[1]);
    inside(layout.details);
    assert(layout.logo.y + layout.logo.height < layout.authorY);
    assert(layout.authorY + 16 < layout.versionY);
    assert(layout.versionY + 24 < layout.boardY);
    assert(layout.boardY + 16 < layout.memoryY);
    assert(layout.memoryY + 16 < layout.cards[0].y);
    assert(layout.cards[0].x + layout.cards[0].width < layout.cards[1].x);
    assert(layout.cards[0].y + layout.cards[0].height < layout.details.y);
    std::printf("%d %d %d %d %d %d %d %d %d %d %d %d\n", size.first, size.second, layout.logo.x, layout.logo.y,
                layout.logo.width, layout.logo.height, layout.cards[0].y, layout.cards[0].width, layout.cards[0].height,
                layout.versionY, layout.boardY, layout.memoryY);
  }
}
