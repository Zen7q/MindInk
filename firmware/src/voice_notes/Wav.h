#pragma once
#include <cstdint>
#include <cstring>
namespace mindos {
inline void wavHeader(uint8_t* out, uint32_t size) {
  std::memset(out, 0, 44);
  auto put16 = [&](int i, uint16_t v) {
    out[i] = v;
    out[i + 1] = v >> 8;
  };
  auto put32 = [&](int i, uint32_t v) {
    for (int j = 0; j < 4; ++j) out[i + j] = v >> (8 * j);
  };
  std::memcpy(out, "RIFF", 4);
  put32(4, size + 36);
  std::memcpy(out + 8, "WAVEfmt ", 8);
  put32(16, 16);
  put16(20, 1);
  put16(22, 1);
  put32(24, 16000);
  put32(28, 32000);
  put16(32, 2);
  put16(34, 16);
  std::memcpy(out + 36, "data", 4);
  put32(40, size);
}
}  // namespace mindos
