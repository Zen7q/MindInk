#pragma once
#include <CrossPointPosition.h>

#include <string>

namespace mindos {
inline bool validVoiceBookPath(const std::string& path) {
  if (path.empty() || path.front() != '/' || path.size() > 1024) return false;
  for (unsigned char c : path)
    if (c < 32 || c == '\\') return false;
  size_t at = 1;
  while (at < path.size()) {
    const size_t end = path.find('/', at);
    const size_t length = (end == std::string::npos ? path.size() : end) - at;
    if ((length == 1 && path[at] == '.') || (length == 2 && path[at] == '.' && path[at + 1] == '.')) return false;
    if (end == std::string::npos) break;
    at = end + 1;
  }
  return true;
}
struct VoiceBook {
  std::string path, cover, title, author;
  CrossPointPosition position{};
  int page = 0;
};
}  // namespace mindos
