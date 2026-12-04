#pragma once
#include <HalVoiceAudio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <atomic>
#include <vector>

#include "RadioLease.h"
#include "VoiceBook.h"
#include "VoiceConfig.h"
class GfxRenderer;
class MappedInputManager;
namespace mindos {
enum class VoiceState : uint8_t { Idle, Recording, Finalizing, Queued, Accepted, Done, Failed, Discarded };
struct NoteCard {
  String timestamp, category, title, body;
  VoiceBook book;
  VoiceState state = VoiceState::Idle;
};
class VoiceService {
  HalVoiceAudio audio;
  RadioLease radio;
  TaskHandle_t captureTask = nullptr, networkTask = nullptr;
  std::atomic<bool> stopCapture{false}, captureFinished{false}, cancelNetwork{false}, stopping{false},
      networkBusy{false};
  std::atomic<VoiceState> state{VoiceState::Idle};
  portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
  char active[33] = {};
  bool initialized = false, held = false, consumedHold = false;
  std::atomic<bool> overlayActive{false};
  uint32_t revision = 0;
  std::atomic<uint32_t> configVersion{0};
  std::atomic<uint32_t> changed{0};
  std::atomic<uint32_t> nextRetry{0};
  std::atomic<bool> networkStopped{true};
  SemaphoreHandle_t configMutex = nullptr;
  const char* startError = nullptr;
  std::atomic<unsigned> requestedAction{0};
  char actionId[33] = {};
  unsigned failures = 0;
  static void captureEntry(void* self);
  static void networkEntry(void* self);
  void capture();
  void network();
  void update(const String& id, VoiceState value);
  bool beginRecord();

 public:
  VoiceConfig config;
  static VoiceService& instance();
  void tick(GfxRenderer&, MappedInputManager&);
  bool prepareForSleep();
  bool beforeScreenChange(bool backgroundAllowed, bool exclusiveStorage);
  bool busy() const { return captureTask || networkBusy.load(); }
  VoiceState currentState() const { return state.load(); }
  String activeId();
  String content(const String& id);
  VoiceState noteState(const String& id);
  NoteCard noteCard(const String& id, bool preview = false);
  std::vector<String> notes();
  bool remove(const String& id);
  bool retry(const String& id);
  VoiceConfig configSnapshot();
  bool applySettings(const VoiceConfig& value);
  void setOverlay(bool value) { overlayActive = value; }
  uint32_t changeNumber() const { return changed.load(); }
};
}  // namespace mindos
