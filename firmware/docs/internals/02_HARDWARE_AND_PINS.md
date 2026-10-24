# Hardware and pin ownership

Primary implementation evidence: `freeink-sdk/libs/hardware/BoardConfig/include/BoardConfig.h:WS_EPAPER_397`; application override `lib/hal/Ws397Board.cpp:configure`. Schematic/vendor references are recorded in `PORT_NOTES.md:Sources and revisions/Pin map`; these externally derived assignments were not independently remeasured in this audit. SDK comments describe another unit and stock BOOT controls; our runtime override and local validation record take precedence for this fork.

## Complete board connection map

| Signal | GPIO | Owner / evidence |
|---|---:|---|
| EPD SPI SCLK, MOSI, CS, DC | 11, 12, 10, 9 | SDK `WS_EPAPER_397.epd`, `EpdBus::begin` |
| EPD reset, BUSY | 46, 3 | Same profile; reset hold released in `ws397::configure/sleepWithStickWake` |
| TF SDMMC CLK, CMD | 16, 17 | `WS_EPAPER_397.sdmmc`, `SdmmcBlockDevice::begin` |
| TF D0, D1, D2, D3 | 15, 7, 8, 18 | Same; native four-bit bus, not SPI |
| Stick UP, press, DOWN | 4, 5, 6 | `Ws397Board::configure`; Left, synthetic Confirm/Back, Right |
| I2C SDA, SCL | 41, 42 | SDK battery/sensor profile, `Axp2101.h:detail::beginBus` |
| PMIC IRQ | 38 | Schematic `AXP_IRQ/PWR_IRQ`, `PORT_NOTES.md`; input only, no direct key binding |
| BOOT / header GP0 | 0 | Schematic Key2, `PORT_NOTES.md`; input only; ROM download, no application wake/navigation |
| Header GP1 / T1 drain | 1 | Schematic `PWR_OUT`; input only; **not** a microphone/modem output already allocated by the reader |
| Charge-status net | 2 | Schematic `CHGLED/ESP_CHG`; input only; battery status comes from PMIC registers |
| USB D− / D+ | 19, 20 | Schematic USB-C; native serial/flash, cannot share with a modem UART |
| UART0 header signals | 43, 44 | Schematic labels recorded in `PORT_NOTES.md`; port leaves both inputs; verify TX/RX direction before wiring |
| RTC interrupt | 45 | PCF85063 INT via `RTC_INT_ESP`; input only, not armed as wake |
| ES8311 MCLK, BCLK, LRCK | 13, 14, 47 | Schematic/vendor codec mapping recorded in `PORT_NOTES.md`; currently inputs |
| ES8311 serial audio data | 21, 48 | Same; GPIO21 codec-to-MCU, GPIO48 MCU-to-codec is the proposed interpretation, TODO(verify) against the exact board codec driver before enabling |
| Amplifier control / optional QMI INT1 | 39 | Schematic resistor alternatives `R23/R9`; currently input; verify populated routing |
| QMI INT2 | 40 | Schematic QMI8658; input, polling driver used |
| Module flash / OPI PSRAM | 26–37 | Module-reserved group documented in `PORT_NOTES.md`; do not reassign |
| GPIO22–25 | — | Not available as ESP32-S3 GPIOs; do not treat numerical gaps as spare pins |

All other GPIO0–48 numbers are accounted for above. Availability on a header is a separate question from numerical existence and requires schematic/module checks. No GPIO directly enables the EPD rail: TG28 ALDO3 does (`Axp2101.h:setEpdPower`). PWR is wired to PMIC PWRON, not to GPIO38, GPIO0 or GPIO1 (`PORT_NOTES.md:Controls and power`).

## Drivers and buses

**Display:** `HalDisplay.cpp` adapts SDK `FreeInkDisplay`; `EpdBus::begin` powers ALDO3, waits 100 ms and starts mode-0 SPI at the profile's 20 MHz. `Ssd1677Driver.cpp:configForBoard` selects `ssd1677StickyConfig` for WS397, with 800×480 native landscape RAM and `NO_FLIP` mounting. Logical portrait/rotation belongs to `GfxRenderer`; physical RAM geometry must not be swapped to implement UI rotation. Refresh and gray baseline rules are described in [04](04_READER_ENGINE.md) and [00](00_OVERVIEW.md).

`EpdBus.cpp:epdBusyIsr` gives a binary semaphore from ISR; `waitRefreshComplete` handles assertion/completion edges with timeout and can fall back to polling, including application busy-wait power hooks. The ISR does no SD or UI work. Driver busy waiting is not evidence of a new render thread.

**SD:** `HalStorage` serializes filesystem operations and file destruction. SDK `SDCardManager` owns an `FsVolume`; `SdmmcBlockDevice` adapts ESP-IDF sectors to SdFat. `begin` uses the profile width/pins, default 40 MHz host clock, internal pull-ups, four initialization/read attempts and a persistent 4096-byte internal DMA bounce buffer. Read/write requests split into at most eight 512-byte sectors. The WS SPI/power-enable pins are unassigned; generic X4 power-gate comments do not authorize driving GPIO5 here. `shutdown` unmounts/stops SDMMC before deep sleep. Evidence: SDK `SDCardManager.h`, `SdmmcBlockDevice.h/.cpp`.

**PMIC/battery:** SDK calls the compatibility interface `Axp2101`; local port notes identify the board chip as TG28. Address `0x34`, SDA41/SCL42 at 400 kHz. `ensureBooted` enables VBAT ADC/fuel gauge and programs ALDO3 to 3.3 V; it does not change charging current/voltage. `batteryMillivolts` combines the 13-bit register result; `batteryPercent` rejects values above 100. VBUS and charge status are register-derived. `HalPowerManager` caches battery percentage, manages CPU-frequency locks and sleep sequencing. Multi-register I2C operations are not wrapped in a shared application mutex in `Axp2101.h`; future audio/modem tasks need a bus ownership review.

**PWR:** `beginPowerKey` clears/enables only falling-edge bit1 (REG49/REG41). `pollPowerKey` polls every 100 ms and acknowledges only that bit before the reserved log hook. REG22 and REG27 hardware shutdown policy is read/logged, not rewritten. The earlier measured configuration was enabled power-off at six seconds (`ports/ws397/FLASH_RESULT.md`); it is a measurement of that boot, not a universal hardware constant. This can cut a future recording independently of firmware.

**RTC:** PCF85063 at `0x51`; SDK `Rtc` is adapted by `HalClock::begin/localTime/syncFromNTP`. Hardware calendar is interpreted in UTC, display time applies POSIX TZ; NTP calendar sync waits up to five seconds and restores TZ. Presence does not prove valid time/backup retention. `TrustedTime` separately maintains its monotonic NVS floor for protection checks.

**IMU:** QMI8658 at `0x6b`, alternate `0x6a`; `HalTiltSensor::begin` initializes then places it in standby. Enabled reader tilt uses polling and a neutral/cooldown state. Physical axis/orientation behavior on this enclosure remains TODO(verify); do not infer it from another board's comment.

**Absent/inactive features:** `WS_EPAPER_397` selects `NO_TOUCH`, `NO_FRONTLIGHT`, `NO_AUDIO`, `NO_LEDS`, and `MicInput::None`. SHTC3 at `0x70` is mentioned in the board profile but has no enabled environment-sensor backend there. `HalFrontlight` can probe/present on other boards but is inert here. SDK `Microphone` supports PDM and a Metalio-specific I2S transport, not generic ES8311 capture (`Microphone.h`). Audio hardware being soldered on the board does not enable its codec or a recording task.

## Sleep and wake electrical boundary

`HalPowerManager::startDeepSleep` runs generic peripheral/rail shutdown, then the WS override releases display reset to input and waits for GPIO5 release. It arms EXT1 ANY_LOW on GPIO5, relying on the schematic's external R67 10 kΩ pull-up, then calls SDK deep sleep. This preserves the MCU/RTC wake path; PMIC full shutdown is a different operation. No GPIO0 wake is installed. Actual sleep current, false-wake behavior, populated amplifier/IMU routing and card-equipped wake remain explicit hardware TODOs (`PORT_NOTES.md`, [10](10_OPEN_QUESTIONS.md)).
