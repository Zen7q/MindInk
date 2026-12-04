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
inline bool simUnavailable(const char* line) {
  if (std::strncmp(line, "+CPIN: ", 7) == 0) {
    const char* status = line + 7;
    return std::strcmp(status, "SIM PIN") == 0 || std::strcmp(status, "SIM PUK") == 0 ||
           std::strcmp(status, "SIM PIN2") == 0 || std::strcmp(status, "SIM PUK2") == 0 ||
           std::strcmp(status, "PH-SIM PIN") == 0 || std::strcmp(status, "PH-NET PIN") == 0;
  }
  int error = -1, end = 0;
  return std::strcmp(line, "+CME ERROR: SIM not inserted") == 0 ||
         (std::sscanf(line, "+CME ERROR: %2d%n", &error, &end) == 1 && line[end] == 0 &&
          ((error >= 5 && error <= 7) || (error >= 10 && error <= 18)));
}
inline bool parseRegistration(const char* line, int& state) {
  int mode = -1, value = -1, end = 0;
  if (std::sscanf(line, "+CEREG: %2d,%2d%n", &mode, &value, &end) != 2 || (line[end] != 0 && line[end] != ',') ||
      mode < 0 || mode > 5 || value < 0 || value > 11)
    return false;
  state = value;
  return true;
}
inline bool registered(const char* line) {
  int state;
  return parseRegistration(line, state) && (state == 1 || state == 5);
}
inline bool parseSignal(const char* line, int& rssi) {
  int value = -1, ber = -1, end = 0;
  if (std::sscanf(line, "+CSQ: %2d,%2d%n", &value, &ber, &end) != 2 || line[end] != 0 || value < 0 ||
      (value > 31 && value != 99) || ber < 0 || (ber > 7 && ber != 99))
    return false;
  rssi = value;
  return true;
}
}  // namespace mindos
