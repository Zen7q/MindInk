#pragma once
#include <driver/i2s_std.h>
#include <es8311.h>

#include <atomic>
// begin/end run on loopTask under RenderLock; the capture worker only calls read().
class HalVoiceAudio {
  i2s_chan_handle_t rx = nullptr;
  es8311_handle_t codec = nullptr;
  std::atomic<bool> overflow{false};
  static bool IRAM_ATTR onOverflow(i2s_chan_handle_t, i2s_event_data_t*, void* context);

 public:
  bool begin(unsigned gain, unsigned volume);
  int read(void* output, size_t bytes);
  void end();
  bool droppedFrames() const { return overflow.load(); }
};
