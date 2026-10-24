#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "voice_notes/VoiceQueueOrder.h"
int main() {
  std::vector<std::string> ids{"a", "b", "c"};
  assert(mindos::nextVoiceQueueStart(ids, "") == 0);
  assert(mindos::nextVoiceQueueStart(ids, "a") == 1);
  assert(mindos::nextVoiceQueueStart(ids, "b") == 2);
  assert(mindos::nextVoiceQueueStart(ids, "c") == 0);
  assert(mindos::nextVoiceQueueStart(ids, "deleted") == 0);
  std::string last;
  for (int i = 0; i < 12; ++i) {
    const size_t at = mindos::nextVoiceQueueStart(ids, last.c_str());
    assert(at == size_t(i % 3));  // Pending first job cannot starve uploads b/c.
    last = ids[at];
  }
  ids.erase(ids.begin());
  assert(mindos::nextVoiceQueueStart(ids, "a") == 0);
  assert(mindos::nextVoiceQueueStart(ids, "b") == 1);
  ids.clear();
  assert(mindos::nextVoiceQueueStart(ids, "a") == 0);
  ids.push_back("only");
  assert(mindos::nextVoiceQueueStart(ids, "only") == 0);
  std::puts("Queue fairness: pending jobs, wrap, deletion, empty and single-entry cases passed");
}
