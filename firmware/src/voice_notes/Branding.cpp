#if FREEINK_DEVICE_WS397
#include "Branding.h"

#include "BrandAssets.h"
namespace mindos {
namespace {
void mono(const GfxRenderer& renderer, const uint8_t* image, int sourceWidth, int sourceHeight, int x, int y, int width,
          int height) {
  const int stride = (sourceWidth + 7) / 8;
  for (int dy = 0; dy < height; ++dy)
    for (int dx = 0; dx < width; ++dx) {
      const int sx = dx * sourceWidth / width, sy = dy * sourceHeight / height;
      if (!(image[sy * stride + (sx >> 3)] & (0x80 >> (sx & 7)))) renderer.drawPixel(x + dx, y + dy, true);
    }
}
}  // namespace
void drawBrand(const GfxRenderer& r, int x, int y, int width, int height) {
  mono(r, MindInkLogo, MindInkLogoWidth, MindInkLogoHeight, x, y, width, height);
}
void drawBlog(const GfxRenderer& r, int x, int y, int size) { mono(r, BlogIcon, 64, 64, x, y, size, size); }
void drawGithub(const GfxRenderer& r, int x, int y, int size) { mono(r, GithubIcon, 64, 64, x, y, size, size); }
}  // namespace mindos

#endif
