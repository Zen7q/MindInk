#pragma once

#if CROSSPOINT_WS397_SELFTEST
class GfxRenderer;
class MappedInputManager;
namespace ws397 {
void beginSelfTest(GfxRenderer& renderer, MappedInputManager& input);
void loopSelfTest(GfxRenderer& renderer);
}  // namespace ws397
#endif
