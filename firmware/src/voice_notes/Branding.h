#pragma once
#include <GfxRenderer.h>
namespace mindos {
void drawBrand(const GfxRenderer& renderer, int x, int y, int width = 320, int height = 142);
void drawBlog(const GfxRenderer& renderer, int x, int y, int size = 64);
void drawGithub(const GfxRenderer& renderer, int x, int y, int size = 64);
}  // namespace mindos
