#pragma once
namespace mindos {
struct NotesRowLayout {
  int smallLine, titleLine, dateHeight, pitch;
};
inline NotesRowLayout notesRowLayout(int smallHeight, int titleHeight) {
  const int small = smallHeight + 1, title = titleHeight + 1;
  const int date = small + 4;
  // Category, two title lines, two preview lines and a book line fit without shrinking fonts.
  return {small, title, date, date + small * 4 + title * 2 + 14};
}
}  // namespace mindos
