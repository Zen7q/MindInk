# Verification record - 2026-10-21

Source base: CrossPoint `develop` a585ccbb9cbb6d2c54e8275fc004e70c19210da5.
SDK: e67e889117a99f709f37c180af1a4bcc6e72e0ef, unchanged.
Branch: `waveshare-3.97-port`. Implementation commit: `9944c96`.

This record describes the build stage, when flashing was deferred and the board was disconnected. Subsequent authorized USB flashing, first boot and actual heap/PSRAM readings are recorded in FLASH_RESULT.md. Reading, sleep-current and visual/button checks remain pending.

## Passed host checks

- `pio run -e ws397 -e ws397-selftest`: both final builds SUCCESS, no compiler warnings or errors. Log: `logs/ws397-final-build.log`.
- `./bin/clang-format-fix -g`: passed using clang-format 21.1.8 through the repository wrapper. Log: `logs/ws397-format.log`.
- `git diff --check`: passed.
- `c++ -std=c++20 -Wall -Wextra -Werror -Ilib/hal test/ws397/Ws397ButtonStateTest.cpp -o /tmp/ws397-button-test`, then run: passed. Covers short/long boundary, no follow-up clicks, wake contact suppression, directions, timer wrap, stale held duration after prolonged navigation. Log: `logs/ws397-buttons.log`.
- Existing `ButtonPressNavigationTest`, configured from `test/CMakeLists.txt`: all 4 cases passed. Log: `logs/ws397-button-nav.log`.
- `scripts/gen_i18n.py`: 35 languages, 660 keys; English source/fallback generated successfully. Generated files remain ignored. Log: `logs/ws397-i18n.log`.
- `scripts/ws397_prepare_sd.py`: generated four-chapter EPUB, cover and inline image, UTF-8 TXT and font layout. All 87 unique test-text characters have Noto Serif cmap entries. ZIP checksum and XML well-formedness checks passed. This is not an EPUBCheck or device-rendering result.
- esptool `image-info`: normal image is ESP32-S3, 16 MB flash, DIO, 80 MHz. Image integrity checks passed. Log: `logs/ws397-image-info.log`.
- Packaged ZIP integrity and every entry in `dist/ws397/SHA256SUMS.txt`: passed.

## Build sizes

| Profile | Linked flash use / OTA slot | Static internal RAM | App binary file |
|---|---:|---:|---:|
| ws397 | 5,311,775 / 6,553,600 bytes | 81,196 bytes | 5,317,040 bytes |
| ws397-selftest | 5,275,819 / 6,553,600 bytes | 81,084 bytes | 5,281,088 bytes |

Static RAM usage is not free heap. Runtime internal/PSRAM free/total/largest-block data is logged by the firmware and must be collected from the actual board. No cache size was increased without measurements. Self-test adds one checked, ActivityManager-owned diagnostic activity in its build only; it adds no task or framebuffer. Its atomic event ID lets the input loop continue while the render task refreshes the panel.

Normal app SHA256: `3d12e71192e2a50cd0a25f474fe5d932a49c7fba1e280681d4bc63f3980e3438`.
Noto Serif source bytes SHA256: `c8f669ceb2c9c60ccf55198b305e08a997ffca79a38cc7eeb551e643cbe66505`.

## Independent review

All four initial reviews covered candidate `07186e11bea1b11d3a1e655b171cd5350e21524744f916ea04af6ef19fa5b219`. Findings were fixed as one batch:

- Correctness: exempt USB cold boot from automatic sleep, traverse keyboard rows with the two-direction rocker, clear stale held duration for synthetic center clicks.
- Architecture: battery sampling belongs in the board HAL, not the diagnostic screen.
- Embedded: move diagnostic rendering to the existing render task so BUSY waits cannot stop key polling.
- i18n/docs: translate diagnostic screen strings, describe cmap coverage precisely, avoid assuming exact allocator-managed PSRAM size.

The targeted second round for all four axes covered `b3fa732492352e88f4192fb664080608982c3881d8912f9e88be9a6b77924698`; all four returned clean. Final builds ran after the substantive fixes. Subsequent changes only record results/package artifacts.

The human explicitly accepted the HAL control/sleep design, unchanged SDK and maintenance responsibility, and authorized local commits on 2026-10-21 ("Так, зафіксуй коміти"). Firmware handoff checks and human design acceptance are complete; hardware testing remains pending. No push or PR is requested or performed.
