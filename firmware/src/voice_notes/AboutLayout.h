#pragma once
#include <algorithm>
namespace mindos {
struct AboutRect {
  int x, y, width, height;
};
struct AboutLayout {
  bool portrait;
  AboutRect logo, cards[2], details;
  int authorY, versionY, boardY, memoryY;
};
inline AboutLayout aboutLayout(int width, int height) {
  const bool tall = height > width;
  const int logoWidth = tall ? 288 : 192;
  const int logoHeight = logoWidth * 142 / 320;
  const int logoTop = tall ? 64 : 48;
  const int top = tall ? 322 : 244;
  const int cardWidth = (width - 72) / 2;
  return {tall,
          {(width - logoWidth) / 2, logoTop, logoWidth, logoHeight},
          {{24, top, cardWidth, tall ? 300 : 132}, {48 + cardWidth, top, cardWidth, tall ? 300 : 132}},
          {24, height - 88, width - 48, 40},
          logoTop + logoHeight + (tall ? 10 : 6),
          logoTop + logoHeight + (tall ? 38 : 28),
          logoTop + logoHeight + (tall ? 68 : 58),
          logoTop + logoHeight + (tall ? 92 : 80)};
}
}  // namespace mindos
