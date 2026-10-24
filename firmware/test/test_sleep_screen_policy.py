"""Compile the real decision method for both profiles and test all sleep modes."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class SleepScreenPolicyTest(unittest.TestCase):
    def test_selected_mode_and_legacy_timeout(self):
        compiler = shutil.which("clang++") or shutil.which("c++")
        if not compiler:
            self.skipTest("A host C++ compiler is required")
        header = (ROOT / "src/CrossPointSettings.h").read_text()
        implementation = (ROOT / "src/CrossPointSettings.cpp").read_text()
        enums = []
        for name in ("SLEEP_SCREEN_MODE", "QUICK_RESUME_SLEEP_SCREEN"):
            match = re.search(r"enum " + name + r"\s*\{.*?\};", header, re.S)
            self.assertIsNotNone(match)
            enums.append(match.group())
        method = re.search(
            r"bool CrossPointSettings::shouldUseQuickResumeSleep\([^)]*\) const \{.*?\n\}",
            implementation, re.S,
        )
        self.assertIsNotNone(method)
        source = """
#include <cassert>
#include <cstdint>
class CrossPointSettings {
 public:
""" + "\n".join(enums) + """
 uint8_t sleepScreen = DARK;
 uint8_t quickResumeSleepScreen = QUICK_RESUME_NEVER;
 bool shouldUseQuickResumeSleep(bool fromTimeout) const;
};
""" + method.group() + """
int main() {
 static_assert(CrossPointSettings::DARK == 0 && CrossPointSettings::LIGHT == 1 &&
               CrossPointSettings::CUSTOM == 2 && CrossPointSettings::COVER == 3 &&
               CrossPointSettings::COVER_CUSTOM == 4 && CrossPointSettings::BLANK == 5 &&
               CrossPointSettings::QUICK_RESUME == 6 && CrossPointSettings::TRANSPARENT_CUSTOM == 7 &&
               CrossPointSettings::COVER_TRANSPARENT == 8);
#if FREEINK_DEVICE_WS397
 static_assert(CrossPointSettings::AUTO_IMAGE == 9 && CrossPointSettings::SLEEP_SCREEN_MODE_COUNT == 10);
#else
 static_assert(CrossPointSettings::SLEEP_SCREEN_MODE_COUNT == 9);
#endif
 CrossPointSettings settings;
 for (int mode = 0; mode < CrossPointSettings::SLEEP_SCREEN_MODE_COUNT; ++mode) {
  for (int timeoutEnabled = 0; timeoutEnabled < 2; ++timeoutEnabled) {
   for (int fromTimeout = 0; fromTimeout < 2; ++fromTimeout) {
    settings.sleepScreen = mode;
    settings.quickResumeSleepScreen = timeoutEnabled;
    bool expected = mode == CrossPointSettings::QUICK_RESUME;
#if !FREEINK_DEVICE_WS397
    expected = expected || (timeoutEnabled && fromTimeout);
#endif
    assert(settings.shouldUseQuickResumeSleep(fromTimeout) == expected);
   }
  }
 }
}
"""
        with tempfile.TemporaryDirectory(prefix="mindos-sleep-policy-") as temp:
            cpp = Path(temp) / "policy.cpp"
            cpp.write_text(source)
            for ws397 in (0, 1):
                with self.subTest(ws397=ws397):
                    binary = Path(temp) / f"policy-{ws397}"
                    subprocess.run([
                        compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", f"-DFREEINK_DEVICE_WS397={ws397}",
                        str(cpp), "-o", str(binary),
                    ], check=True)
                    subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
