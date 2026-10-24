# Waveshare ESP32-S3-ePaper-3.97 reader port

Status: normal and self-test builds, four independent reviews and host checks pass. USB flashing and initial boot without a TF card were verified on the user's board on 2026-10-21; see `ports/ws397/FLASH_RESULT.md` for logs and actual memory readings. Reading, visual quality, controls and sleep/wake still need the hardware checklist. Do not treat the SDK's tests on someone else's unit as verification of this unit.

## Sources and revisions

- CrossPoint `develop`: `a585ccbb9cbb6d2c54e8275fc004e70c19210da5` (MIT; LICENSE and attribution retained).
- Pinned FreeInk SDK: `e67e889117a99f709f37c180af1a4bcc6e72e0ef`. No submodule edits.
- [Official Waveshare resources](https://docs.waveshare.com/ESP32-S3-ePaper-3.97/Resources-And-Documents).
- [Official examples](https://github.com/waveshareteam/ESP32-S3-ePaper-3.97/tree/9b12d40731a80213b927ee8a421cae4082952819), revision `9b12d40731a80213b927ee8a421cae4082952819`.
- Supplied `ESP32-S3_e-Paper-3.97-schematic.pdf`, schematic page 1 (page 2 contains PCB/net labels). [Official schematic](https://files.waveshare.com/wiki/ESP32-S3-ePaper-3.97/ESP32-S3_e-Paper-3.97-schematic.pdf).
- [TG28 datasheet V1.0](https://files.waveshare.com/wiki/common/TG28_Datasheet_V1.0_en.pdf), sections 6.5.4 and 6.13.2 (register tables).
- [Panel datasheet](https://files.waveshare.com/wiki/3.97inch_e-Paper_HAT%2B/3.97inch_e-Paper.pdf).
- [ESP32-S3 GPIO reference](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/gpio.html): GPIO5 is RTC_GPIO5.

Vendor paths below are relative to its repository. `idf/components/` abbreviates `ESP-IDF/08_ESP32-S3_e-Paper-3.97/components/`.

## Pin map

Every GPIO below is also on schematic page 1. GPIO26-37 belong to the module flash/OPI PSRAM and must not be reconfigured.

| Function | GPIO | Additional evidence | Port behavior |
|---|---|---|---|
| EPD SCK / DIN / CS / DC / RST / BUSY | 11 / 12 / 10 / 9 / 46 / 3 | `Arduino/examples/02_E-Paper_Example/DEV_Config.h` | Existing SDK SPI driver, 20 MHz |
| TF CLK / CMD / D0 / D1 / D2 / D3 | 16 / 17 / 15 / 7 / 8 / 18 | `idf/components/sdcard_bsp/sdcard_bsp.c` | Native 4-bit SDMMC, SdFat block-device interface |
| Stick UP / press / DOWN | 4 / 5 / 6 | `idf/components/button_bsp/button_bsp.c` | Active-low; Left / short Confirm, hold Back / Right |
| I2C SDA / SCL | 41 / 42 | Arduino `user_config.h`; `idf/components/axpPower/axp_prot.cpp` | Shared PMIC and RTC bus; no header application |
| TG28 IRQ | 38 | Schematic `AXP_IRQ` -> R8 -> `PWR_IRQ` -> GP38; page 2 net labels | Input only, never interpreted as a key |
| BOOT / header GP0 | 0 | Schematic Key2 -> `ESP_BOOT` | Input only; no navigation or wake binding |
| Header GP1 | 1 | Schematic T1 drain -> `PWR_OUT` -> GP1 | Input only; no reads/actions |
| Charge status | 2 | Schematic CHGLED -> R4 -> `ESP_CHG` -> GP2 | Input only; status read over I2C |
| USB D- / D+ | 19 / 20 | Schematic USB-C H1, R72/R70 | USB CDC/Serial-JTAG and flashing |
| UART0 | 43 / 44 | Schematic header labels `ESP_UART_RX/TX` | Inputs, UART not initialized |
| RTC interrupt | 45 | Schematic RTC U1 INT -> D8 -> `RTC_INT_ESP` | Input; no interrupt/wake use |
| Audio MCLK / SCLK / WS / data | 13 / 14 / 47 / 21 / 48 | Schematic U8 ES8311; `idf/components/es8311_bsp/es8311_bsp.h` | Inputs; audio unused |
| Audio control / QMI INT1; QMI INT2 | 39 / 40 | Schematic R23/R9 and QMI8658A U2 | Inputs; no IMU interrupts |

PMIC and RTC addresses (not GPIOs): TG28-compatible register interface at 0x34, PCF85063 at 0x51. The SDK calls the PMIC `Axp2101`; its used voltage, gauge, rail and PWR registers were cross-checked with TG28, rather than identifying the physical chip by that software name. No charging voltage/current settings are changed.

The initial task's MOSFET statement differs from the supplied schematic: BOOT is GP0/Key2. T1's gate goes through R25 to the PWR key node, while its drain is GP1 (`PWR_OUT`). Neither GP0 nor GP1 is used for input actions, and firmware never drives GPIO0 low.

## Panel and existing SDK support

The SDK already provides an SSD1677 driver/profile for this board. Waveshare's `EPD_3in97.cpp` uses matching command sequences for 800x480, full refresh, partial refresh and four-level grayscale. The controller is identified as SSD1677 by the SDK; the linked panel document does not name it. This is a software/source identification, not a controller-ID measurement on this unit.

Reuse `WS_EPAPER_397`, `ssd1677StickyConfig()` (vendor sequence), `NO_FLIP` mounting, TG28 ALDO3 EPD power control, SDMMC and PCF85063. Grayscale uses the existing SDK path; its reused LUT still needs visual validation. Preserve existing full/fast refresh ownership. Default periodic full refresh is 10 pages (Settings > Display can change it). Do not increase caches or SPI speed without measurements.

## Controls and power

The stock SDK profile uses BOOT as Back/power and UP/DOWN as vertical keys. `Ws397Board::configure()` overrides only runtime input pins, before `InputManager::begin()`, leaving the pinned SDK intact. InputManager owns the existing 5 ms software debounce; `Ws397ButtonState` translates its stable center contact into a release click or a one-frame Back click at the hold threshold. `BACK_HOLD_MS = 700` is the one threshold constant. The rest of a classified long hold is consumed so it cannot trigger another screen. Events go through HalGPIO and MappedInputManager, including front-key remapping. The keyboard walks across row boundaries with Left/Right so all letters and OK remain reachable. A wake click is consumed until the center contact has been released.

PWR is Key1, through R26 to TG28 PWRON (pin 30), rather than a direct MCU key. Enable the falling-edge PMIC event (REG41[1]), poll REG49[1] every 100 ms on the main input loop, acknowledge only that bit, and call `onReservedVoiceNotePowerPressed()`. Normal firmware only logs `PWR pressed (reserved for voice notes)`. It never supplies BTN_POWER or resets inactivity for PWR.

Hardware long-press behavior remains enabled/disabled exactly as configured by the PMIC. TG28 REG22[1] enables button shutdown, REG22[0] selects power-off/restart, REG27[3:2] selects 4/6/8/10 seconds. REG27[1:0] selects power-on hold time. Firmware reads/logs these settings and does not change them. The SDK document assumes a fixed 4 s cutoff and reports a different unit where PWR produced no observable IRQ on USB; that is a TODO(verify), not grounds to invent a GPIO mapping. Test on battery as well as USB.

The reader menu contains Sleep. It restores the book page before requesting the normal main-loop shutdown sequence. New settings default to Quick Resume (retains the page with a moon marker), inactivity sleep at 10 minutes, and full refresh every 10 pages. Existing SD settings take priority, including a previously selected sleep cover. The timer and sleep-screen choice remain configurable using existing Settings.

Wake is EXT1 ANY_LOW on GPIO5, independent of `input.power` (unassigned). GPIO5 is RTC-capable, and schematic R67 provides an external 10K pull-up. Wait for the stick press to release, stop SDMMC, sleep the panel, cut its PMIC rail, release reset to input, then arm wake. MCU/RTC rails stay powered so this is deep sleep, not PMIC shutdown. No GPIO0 wake or input handling.

## Build and fonts

`platformio.ws397.ini` adds `ws397` and `ws397-selftest`, extending the pinned pioarduino base with a dedicated board JSON, DIO flash, OPI PSRAM, USB CDC, 4-bit SDMMC, and existing UTF-8 long filenames. The existing 16 MiB partition table provides two 0x640000-byte OTA slots plus data/coredump. No TF format operation is added.

`BOARD_HAS_PSRAM` enables upstream FreeType TTF/OTF/TTC discovery and caches described in `docs/sd-card-fonts.md`. Noto Serif Regular (SIL OFL, license included) is supplied in the SD layout; select it under Settings > Reader > Font Family. It also provides Cyrillic UI fallback once selected. No new resident font buffers or increased caches are introduced. Boot logs show internal and PSRAM free/total/largest blocks. Initial SD-error-screen measurements are in `ports/ws397/FLASH_RESULT.md`; reader/AP measurements remain pending.

Wi-Fi File Transfer / Create Hotspot remains the upstream flow. No backend, audio, modem or voice functionality is added. Upstream optional services remain disabled by default.

## TODO(verify) on the user's board

- EPD power gate, correct orientation in all four settings, full/partial refresh, grayscale levels/ghosting after 30 turns.
- TF 4-bit timing, FAT32, long Ukrainian filenames, EPUB cover and inline image.
- Stick contact bounce, exactly one short/long action, no leaked Confirm on hold/release, all remapping and orientation settings.
- PWR falling IRQ delivery; exact hardware long-off/restart timing on USB and battery.
- GPIO5 deep-sleep wake and no false wakes; sleep current (shared TF/MCU rails remain on).
- Battery voltage, percent and charge completion; RTC valid-time handling and retention.
- Free internal RAM, largest block and 8 MiB PSRAM at boot, reader, font and AP transitions; no inferred performance numbers.
- Ukrainian reader/UI glyphs including і ї є ґ; font fallback and bold/italic synthesis.
- AP upload and subsequent opening of the uploaded book.

## Files changed from upstream

- `platformio.ini`: include the new environment file.
- `lib/hal/HalGPIO.h`, `lib/hal/HalGPIO.cpp`: classify shared stick gestures at the HAL boundary.
- `lib/hal/HalPowerManager.h`, `lib/hal/HalPowerManager.cpp`: menu sleep request and GPIO5 wake path.
- `src/CrossPointSettings.h`: Waveshare defaults, preserving other boards.
- `src/main.cpp`: USB cold-boot exemption, sleep dispatch, memory diagnostics and optional self-test entry.
- `src/network/FirmwareBoardTag.cpp`: board identity for firmware compatibility checks.
- `src/activities/reader/EpubReaderMenuActivity.h`, `.cpp`: Sleep action.
- `src/activities/reader/EpubReaderActivity.cpp`: restore the page before sleep.
- `src/activities/util/KeyboardEntryActivity.cpp`: Left/Right row traversal for rocker-only input.
- `lib/I18n/translations/english.yaml`: self-test screen labels (other languages fall back to English).
- `.gitignore`: local build logs and deliverable output.

Everything else added for this port is new. `freeink-sdk` stays at its pinned revision.
