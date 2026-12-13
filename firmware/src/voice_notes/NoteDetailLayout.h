#pragma once
namespace mindos {
struct NoteDetailLayout {
  int timestampY, categoryY, titleY, titleLine, bookY, bodyY, bodyBottom;
};
inline NoteDetailLayout noteDetailLayout(int height, int smallHeight, int titleHeight, int titleRows, bool linked) {
  const int category = 56 + smallHeight + 6;
  const int title = category + smallHeight + 10;
  const int line = titleHeight + 3;
  const int book = title + titleRows * line + 8;
  return {56, category, title, line, book, book + (linked ? smallHeight + 12 : 4), height - 40};
}
}  // namespace mindos
