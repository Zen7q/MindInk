"""Exercise production journal geometry with the real shared viewport state."""

import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = r"""
#include <cassert>
#include <initializer_list>
#include <utility>
#include <components/lists/list.h>
#include "NotesLayout.h"
#include "NoteDetailLayout.h"
int main() {
  for (int height : {480, 800}) {
    const int maximum = height == 800 ? 3 : 2;
    for (int rows = 1; rows <= maximum; ++rows) {
      const int titleHeight = height == 800 ? 51 : 29;
      const auto plain = mindos::noteDetailLayout(height, 24, titleHeight, rows, false);
      const auto linked = mindos::noteDetailLayout(height, 24, titleHeight, rows, true);
      assert(plain.timestampY + 24 < plain.categoryY);
      assert(plain.categoryY + 24 < plain.titleY);
      assert(linked.titleY + rows*linked.titleLine <= linked.bookY);
      assert(linked.bookY + 24 < linked.bodyY);
      assert(plain.bodyY < linked.bodyY && linked.bodyY + 2*34 <= linked.bodyBottom);
      for (const auto layout : {plain, linked}) {
        const int visible = (layout.bodyBottom - layout.bodyY + 5) / 34;
        assert(visible >= 2);
        assert(layout.bodyY + (visible-1)*34 + 29 <= layout.bodyBottom);
        assert(layout.bodyY + visible*34 + 29 > layout.bodyBottom);
      }
    }
  }
  // Shipping Ubuntu 10/12 advanceY values, across all current theme top paddings.
  const auto row = mindos::notesRowLayout(24, 29);
  for (int top : {5, 10, 13}) {
    const int height = 800 - top - 84 - 10 - 44;
    assert(height / row.pitch == 3);
    freeink::ui::ListNav nav;
    freeink::ui::ListProps props;
    props.partialTrailingRow = false;
    nav.reset();
    nav.syncToProps({0, 0, 480, static_cast<int16_t>(height)}, row.pitch, 0, 8, props);
    assert(nav.visibleRows == 3);
    nav.onListRendered(0, 3, true);
    nav.requestSelection(3);
    nav.syncToProps({0, 0, 480, static_cast<int16_t>(height)}, row.pitch, 0, 8, props);
    assert(nav.selected == 3 && nav.top <= 3 && nav.top + 3 > 3);
  }
  for (auto metrics : {std::pair<int,int>{24,29}, {28,34}}) {
    const auto r = mindos::notesRowLayout(metrics.first, metrics.second);
    for (int titleRows : {1, 2}) {
      const int titleBottom = r.dateHeight + r.smallLine + titleRows*r.titleLine;
      const int underline = titleBottom + 2;
      const int bodyY = titleBottom + 8;
      const int bookBottom = bodyY + 2*r.smallLine + 3 + metrics.first;
      assert(underline < bodyY);
      assert(bookBottom <= r.pitch - 4);
      assert((480-13-84-10-44) / r.pitch >= 1); // Both landscape orientations retain a complete row.
    }
  }
}
"""
with tempfile.TemporaryDirectory(prefix="mindink-notes-layout-") as temp:
    cpp, executable = Path(temp) / "layout.cpp", Path(temp) / "layout"
    cpp.write_text(source)
    subprocess.run(
        [
            "clang++",
            "-std=c++17",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-fsanitize=address,undefined",
            "-I" + str(root / "src/voice_notes"),
            "-I" + str(root / "freeink-sdk/libs/ui/FreeInkUI/include"),
            str(root / "freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp"),
            str(cpp),
            "-o",
            str(executable),
        ],
        check=True,
    )
    subprocess.run([str(executable)], check=True)
print(
    "PASS: three portrait rows, viewport selection follow, one/two-line titles and book/footer bounds"
)
