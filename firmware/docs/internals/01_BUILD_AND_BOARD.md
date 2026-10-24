# Build, board selection and tooling

Source of truth: `platformio.ini` sections `[platformio]`, `[base]`, `[firmware_tuned]`, `[firmware_tuned_c3]`, `[ble_page_turner]`; `platformio.ws397.ini`; `boards/waveshare_epaper_397.json`. This document describes the checked-out configuration, not newly executed builds.

## Shared configuration

`[base]` pins pioarduino platform `55.03.311`, Arduino framework, C++20 (`gnu++2a`) and `-fno-exceptions`; removes the old C++11/exceptions flags. It sets DIO/16 MB flash, `partitions.csv`, app upload offset `0x10000`, 115200 serial monitoring and 921600 upload speed. `extra_configs` includes WS397 before optional `platformio.local.ini`; local overrides can change the effective build. Reproducibility therefore also requires recording local configuration and resolved packages.

Important base flags and their consumers:

| Flag family | Purpose / evidence |
|---|---|
| `ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1` | Native USB serial personality; board-specific MSC is separate |
| `EINK_DISPLAY_SINGLE_BUFFER_MODE=1` | SDK display framebuffer policy; `FreeInkDisplay.cpp` still manages auxiliary buffers for supported operations |
| `DESTRUCTOR_CLOSES_FILE=1` | File lifetime convention; `HalStorage.cpp:HalFile::Impl` explicitly closes under its recursive mutex |
| `XML_GE=0`, `XML_CONTEXT_BYTES=1024` | Expat entity/context configuration, used by EPUB parsing |
| `USE_UTF8_LONG_NAMES=1` | SdFat non-ASCII path support |
| `USE_SEPARATE_FAT_CACHE=1`, `USE_SPI_ARRAY_TRANSFER=1` | Patched SdFat FAT cache separation and SPI batching; SPI transfer optimization is inert on native SDMMC |
| `MAX_WIDTH=3072`, `PNG_MAX_BUFFERED_PIXELS=16416` | Image decoder buffer limits, not display resolution |
| `FREEINK_FONT_ENABLE_AUTOHINT=1` | Optional FreeType auto-hinter for the vector-font path |
| `FREEINK_NET_WOLFSSL`, TLS13/SP-ECC/SNI/curve flags | SDK SecureNet TLS backend; do not remove flags independently of the crypto build scripts |
| `FREEINK_CONTENT_WOLFSSL`, `CONTENT_EXTERNAL_MINIZ`, RSA/RC2 flags | Content-protection crypto/decompression, also used by browser plugin capabilities |
| linker `--wrap` panic/efuse symbols | Panic retention and framework compatibility; `HalSystem.cpp`, `scripts/patch_arduino_rom_libc.py` |
| `FREEINK_CAP_BLE_HID_HOST=1`, forced `scripts/s3_nimble_psram.h` | SDK NimBLE HID host and S3 allocation configuration |

`firmware_tuned` rebuilds the framework with smaller timer stacks, Wi-Fi IRAM reductions, selective Arduino wrapper compilation, BLE configuration and unused cloud/Zigbee components removed. `firmware_tuned_c3` adds C3 libc/controller/RAM settings. Prebuilt S3 environments deliberately do not inherit those custom core settings. In particular, do not copy C3 `CONFIG_ARDUINO_SELECTIVE_PPP=n` into a cellular design without reviewing the transport architecture. Evidence: these exact INI sections.

## Every declared environment

The exact per-environment table below is generated from the local INI section declarations. All ordinary S3 board families have development, `-gh_release` and `-gh_release_rc` variants. Release variants use log level 1 and numeric version; RC uses `-rc+${sysenv.CROSSPOINT_RC_HASH}`. Development variants use debug logging and usually USB-wait; inspect the table/config for the exact board flag.

| Environment | Extends | PlatformIO board | Device define(s) | Variant |
|---|---|---|---|---|
| default | base, firmware_tuned_c3 | esp32-c3-devkitm-1 | X4, X3 | development |
| gh_release | base, firmware_tuned_c3 | esp32-c3-devkitm-1 | X4, X3 | release |
| gh_release_rc | base, firmware_tuned_c3 | esp32-c3-devkitm-1 | X4, X3 | RC |
| slim | base, firmware_tuned_c3 | esp32-c3-devkitm-1 | X4, X3 | slim |
| sticky | base, firmware_tuned | esp32-s3-devkitc1-n16r8 | STICKY | development |
| sticky-gh_release | base, firmware_tuned | esp32-s3-devkitc1-n16r8 | STICKY | release |
| sticky-gh_release_rc | base, firmware_tuned | esp32-s3-devkitc1-n16r8 | STICKY | RC |
| x4pro | base | esp32-s3-devkitc1-n16r8 | X4PRO | development |
| metalio_eink4 | base | esp32-s3-devkitc1-n16r8 | METALIO_EINK4 | development |
| metalio_eink4-gh_release | base | esp32-s3-devkitc1-n16r8 | METALIO_EINK4 | release |
| metalio_eink4-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | METALIO_EINK4 | RC |
| x4c | base | esp32-s3-devkitc1-n16r8 | X4CLASSIC | development |
| x4c-gh_release | base | esp32-s3-devkitc1-n16r8 | X4CLASSIC | release |
| x4c-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | X4CLASSIC | RC |
| x4pro-gh_release | base | esp32-s3-devkitc1-n16r8 | X4PRO | release |
| x4pro-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | X4PRO | RC |
| papermono | base | esp32-s3-devkitc1-n16r8 | PAPERMONO | development |
| papermono-gh_release | base | esp32-s3-devkitc1-n16r8 | PAPERMONO | release |
| papermono-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | PAPERMONO | RC |
| eego_a4 | base | esp32-s3-devkitc1-n16r8 | EEGO_A4 | development |
| eego_a4-gh_release | base | esp32-s3-devkitc1-n16r8 | EEGO_A4 | release |
| eego_a4-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | EEGO_A4 | RC |
| picco | base | esp32-s3-devkitc1-n16r8 | PICCO | development |
| picco-gh_release | base | esp32-s3-devkitc1-n16r8 | PICCO | release |
| picco-gh_release_rc | base | esp32-s3-devkitc1-n16r8 | PICCO | RC |
| ws397 | base | waveshare_epaper_397 | WS397 | development |
| ws397-selftest | env:ws397 | waveshare_epaper_397 | inherited WS397 | self-test |

WS397 extends only `base`: `FREEINK_DEVICE_WS397=1`, `BOARD_HAS_PSRAM`, `USE_BLOCK_DEVICE_INTERFACE=1`, version `2.0.0-ws397`, serial logging level 2. The self-test extends it and adds `CROSSPOINT_WS397_SELFTEST=1`. Neither declares `FREEINK_CAP_USB_MSC`; native USB serial support does not establish USB Drive availability. `slim` disables serial logging; its name does not mean fonts or all networking are omitted. Evidence: `platformio.ws397.ini`, `platformio.ini:[env:slim]`.

The WS JSON selects ESP32-S3, 240 MHz CPU, 80 MHz DIO flash, `dio_opi` memory, PSRAM, USB VID/PID `303a:1001`, Arduino running/event core 1 and 16 MB upload size. Its fallback `default_8MB.csv` is overridden by `platformio.ws397.ini:board_build.partitions = partitions.csv`. The SDK pin/profile selection is independent of the PlatformIO board's generic variant.

## Partitions

`partitions.csv`, used by WS397:

| Partition | Offset | Size |
|---|---:|---:|
| nvs | `0x9000` | `0x5000` |
| otadata | `0xe000` | `0x2000` |
| app0 | `0x10000` | `0x640000` (6,553,600 bytes) |
| app1 | `0x650000` | `0x640000` |
| spiffs | `0xc90000` | `0x360000` |
| coredump | `0xff0000` | `0x10000` |

A partition named spiffs does not imply the reader mounts it for books: normal file persistence is on SD through HAL, while Preferences/trusted time use NVS (`HalStorage.cpp`, `TrustedTime.h`).

`partitions_picco.csv` is different: nvs `9000/c000`, otadata `15000/2000`, factory safeboot `20000/c0000`, application `e0000/e70000`, spiffs `f50000/80000`, coredump `fd0000/10000` (all hex). Picco adds `scripts/app_only_upload.py` to preserve its factory bootloader/recovery. Never use those offsets for WS397.

## Dependencies and licences

Declared versions are pinned in `[base].lib_deps` and `[ble_page_turner].lib_deps`; SDK libraries are symlinks into the pinned submodule. See the manifest/licence inventory appended below. A missing `license` field means undeclared in that manifest, not public domain. The root and SDK MIT licences do not replace third-party notices. This is a source-notice inventory, not a legal compatibility opinion.

| External dependency | Requested version / revision | Local licence evidence |
|---|---|---|
| ArduinoJson | 7.4.2 | `.pio/libdeps/ws397/ArduinoJson/LICENSE.txt`: MIT |
| SdFat | 2.3.1 | `.pio/libdeps/ws397/SdFat/LICENSE.md`: MIT |
| QRCode | 0.0.1 | `.pio/libdeps/ws397/QRCode/LICENSE.txt`: MIT |
| PNGdec | 1.1.6 | `.pio/libdeps/ws397/PNGdec/LICENSE`: Apache-2.0 heading |
| JPEGDEC | `86282979224c8a32fd51e091ed5a35b0c699a52b` | local `library.json` / `LICENSE`: Apache-2.0 |
| AnimatedGIF | `67cfacafe12ef4926c7713342c57d2a4af040e5e` | local `LICENSE`: Apache-2.0 heading |
| WebSockets | 2.7.3 | local `library.json`: LGPL-2.1; bundled libb64 has its own notice |
| Arduino-wolfSSL | 5.7.2 | local `library.json`: GPL-2.0-only; `COPYING` must be reviewed before distribution |
| NimBLE-Arduino | 2.5.1 | local Apache-2.0 `LICENSE`; nested NimBLE/tinycrypt notices remain separate |

Vendored reader manifests name Expat 2.7.3, miniz 11.3.2 and uzlib 2.9.8 (`lib/{expat,miniz,uzlib}/library.json`). FreeInkFont includes FreeType/stb sources; SDK FreeInkBook/ContentProtection include separate miniz/Expat/pngle/libunibreak/hyphen-pattern licences. Not all SDK libraries are linked: `FreeInkBook`, `AudioManager`, `Microphone`, `NearbyTransfer` are not base dependencies. A complete transitive SPDX/attribution audit, including toolchain ROM/framework, font and pattern licences, remains TODO(verify); do not describe the entire firmware as MIT-only. See [10](10_OPEN_QUESTIONS.md).

| SDK manifest | Library | Version | Licence field |
|---|---|---|---|
| freeink-sdk/libs/assets/Icons/library.json | Icons | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/assets/ImageToneMapper/library.json | ImageToneMapper | 0.1.0 | not declared in manifest |
| freeink-sdk/libs/book/ContentProtection/library.json | ContentProtection | 0.1.0 | not declared in manifest |
| freeink-sdk/libs/book/FreeInkBook/library.json | FreeInkBook | 0.1.0 | not declared in manifest |
| freeink-sdk/libs/display/FreeInkDisplay/library.json | EInkDisplay | 2.0.0 | not declared in manifest |
| freeink-sdk/libs/font/FreeInkFont/library.json | FreeInkFont | 0.1.0 | MIT |
| freeink-sdk/libs/hardware/AudioManager/library.json | AudioManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/BatteryMonitor/library.json | BatteryMonitor | 2.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/BoardConfig/library.json | BoardConfig | 2.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/BoardPaperS3/library.json | BoardPaperS3 | 0.1.0 | not declared in manifest |
| freeink-sdk/libs/hardware/BoardT5S3/library.json | BoardT5S3 | 0.1.0 | not declared in manifest |
| freeink-sdk/libs/hardware/Buzzer/library.json | Buzzer | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/EnvironmentSensor/library.json | EnvironmentSensor | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/FrontlightManager/library.json | FrontlightManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/HapticManager/library.json | HapticManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/Imu/library.json | Imu | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/InputManager/library.json | InputManager | 2.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/LedManager/library.json | LedManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/MemoryManager/library.json | MemoryManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/Microphone/library.json | Microphone | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/PowerManager/library.json | PowerManager | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/RecoveryBoot/library.json | RecoveryBoot | 1.1.0 | not declared in manifest |
| freeink-sdk/libs/hardware/Rtc/library.json | Rtc | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/SDCardManager/library.json | SDCardManager | 2.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/UsbMassStorage/library.json | UsbMassStorage | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/hardware/XteinkDetect/library.json | XteinkDetect | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/BleKeyboardHost/library.json | BleKeyboardHost | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/CatalogList/library.json | CatalogList | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/JsonSax/library.json | JsonSax | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/NearbyTransfer/library.json | NearbyTransfer | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/Opds/library.json | Opds | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/network/SecureNet/library.json | SecureNet | 1.0.0 | not declared in manifest |
| freeink-sdk/libs/ui/FreeInkUI/library.json | FreeInkUI | 0.1.0 | not declared in manifest |

## Build scripts and tests

`[base].extra_scripts` orders cache/toolchain and wolfSSL patches, web embedding, i18n generation, branch versioning and JPEG/GIF patches before compilation; SdFat patching, host-test registration, libc and BLE-controller patches are registered post-load. These hooks can modify installed dependency files, which is why ordinary `pio run` was not used during this read-only task. `scripts/build_html.py` walks `src`, resolves single-level includes, minifies HTML, gzip-compresses assets deterministically (`mtime=0`), writes ignored `.generated.h` PROGMEM arrays and strong ETags. `scripts/gen_i18n.py` is the source-generation workflow; edit YAML, not generated translation headers.

`test/CMakeLists.txt` uses C++20 and GoogleTest v1.17.0, registering suites for parsers, layout, fonts, storage, library, credentials, progress, BLE, plugins and Python integration checks. `scripts/register_unit_tests_target.py` exposes this as `pio run -t unit-tests`; it is a host build. WS397's standalone assert-based test is **not added to that CMakeLists**; its command is recorded in `ports/ws397/VALIDATION.md`.

`.github/workflows/ci.yml` runs clang-format 21, cppcheck, a board build matrix and CMake/CTest. The matrix includes default/sticky/x4pro/x4c/papermono/metalio_eink4/eego_a4/picco, **not ws397**. `.github/workflows/pr-formatting-check.yml` validates semantic PR titles. `.clang-format` and `bin/clang-format-fix` define formatting; never run the fixer during a source-read-only audit. Other release/tool script bodies are indexed but not all read; [09](09_GLOSSARY_AND_INDEX.md) records the gap.

## Reproduce later, when authorized

From the repository root: initialize recursive submodules, then `pio run -e ws397` or `pio run -e ws397-selftest`; use `pio run -e ws397 -t upload --upload-port <verified-port>` for an authorized flash. The app image belongs at `0x10000`; a correctly merged factory image belongs at `0x0`. Prefer PlatformIO's offset handling. These are documented commands, not actions performed during this audit. Prior successful sizes/flash evidence are in `ports/ws397/VALIDATION.md` and `FLASH_RESULT.md`.
