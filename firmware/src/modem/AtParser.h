#pragma once
#include <cstdio>
#include <cstring>
namespace mindos {
struct AtAction {
  int method = -1, status = 0, bytes = 0;
};
inline bool parseAction(const char* line, AtAction& out) {
  int end = 0;
  const bool found = std::sscanf(line, "+HTTPACTION: %d,%d,%d%n", &out.method, &out.status, &out.bytes, &end) == 3 ||
                     std::sscanf(line, "+HTTPPOSTFILE: %d,%d,%d%n", &out.method, &out.status, &out.bytes, &end) == 3;
  return found && line[end] == 0 && out.method >= 0 && out.method <= 3 && out.status >= 100 && out.status <= 999 &&
         out.bytes >= 0;
}
inline bool terminalError(const char* line) {
  return std::strcmp(line, "ERROR") == 0 || std::strncmp(line, "+CME ERROR:", 11) == 0 ||
         std::strncmp(line, "+CMS ERROR:", 11) == 0;
}
inline bool registered(const char* line) {
  int mode = -1, state = -1, end = 0;
  return std::sscanf(line, "+CEREG: %d,%d%n", &mode, &state, &end) == 2 && (line[end] == 0 || line[end] == ',') &&
         (state == 1 || state == 5);
}
}  // namespace mindos
