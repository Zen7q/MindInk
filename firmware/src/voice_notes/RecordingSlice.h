#pragma once
#include <HalStorage.h>

#include <algorithm>

#include "Wav.h"

namespace mindos {
// The network worker owns one file and a 44-byte WAV header, independent of recording length.
class RecordingSlice {
  HalFile file;
  uint8_t header[44]{};
  size_t position = 0, length = 0;

 public:
  RecordingSlice(const char* path, uint32_t offset, uint32_t bytes) : file(Storage.open(path)) {
    if (!file || file.size() <= 44) return;
    if (!bytes) {
      length = file.size();
      return;
    }
    if ((offset | bytes) & 1u || offset > file.size() - 44 || bytes > file.size() - 44 - offset ||
        !file.seek(44 + offset))
      return;
    wavHeader(header, bytes);
    length = bytes + 44;
  }
  size_t size() const { return length; }
  bool available() const { return position < length; }
  explicit operator bool() const { return length > 44; }
  int read(void* output, size_t wanted) {
    auto* out = static_cast<uint8_t*>(output);
    wanted = std::min(wanted, length - position);
    size_t count = 0;
    if (header[0] && position < 44) {
      count = std::min(wanted, 44 - position);
      memcpy(out, header + position, count);
    }
    if (count < wanted) {
      const int got = file.read(out + count, wanted - count);
      if (got <= 0) {
        position += count;
        return count ? int(count) : -1;
      }
      count += got;
    }
    position += count;
    return count;
  }
};
}  // namespace mindos
