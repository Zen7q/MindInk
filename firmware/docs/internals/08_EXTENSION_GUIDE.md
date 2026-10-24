# Extension and reduction guide — planning only

No code changes are proposed as already implemented here. The least-coupled arrangement is feature-owned application state/Activity → service → HAL peripheral/transport adapter → SDK/driver, with a small explicit home/navigation integration. This follows the ownership in `ActivityManager`, `HalStorage`, `Ws397Board` and `OpdsHttpTransport`; it is an engineering recommendation, not an existing all-purpose plugin framework.

## Disable first; removing a label does not remove a service

The table names inspected settings/integration paths. "Removal work" is a dependency checklist, not a tested deletion patch; deeper implementations marked unread in [09](09_GLOSSARY_AND_INDEX.md) must be studied before deletion. Preserve stored numeric enum IDs and schema migration compatibility.

| Feature | Existing disable / reduction path | Removal couplings and what breaks |
|---|---|---|
| SD plugins | `CrossPointSettings::pluginsEnabled=0`; `PluginLocations::scanPlugins` and web capability gates | Remove Home optional slot, plugin Activities/catalogue, `PluginEvents` boot/reader/sleep/network calls, browser PluginHost and API routes together. Otherwise queued outboxes, sleep network behavior or web entry points remain. Preserve user plugin data unless separately authorized. |
| BLE page turning | `CrossPointSettings::ble` configuration and BLE settings Activities; exact persisted enable field needs body verification | `lib/BlePageTurner`, SDK BleKeyboardHost/NimBLE, `main.cpp` lifecycle/scene/tick, reader build gates, status/menu indicators, settings serialization and `ble_page_turner` INI flags/deps are coupled. Removing only a menu row leaves radio work/dependencies. |
| OPDS | Remove saved servers to hide the server-dependent Home route; no verified global compile switch | `OpdsBookBrowserActivity`, settings/store/token modules, SDK OPDS/CatalogList, transport and web `/api/opds` routes; plugin catalogues and generic HTTP still share network helpers. Preserve fulfilment/protection paths if used elsewhere. |
| Wi-Fi File Transfer/WebDAV | Avoid entering `CrossPointWebServerActivity`; no verified master network-off setting | Home and ActivityManager routes, server/WebDAV/UDP/WebSocket/DNS/mDNS, web assets/build generator, font/credential APIs. HTTP clients still serve OTA/OPDS/plugins/KOSync/NTP, so deleting WiFi dependencies is broader. |
| Calibre | Network mode selection/`CalibreConnectActivity` entry | Hide/remove its mode row and Activity imports/callbacks; verify protocol/storage/session teardown body before deleting shared downloader helpers. |
| KOReader sync | Avoid/manual-disable sync in KOReader settings; exact config flags require review | `KOReaderSyncActivity`, credentials, progress/XPath/document ID helpers, reader menu/shortcuts and clipping/session consumers. Local bookmarks/progress use some mapping helpers; do not delete all `lib/KOReaderSync` blindly. |
| OTA / SD firmware updates | Hide settings entry independently | `OtaUpdater`, `FirmwareFlasher`, `OtaBootSwitch`, board tag and SD update Activity. Board tags still protect any remaining update route. Do not shrink/repartition flash just because OTA menu is hidden. |
| Dictionary | Empty `dictionaryName` selects None (`SettingsList.h`, `DictionaryRegistry`) | Reader menu/shortcuts/overlays, selection/definition Activities, Dictionary/DictZip, settings and web enumeration. Styled definitions share EPUB layout; keep that engine for books. Dictionary files/sidecars are user data. |
| Images / grayscale | `CrossPointSettings::imageRendering`; AA/text-font configuration separately | EPUB ImageBlock/converters/PixelCache, cover/thumbnail/Home/sleep/image-viewer paths and decoder dependencies. Disabling inline images is not equivalent to removing image libraries needed by covers. |
| TXT/Markdown | Dispatch and file filtering (`ActivityManager::goToReader`, `FsHelpers`, `Epub::load`, `Txt`) | Shared metadata/Section pipeline, library/cover helpers, cache clearing and web visibility. Remove all recognized-extension entry paths if parser is removed. |
| XTC/XTCH | Dispatch/filter/cache path changes | `XtcReaderActivity`, `lib/Xtc`, Home covers, recent/library handling, sleep covers and `BookCacheUtils`. Bitmap-reader progress is distinct from reflowable progress. |
| Library indexing | `libraryUseMetadata=0` skips metadata extraction, not the Library feature | `LibraryActivity`, LibraryIndex/Builder/Format, dirty markers, upload completion, Home CoverGrid filling. Removing index code can also break CoverGrid even if Library label is hidden. |
| CoverGrid/themes | Select existing non-grid `uiTheme` | `UITheme`, HomeActivity/CoverGridHomeUi, per-theme metrics/renderers and saved enum migration. New menu entries must cover the grid variant as well. |
| Tilt page turns | `tiltPageTurn=TILT_OFF` | `HalTiltSensor`, main-loop polling, reader direction detection and SDK IMU dependency. Off still permits init→standby; total removal needs boot/sleep lifecycle edits. |
| Frontlight/touch/haptics | WS hardware profile already selects absent capabilities | Shared builds still compile capability-specific settings/UI. Removing generic code can regress other board environments; isolate WS changes with board capabilities. |
| Embedded styles/Focus Reading/hyphenation | `embeddedStyle`, `focusReadingEnabled`, `hyphenationEnabled` | Cache/render-spec validation, parser/text metadata, settings and generated trie data. A toggle rebuilds affected layout; preserve progress by visible offsets. |
| Content protection/LCP | No complete verified global user disable | SDK ContentProtection, crypto flags/wolfSSL/miniz, Epub decryptor, book-key/rights sidecars, LCP device/passphrase and plugin crypto/fetch flows. Removing libraries without the API call paths will break linking or protected opens. Full audit required. |
| Built-in languages/fonts | `custom_i18n_builtin_langs`, built-in registration gate | Generator fallback, saved language IDs and UI coverage; cpfont vs vector gates are separate. Removing a font can alter pagination and UI missing-script fallback. |
| Sleep covers/Quick Resume | `sleepScreen` setting, WS default Quick Resume | `SleepActivity`, saved framebuffer, cover/image paths, boot resume and HAL shutdown. Removing sleep UI must not remove safe storage/peripheral teardown or GPIO5 wake. |

Evidence anchors for the settings above: `src/CrossPointSettings.h`, `SettingsList.h/.cpp`, `UITheme.cpp`; for integration: `main.cpp`, `ActivityManager.cpp`, `HomeActivity.h/.cpp`, `EpubReaderActivity.cpp`, `BookCacheUtils.cpp`, `CrossPointWebServer.cpp:begin`. Exact independent compile-time removal switches do **not** exist for every row; a successful no-feature build has not been demonstrated.

## Keep upstream merges manageable

1. Keep board wiring/PWR events in `lib/hal/Ws397Board.*`; keep generic screens unaware of raw GPIO and PMIC registers. The pinned SDK remains unchanged today (`git diff`/gitlink and [11](11_OUR_CHANGES.md)).
2. Add Voice Notes model/service/Activity in new feature-owned files, with narrow interfaces for input events, capture, persistence and answer transport. Use `HalFile` for every recording/answer artifact.
3. Keep only a small navigation integration in `HomeMenuItem`, `HomeActivity`, CoverGrid and optional `ActivityManager` route. Document that patch as the recurring upstream merge surface. Existing hardcoded menus cannot discover an arbitrary new native Activity from SD.
4. Use an application transport abstraction when cellular is introduced. `HttpDownloader`/`SecureNet` currently assume the existing network stack; a UART AT-modem socket is not automatically a WiFiClient-compatible verified TLS connection.
5. If SDK work is needed for generic ES8311 support, prepare it separately against a deliberate SDK revision. Do not patch the pinned submodule silently or add a second unrelated I2S driver inside UI code.

Browser plugins are appropriate for account setup, generic relay/fetch and declarative server integrations. They cannot supply native real-time capture, a new compiled screen or offline execution of arbitrary JS. This is established by `CrossPointWebServer.h:PluginJob` and `PluginLocations/PluginEvents.h`, not a restriction invented for this plan.

## Voice Notes resource risks

| Resource | Current owner / concrete conflict | Planning requirement |
|---|---|---|
| I2C41/42 | PMIC/PWR polling, RTC and IMU; `Axp2101.h`, WS profile | Confirm ES8311 address/clock/reset sequence and serialize multi-register operations; avoid reinitializing Wire with different pins/speed |
| I2S/audio GPIO13/14/47/21/48 | Wired codec, currently inactive `NO_AUDIO/MicInput::None` | Confirm data directions/mic routing/codec bias and clock requirements from vendor driver/schematic before enabling; SDK PDM API is not drop-in ES8311 support |
| GPIO39 | Amplifier control and optional IMU INT1 resistor route | Check actual resistor population and inactive amplifier state; capture-only need not enable speaker amp |
| UART/USB pins | USB19/20 already active, UART header43/44 left inputs, most other pins occupied/reserved | Select modem interface only after module/pin/logic-voltage checks; GP0/GP1/PWR wiring are not free general controls by assumption |
| Internal RAM/DMA | SDMMC4 KiB bounce, rendering, fonts, TLS/BLE/framework stacks | Allocate bounded capture DMA/ring buffers with correct capabilities; worker pumps capture and records dropped/overrun counts; PSRAM capacity is not DMA capability |
| SD | Existing loop and renderer share HAL mutex | Batch bounded audio writes, keep UI updates sparse, measure worst-case SD latency; never keep storage lock while waiting for render/network |
| Power | EPD ALDO3, PMIC rails/battery, existing hardware PWR cutoff | Verify modem supply/current transients and brownout margin physically; six-second PWR cutoff measured earlier can interrupt filesystem writes |
| Navigation/lifetime | Parent reader may retain Section/font resources on push | Decide whether recording overlays, pushes or replaces; explicitly quiesce expensive background work and own cancellation beyond Activity destruction |
| Sleep/wake | Explicit menu sleep, inactivity, plugin pre-sleep network and EXT1GPIO5 | Define recording stop/flush/codec/modem-off handshake; block inactivity only while needed; PWR key is not current MCU wake |
| Privacy/transport | Open AP/CORS file/relay API, credentials and persistent notes | Decide where recordings/answers are stored and exposed; authenticate/limit any new remote capability; avoid private-content logs |

## Minimal-change implementation sequence, for a later task

1. **Specify hardware and behavior:** exact modem model/interface/supply, mic path, sample rate, push-to-record vs toggle, recording duration, offline behavior, server API/auth and PWR/sleep interaction. These are required design inputs, not assumed modem choices.
2. **Make PWR a queued application event:** acknowledge in HAL as now; consume it on the main loop and route to one service. Do not start network/I2S/UI work in `pollPowerKey` and do not reinterpret PMIC IRQ38 as a held key.
3. **Validate capture alone:** implement HAL codec/capture support, bounded PCM streaming to a temporary file, stop/flush/error cleanup and measured RAM/current/overruns. For planning, mono16 kHz16-bit PCM is32,000 bytes/s (~1.92 MB/min before container overhead); this arithmetic is a proposed budget, not current firmware behavior.
4. **Add the screen:** idle/recording/saving/sending/answer/error states owned explicitly; use existing navigation/theme/i18n. Add Home and grid entry points together. Display answers through an owned bounded view/model; a reused EPUB pipeline needs its own lifetime/cache cleanup contract.
5. **Add transport separately:** first a testable request/retry/cancel adapter, then selected cellular driver. Keep SD recording independent of network availability; use stable request IDs for retry safety.
6. **Integrate shutdown:** stop capture worker, flush/journal note, release I2S/codec/modem, then permit existing panel/SD/rail teardown. Define behavior for unrecoverable PMIC power-off and battery depletion.
7. **Validate on hardware:** recording while paging, fonts→recording→TLS/AP transitions, full SD/removal/error handling, modem reconnect, PWR short/held, explicit/idle sleep, wake and worst-case peak current. Do not infer success from the earlier SD-error boot.

This sequence is a plan only; no Voice Notes source, audio initialization, modem dependency, recording file or hardware command was created by this audit.
