# Our changes versus upstream

Comparison: `git diff a585ccbb9cbb6d2c54e8275fc004e70c19210da5..fc85edc`, branch `waveshare-3.97-port`. The base is recorded in `ports/ws397/upstream-revision.txt`; SDK pin `e67e889117a99f709f37c180af1a4bcc6e72e0ef` is unchanged. This is a local pinned comparison, not a claim that current upstream has no subsequent changes. The twelve internals documents are new uncommitted audit output and are intentionally outside this historical port diff.

## Commit boundary

| Commit | Purpose from log / contents |
|---|---|
| `9944c96` | `feat: port reader to Waveshare 3.97`: board environment, HAL controls/sleep, menu/keyboard/defaults, diagnostics, preparation/test content |
| `596602f` | `docs: add Waveshare tests and port notes`: validation and maintenance evidence |
| `fc85edc` | `docs: record Waveshare flash and first boot`: authorized USB flash/no-card boot measurements |

The complete diff has30 changed/added paths,1042 inserted lines and12 deleted lines, plus the binary font addition (git's line statistics do not count binary contents). The SDK gitlink is not changed. Source evidence for each row is the actual diff for that path plus the named functions below.

## Every changed or added file

"Restore base" means reverting that file's port hunks to the pinned base; "remove new" means the path did not exist there. These describe a **future coordinated reversal**, not commands executed during this audit. Removing a new HAL header while includes remain will break compilation.

| File | What / why | Reversal and dependencies |
|---|---|---|
| `.gitignore` | Adds `/logs/` and `/dist/` for local evidence/packages | Restore base ignores if desired; does not delete generated files |
| `PORT_NOTES.md` | Sources, corrected pin/PWR facts, port behavior and hardware TODOs | Remove new documentation; no firmware effect |
| `boards/waveshare_epaper_397.json` | Dedicated S3 N16R8/PSRAM/USB/flash board definition | Remove new only after disabling/replacing WS environments |
| `platformio.ini` | Includes `platformio.ws397.ini` before optional local overrides | Restore include list together with environment removal |
| `platformio.ws397.ini` | Adds normal/self-test environments, WS device flag, PSRAM/native-SDMMC, version/log flags | Remove new; adjust root include. Existing upstream board environments otherwise unchanged |
| `lib/hal/Ws397Board.h` | Board-owned configure/PWR/battery/memory/sleep interface, self-test event API | Remove new with call sites, including normal and diagnostic entry points |
| `lib/hal/Ws397Board.cpp` | Overrides stock BOOT input pins; leaves reserved pins inputs; enables/acknowledges PMIC edge, logs reserved PWR, samples battery, logs memory, arms GPIO5 wake and floats reset | Remove new only after reverting HAL/main consumers; otherwise board loses required custom controls/wake |
| `lib/hal/Ws397ButtonState.h` | Pure classifier: short Confirm,700 ms Back, one-frame edges, wake contact suppression, direction held-time accounting | Remove new with HalGPIO member/branch changes; stock SDK uses different controls |
| `lib/hal/HalGPIO.h` | Conditional classifier include/member | Restore base with HalGPIO.cpp changes |
| `lib/hal/HalGPIO.cpp` | `begin` applies WS input/PWR setup; `update` feeds physical snapshot and polls PWR; event/held/raw-input methods expose classifier | Restore base; returns to SDK profile's BOOT Back/power and vertical UP/DOWN behavior for WS unless profile is separately changed |
| `lib/hal/HalPowerManager.h` | WS-only menu-sleep request/take flag | Restore base together with reader Sleep action and main-loop dispatch |
| `lib/hal/HalPowerManager.cpp` | Includes board HAL and invokes `sleepWithStickWake` after generic shutdown | Restore base; loses custom center wake and reset-pad treatment |
| `src/CrossPointSettings.h` | WS new-install defaults: Quick Resume and10-page refresh instead of Dark/15 | Restore ternaries to base defaults; existing saved JSON still overrides defaults until deliberately changed |
| `src/main.cpp` | Includes board/self-test; no-card diagnostic route; exempts WS USB cold boot from immediate sleep; logs memory; branches diagnostic loop; consumes menu Sleep on main loop | Restore these hunks together with all self-test/menu consumers; removal of USB exemption changes post-flash/USB boot behavior |
| `src/network/FirmwareBoardTag.cpp` | Defines `ws397` tag before generic board cases | Restore base only with WS environment retirement or deliberate identity replacement; wrong/unknown tag weakens update compatibility |
| `src/activities/reader/EpubReaderMenuActivity.h` | WS-only SLEEP action and capacity20 versus19 | Restore with menu cpp and reader action; keep capacities synchronized |
| `src/activities/reader/EpubReaderMenuActivity.cpp` | Adds Sleep item after text settings | Restore with enum/action handler; otherwise may leave unreachable/dead action |
| `src/activities/reader/EpubReaderActivity.cpp` | Adds HAL power include and SLEEP case: synchronously repaint reader then request main-loop sleep | Restore with menu/main changes; repaint is needed so Quick Resume retains book rather than menu |
| `src/activities/util/KeyboardEntryActivity.cpp` | WS `moveSelectionCol` crosses row boundaries so two rocker directions reach all keys/OK | Restore base row-local wrap; stick-only users can lose access to other keyboard rows |
| `lib/I18n/translations/english.yaml` | Adds16 self-test strings, including placeholders/battery/RTC/key/refresh labels | Remove those keys only after removing self-test references; generated outputs follow generator, not manual edits |
| `src/ports/Ws397SelfTest.h` | Conditional self-test entry functions | Remove new with main includes/branches and cpp |
| `src/ports/Ws397SelfTest.cpp` | ActivityManager-owned diagnostic Activity: exclusive temporary SD test, battery/RTC/memory/key reporting and periodic FULL/FAST display | Remove new with main build branches; adds no task/framebuffer and preserves a pre-existing test file |
| `test/ws397/Ws397ButtonStateTest.cpp` | Standalone assertion test for boundaries, wake suppression, one-shot holds, directions, timer wrap and stale held duration | Remove new test if classifier removed; root CMake currently does not invoke it |
| `scripts/ws397_prepare_sd.py` | Creates original Ukrainian EPUB/TXT/cover/image fixtures, checks bundled font cmap and stages Books/fonts/licence | Remove new script; does not touch physical card itself; generated dist remains outside tracked source |
| `ports/ws397/fonts/NotoSerif-Regular.ttf` | Bundled Cyrillic-capable SD font, not a new built-in firmware font array | Remove with preparation script/copy documentation adjustments; source font not code text; retain licence with any redistributed copy |
| `ports/ws397/fonts/OFL.txt` | Noto font SIL OFL1.1 attribution/licence | Remove only if font copies are removed from this package; do not drop licence while shipping font |
| `ports/ws397/upstream-revision.txt` | Records application base and SDK pin | Remove new record only if preserving provenance elsewhere |
| `ports/ws397/README.md` | Build/flash/card/controls/checklist instructions | Remove new documentation; note stale cpfont-only statement identified in [10](10_OPEN_QUESTIONS.md) |
| `ports/ws397/VALIDATION.md` | Prior host builds/tests/reviews, sizes and explicit limits | Remove new evidence record; does not invalidate or rerun historical checks |
| `ports/ws397/FLASH_RESULT.md` | Prior authorized flash, no-card boot, PWR/RTC/IMU/BUSY and memory observations | Remove new evidence record; it never establishes full reading/sleep validation |

## Why the design stayed in this fork

The SDK already contained WS397 panel/PMIC/SDMMC/RTC support. Our distinct requirement was replacing its BOOT-based input/wake policy with a three-contact rocker and reserving PWR. `Ws397Board::configure` mutates only the runtime input profile; existing buses/display profile remain pinned. Small WS compile branches in HAL, boot, menu, keyboard and defaults are the recurring merge surface. No audio, modem, recording backend, new generic task or new reader cache expansion was introduced.

The earlier human authorization accepted the HAL control/sleep design, unchanged SDK and local commits (`VALIDATION.md:Independent review`). That authorization belongs to the port work; these documentation files were not committed during the audit. No push/PR was created.

## Coordinated rollback choices

To retire only diagnostics, remove the self-test environment, main diagnostic branches, its source/interface,16 labels and standalone test only if no longer needed; preserve the normal WS HAL/menu changes. To change defaults, alter only WS default ternaries and deliberately migrate/settings-edit existing installations. To abandon the complete port, reverse the port commits as a reviewed group or restore modified paths/remove added paths coherently; doing so would lose the user-requested controls/wake behavior. Reflashing older firmware is a separate hardware action and was not performed here. Preserve SD user data throughout any future source rollback.
