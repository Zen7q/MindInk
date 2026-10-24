#pragma once
#include <cstddef>
#include <cstring>
namespace mindos {
// Advance one complete UTF-8 scalar (invalid input consumes one byte).
inline size_t utf8Step(const char* text, size_t at) {
  const unsigned char c = text[at];
  size_t size = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : (c & 0xf8) == 0xf0 ? 4 : 1;
  for (size_t i = 1; i < size; ++i)
    if (!text[at + i] || (static_cast<unsigned char>(text[at + i]) & 0xc0) != 0x80) return at + 1;
  return at + size;
}
inline size_t nextLine(const char* text, size_t start, char* out, size_t capacity, int width,
                       int (*measure)(const char*, void*), void* context) {
  if (!out || capacity == 0) return start;
  out[0] = 0;
  if (capacity < 5 || !text || !measure) return start;
  size_t at = start, end = start, space = start;
  while (text[at] && text[at] != '\n') {
    size_t next = utf8Step(text, at);
    if (next - start >= capacity) break;
    std::memcpy(out, text + start, next - start);
    out[next - start] = 0;
    if (measure(out, context) > width && end > start) break;
    end = next;
    if (text[at] == ' ') space = at;
    at = next;
  }
  if (text[at] && text[at] != '\n' && text[at] != ' ' && space > start) end = space;
  if (end == start && text[start] && text[start] != '\n') end = utf8Step(text, start);
  std::memcpy(out, text + start, end - start);
  out[end - start] = 0;
  if (text[end] == '\n' || text[end] == ' ') ++end;
  return end;
}
inline size_t utf8PrefixBytes(const char* text, size_t limit) {
  size_t at = 0;
  for (size_t count = 0; text[at] && count < limit; ++count) at = utf8Step(text, at);
  return at;
}
}  // namespace mindos
