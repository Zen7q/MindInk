# Waveshare reader firmware

This port is for the Waveshare ESP32-S3-ePaper-3.97 N16R8 only. The normal image has been flashed and booted without a TF card; see [first-boot results](FLASH_RESULT.md). Reading and full hardware testing await a card. Pin evidence, limitations and changed upstream files are in [PORT_NOTES.md](../../PORT_NOTES.md).

## Build

From the repository root, with PlatformIO Core installed:

```sh
git submodule update --init --recursive
pio run -e ws397
pio run -e ws397-selftest
```

On the current Mac, PlatformIO is at `~/.platformio/penv/bin/pio`. Normal firmware is `.pio/build/ws397/firmware.bin`; the combined first-install image is `.pio/build/ws397/firmware.factory.bin`. The diagnostic images are in the corresponding `ws397-selftest` directory. These environments use the pinned pioarduino toolchain; do not switch to the old PlatformIO Espressif core.

The app goes at `0x10000`. The factory image goes at `0x0` and includes the bootloader, partition table and `boot_app0`; never write an app-only image at `0x0`. For normal flashing prefer PlatformIO, which supplies all offsets itself.

## Prepare a TF card

The supplied `dist/ws397/sd-card/` folder contains original Ukrainian EPUB/TXT test books and the OFL-licensed Noto Serif font. Copy `Books/` and `fonts/` onto the existing FAT32 card. Do not format the card or overwrite existing unrelated files.

To regenerate this layout on a development host:

```sh
python3 -m pip install pillow fonttools
python3 scripts/ws397_prepare_sd.py
```

Select **Settings > Reader > Font Family > NotoSerif**. This selection enables Cyrillic in the reader and the existing UI font fallback. The font contains і ї є ґ and their uppercase forms. Its glyph/cmap coverage was checked on the host; display rendering still needs the board. Direct TTF/OTF fonts are copied manually; upstream's Fonts web tab accepts `.cpfont` only. See [SD card fonts](../../docs/sd-card-fonts.md).

## Controls and sleep

- Stick UP: Left / previous page or item.
- Stick DOWN: Right / next page or item.
- Short stick click: Confirm / reader menu.
- Hold for 700 ms: one Back click. No Confirm follows that hold, even after release.
- PWR: reserved serial-log hook; no firmware navigation or sleep action. The PMIC can still power off/restart after its hardware hold duration.
- BOOT: excluded from navigation and wake; use it only for ROM download mode when needed.

Front-key remapping remains available. `Ws397ButtonState::BACK_HOLD_MS` is the single hold threshold. Existing InputManager electrical debounce is 5 ms.

Sleep is the last entry in the reader menu (or More panel in toolbar mode). It restores the reading page before sleeping. New settings use Quick Resume, so the page and small moon marker remain. Existing SD settings are preserved: choose **Sleep Screen > Quick Resume** if a prior setting shows a cover instead. The existing inactivity timer defaults to 10 minutes and remains configurable. A stick press wakes through RTC GPIO5; release the wake press before navigating.

The normal panel refresh cadence defaults to a full refresh every 10 pages. Change it in Display settings. The SDK's existing 4-level grayscale path is enabled, with visual quality pending hardware testing; use monochrome if banding is visible during bring-up.

## Flash later, only after connecting this board

The normal image was flashed successfully on 2026-10-21. To repeat later on the identified board:

```sh
pio device list
pio run -t upload -e ws397 --upload-port /dev/cu.usbmodem_ACTUAL_BOARD_PORT
pio device monitor --port /dev/cu.usbmodem_ACTUAL_BOARD_PORT --baud 115200
```

Replace the example port with the identified Waveshare USB port. Do not select Bluetooth, debug-console, or another device. If no USB port appears, hold BOOT while connecting USB-C, release it after enumeration, list ports again and retry. Use a data-capable cable. This build does not erase or format TF storage.

For diagnosis substitute `-e ws397-selftest` during upload. The diagnostic firmware displays/logs full/partial panel tests, an exclusive temporary TF read/write test, battery voltage/percent/charging, RTC time, four stick events and the PWR event. A pre-existing `/.crosspoint/ws397-selftest.tmp` is preserved and produces a test failure rather than being overwritten. Reflash `ws397` after diagnostics. In self-test there is no reader or inactivity sleep.

## Manual hardware checklist

1. Check serial for `SDK RTC found`, the TG28 PWR configuration, and `WS397 internal free=...; PSRAM free=... total=... ...`. Expect a nonzero usable PSRAM total near 8 MiB; record the actual free bytes, total and largest blocks. Initial SD-error-screen values are in FLASH_RESULT.md; reading-session values remain pending.
2. In self-test inspect the full and partial paints, TF PASS, plausible battery/RTC readings, then UP, DOWN, short Confirm and held Back logs. Check PWR produces its reserved message without navigation. Verify the actual long-hold PMIC behavior on battery and USB; it is not disabled by firmware.
3. In normal firmware select NotoSerif and open both Ukrainian test files. Check і ї є ґ / І Ї Є Ґ, long Ukrainian filenames, four chapters, cover and inline four-shade image. Test bold/italic and font/size changes with a separate book if desired.
4. UP/DOWN turn one page; short click opens the menu; hold returns once with no follow-up Confirm/Back on release. Repeat with configured remapping and portrait/inverted/landscape CW/CCW orientation.
5. Select reader-menu Sleep: the current reading page remains. Press/release the stick to wake; that press must not activate a menu. Set a short inactivity timer temporarily and repeat. Measure sleep current and check false wakes, with USB and battery separately.
6. Open File Transfer > Create Hotspot. Join it from a phone/computer, open the shown URL and upload an EPUB with a Ukrainian filename. Leave transfer, open the uploaded book and verify its name/content.
7. Observe battery/charging changes through plug/unplug and charge completion. Set the RTC through the existing clock UI/NTP flow when Wi-Fi is available, then check retention after sleep.
8. Turn at least 30 pages in each refresh/AA mode used. Check full refresh near pages 10/20/30, ghosting, grayscale quality and orientation. Record internal/PSRAM free and largest blocks around repeated reader/font/AP transitions.

No voice notes, audio, modem integration, or new backend service is implemented. The only voice-related code is the requested reserved logging hook.
