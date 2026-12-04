#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace mindos {
struct VoiceNoteOrder {
  uint32_t sequence = 0, modified = 0;
  uint64_t recordedTime = 0;
  bool newerThan(const VoiceNoteOrder& other) const {
    if (sequence != other.sequence) return sequence > other.sequence;
    if (recordedTime != other.recordedTime) return recordedTime > other.recordedTime;
    return modified > other.modified;
  }
};
// Parse RTC (+HHMM) and server (+HH:MM / Z) timestamps into a common UTC key.
inline uint64_t voiceNoteTimeKey(const char* text) {
  if (!text || std::strlen(text) < 20) return 0;
  const auto number = [text](size_t at, size_t digits) {
    int value = 0;
    for (size_t i = 0; i < digits; ++i) {
      if (text[at + i] < '0' || text[at + i] > '9') return -1;
      value = value * 10 + text[at + i] - '0';
    }
    return value;
  };
  int year = number(0, 4), month = number(5, 2), day = number(8, 2);
  const int hour = number(11, 2), minute = number(14, 2), second = number(17, 2);
  if (text[4] != '-' || text[7] != '-' || text[10] != 'T' || text[13] != ':' || text[16] != ':' || year < 1970 ||
      month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
      second < 0 || second > 59)
    return 0;
  size_t zone = 19;
  if (text[zone] == '.') {
    ++zone;
    while (text[zone] >= '0' && text[zone] <= '9') ++zone;
  }
  int offset = 0;
  if (text[zone] != 'Z') {
    if ((text[zone] != '+' && text[zone] != '-') || std::strlen(text + zone) < 5) return 0;
    const int hours = number(zone + 1, 2);
    const size_t minutesAt = zone + (text[zone + 3] == ':' ? 4 : 3);
    if (std::strlen(text + minutesAt) < 2) return 0;
    const int minutes = number(minutesAt, 2);
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59) return 0;
    offset = (hours * 60 + minutes) * (text[zone] == '-' ? -1 : 1);
  }
  year -= month <= 2;
  const int era = year / 400;
  const unsigned yoe = static_cast<unsigned>(year - era * 400);
  const unsigned doy = (153u * static_cast<unsigned>(month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const int64_t days = static_cast<int64_t>(era) * 146097 + doe - 719468;
  const int64_t epoch = days * 86400 + hour * 3600 + minute * 60 + second - offset * 60;
  return epoch > 0 ? static_cast<uint64_t>(epoch) : 0;
}
// Resume after the last attempted ID, including when the previous job is pending.
template <typename Entries>
size_t nextVoiceQueueStart(const Entries& entries, const char* lastAttempt) {
  for (size_t i = 0; i < entries.size(); ++i)
    if (std::strcmp(entries[i].c_str(), lastAttempt) == 0) return (i + 1) % entries.size();
  return 0;
}
}  // namespace mindos
