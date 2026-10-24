#pragma once
#include <cstddef>
#include <cstring>

namespace mindos {
// Resume after the last attempted ID, including when the previous job is pending.
template <typename Entries>
size_t nextVoiceQueueStart(const Entries& entries, const char* lastAttempt) {
  for (size_t i = 0; i < entries.size(); ++i)
    if (std::strcmp(entries[i].c_str(), lastAttempt) == 0) return (i + 1) % entries.size();
  return 0;
}
}  // namespace mindos
