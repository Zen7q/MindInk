# Firmware internals: overview

Snapshot: CrossPoint `fc85edc` on `waveshare-3.97-port`; comparison base `a585ccbb9cbb6d2c54e8275fc004e70c19210da5`; FreeInk SDK `e67e889117a99f709f37c180af1a4bcc6e72e0ef`. These are local pinned revisions, not a claim about today's remote HEAD. Evidence: `ports/ws397/upstream-revision.txt`, `git log`, `.gitmodules` and the SDK gitlink.

This is an implementation-based architecture map with an explicit coverage ledger, **not certification that every line of the repository has been understood**. Fully read files, range studies and all remaining tracked paths are distinguished in [09](09_GLOSSARY_AND_INDEX.md). Unresolved details are in [10](10_OPEN_QUESTIONS.md). Coverage: 101 fully read files, 43 partial/diff/symbol studies and 33 additional SDK manifests parsed, from 2032 tracked application/SDK files (gitlinks excluded). The remaining 1855 files are inventory-only. No firmware source, existing documentation, build output or device state was changed for this research.

## Repository and ownership

| Area | Responsibility and evidence |
|---|---|
| `src/main.cpp` | `setup`, `loop`, `enterDeepSleep`: composition, boot, global policy and shutdown |
| `src/activities/` | `Activity`, `ActivityManager`: screen lifetime, navigation, rendering and results |
| `src/components/` | `UITheme`, `UiAppHost`, theme implementations: shared visual policy and SDK UI bridge |
| `src/network/` | `CrossPointWebServer`, `HttpDownloader`, `OtaUpdater`, `WebDAVHandler`: transfer and update services |
| `lib/hal/` | `HalGPIO`, `HalStorage`, `HalDisplay`, `HalPowerManager`: reader-facing hardware contracts |
| `lib/Epub/`, `lib/Txt/`, `lib/Xtc/` | `Epub`, `Section`, `Txt`, `Xtc`: parsing, disk caches and document access |
| `lib/GfxRenderer/`, `lib/EpdFont/` | `GfxRenderer`, `FontCacheManager`, `SdCardFont`, `TtfEpdFont`: pixels, text and glyph caches |
| `freeink-sdk/libs/` | Reusable board profiles, hardware drivers, UI, font, networking and protection libraries; selected through `platformio.ini:[base].lib_deps` |
| `scripts/`, `.github/`, `test/` | Build generation/patches, CI and host tests; `platformio.ini:extra_scripts`, `.github/workflows/ci.yml`, `test/CMakeLists.txt` |
| `ports/ws397/` | Port instructions, recorded validation and bundled OFL font; these are evidence of earlier work, not tests performed during this audit |

The normal direction is Activity → reader/application service → HAL → SDK → peripheral. The SDK's `BoardConfig::ACTIVE` supplies hardware identity; `ws397::configure()` replaces its stock BOOT-based input mapping before `InputManager::begin()`. Existing applications also call SDK UI/network/protection APIs directly: HAL isolation is strongest for hardware and storage, not a universal wrapper around every SDK feature. Evidence: `lib/hal/HalGPIO.cpp:begin`, `lib/hal/Ws397Board.cpp:configure`, `src/activities/UiListActivity.h`, `src/network/OpdsHttpTransport.cpp`.

## Main flows

### Boot

1. `src/main.cpp:setup` holds power rails, starts serial diagnostics and initializes panic retention (`HalSystem::begin`). It consumes a retained silent-restart request and initializes GPIO and power policy.
2. `HalGPIO::begin` applies WS397 controls, initializes SDK input and enables the PMIC PWR edge. `setup` classifies wake/reset causes, initializes IMU and RTC, then mounts storage.
3. A failed mount initializes the display/fonts and shows the SD error Activity; it returns before ordinary settings/state and reader initialization. The self-test build instead starts its diagnostic Activity. This is why an SD-error boot is not a reading-session memory measurement.
4. With SD mounted, `setup` loads state, settings, recent books, credentials/tokens/passphrases, theme and plugin subscriptions. RTC UTC time is offered to `trustedtime::adopt`; the trusted floor is restored from **NVS**, not SD (`lib/TrustedTime/TrustedTime.h:init`). BLE and frontlight initialization follow their capability/policy paths.
5. `setupDisplayAndFonts` initializes the display/renderer, creates the ActivityManager render task, registers built-in fonts and discovers SD fonts. `setup` selects splash, persisted-sleep or silent resume and chooses reader/home/recovery/crash routing. The wake contact is absorbed before normal interaction.

### Open a book

1. File browser, home or library calls `ActivityManager::goToReader` (`src/activities/ActivityManager.cpp`). Images dispatch to `BmpViewerActivity`; XTC/XTCH to `XtcReaderActivity`; reflowable documents to `EpubReaderActivity`.
2. `ReaderActivity::onEnter` verifies the file, clears the remembered open-book path, prepares the selected SD font/orientation and calls `loadBook`.
3. `EpubReaderActivity::loadBook` creates `Epub`, obtains metadata/CSS caches, sets the image extractor, restores progress and loads link/bookmark/clipping state. `Epub::load` routes TXT/Markdown through `Txt` instead of ZIP/XML.
4. `EpubReaderActivity::renderBook` creates/loads the required `Section`. Missing layout pages are built incrementally from cached HTML or streamed ZIP content, serialized to SD, then deserialized for painting.
5. `renderContents` prewarms fonts, paints text/images/status, performs the selected panel update and saves changed progress. `ReaderActivity::rememberBookOnceRendered` records recent/open-book state only after a successful page paint.

### Turn a page

1. `main.cpp:loop` calls `MappedInputManager::update` once; `HalGPIO::update` updates debounced contacts and the WS gesture classifier.
2. `ReaderUtils.h:detectPageTurn` interprets remapped directions, side-key policy, hold policy and tilt. `EpubReaderActivity::loop` checks overlays and a 200 ms turn/render guard, and may queue one pending turn.
3. `EpubReaderActivity::pageTurn` changes the page index or transitions spine items. Releasing a still-building Section can persist a partial section cache (`Section::suspendBuild`). It requests a render, rather than drawing inside the input callback.
4. `ActivityManager::renderTaskLoop` takes `RenderLock` and calls the current Activity's renderer. `renderBook` resolves the page; `renderContents` submits BW/grayscale stages through `HalDisplay` and the SDK SSD1677 driver.

### Sleep

1. A WS reader-menu Sleep result invokes `EpubReaderActivity::onReaderMenuConfirm`: repaint the reader synchronously, then `HalPowerManager::requestMenuSleep`. The next main-loop iteration calls `enterDeepSleep`. Inactivity can also enter this function.
2. `enterDeepSleep` prepares BLE and the Activity/session state, persists trusted time and state, and emits plugin sleep events. A subscribing plugin can request a bounded Wi-Fi connection/drain before sleep; sleep is not guaranteed to be network-free (`main.cpp:deliverSleepPluginEvents`).
3. `ActivityManager::goToSleep` displays the sleep Activity. Quick Resume persists the framebuffer as `/.crosspoint/sleep_frame.bin`; other modes remove a stale saved frame (`main.cpp:enterDeepSleep`).
4. Wi-Fi is stopped, IMU enters standby, the display sleeps and `Storage.shutdown` stops SDMMC. `HalPowerManager::startDeepSleep` handles rail policy, then `ws397::sleepWithStickWake` floats reset GPIO46, waits for center release, and arms EXT1 ANY_LOW on GPIO5. The SDK enters deep sleep.

### Upload over Wi-Fi

1. Home File Transfer → `CrossPointWebServerActivity` → network-mode selection. STA uses `WifiSelectionActivity`; AP uses `startAccessPoint` with the open `CrossPoint-Reader` SSID.
2. `startWebServer` owns a `CrossPointWebServer`; its `begin` registers HTTP:80, WebSocket:81, discovery UDP and WebDAV. `CrossPointWebServerActivity::loop` pumps services synchronously; there is no dedicated application HTTP task here.
3. HTTP `/upload` invokes `handleUpload` for multipart chunks and `handleUploadPost` for completion; WebSocket events use `onWebSocketEvent`. All file operations route through `Storage`/`HalFile`. Cache invalidation must accompany replacing a book; see `clearBookCache` in `src/util/BookCacheUtils.cpp` and the individual completion paths.
4. Exit stops services/Wi-Fi and refreshes plugin state; some transitions use a silent reboot to recover fragmented heap. Endpoint declarations and limitations are catalogued in [06](06_CONNECTIVITY.md), with unread handler details explicitly marked.

## Verification answers

### 1. Stick press → screen

Physical UP is GPIO4, DOWN GPIO6, center GPIO5. `ws397::configure` maps them to raw Left/Right/Confirm, with raw Back/Power/Up/Down unassigned. SDK `InputManager` debounces; `HalGPIO::update` feeds its stable levels plus the raw center contact to `Ws397ButtonState::update`.

UP/DOWN retain level/edge events. A released center before 700 ms emits both Confirm edges in one frame. At/after 700 ms, it emits both Back edges and consumes the remainder of the hold. `heldTime` returns zero for these synthetic clicks; center is never exposed as a held Confirm. Initial `WaitForRelease` consumes the wake contact. Evidence: `lib/hal/Ws397ButtonState.h:update`, `test/ws397/Ws397ButtonStateTest.cpp:main`.

`MappedInputManager::mapButton` then applies saved front-key remapping. Under default mapping, UP/Left means previous and DOWN/Right next; orientation-follow settings can reverse the apparent direction (`isNavDirectionSwapped`, `ReaderUtils.h:detectPageTurn`). In a reader, Confirm release opens its menu; Back first follows footnote history when present, otherwise uses reader back-navigation policy. **Long center means Back, not previous page**. A direction produces `pageTurn`, a render notification, a locked `renderBook`/`renderContents`, then an SSD1677 waveform. Evidence: `src/activities/reader/EpubReaderActivity.cpp:loop/pageTurn/renderContents`, `src/activities/reader/ReaderUtils.h`.

### 2. First-open SD writes and second-open reads

There is no single unconditional write list: prior library/cover work, settings, protection, available pages, CSS and plugins change it. For a plain uncached EPUB with no pre-existing metadata, `Epub::load` creates its path-hashed `/.crosspoint/epub_<hash>/` directory, streams container/OPF/TOC processing through `BookMetadataCache`, writes `book.bin` using temporary spine/TOC files, and can write `css_rules.cache` after extracting/removing temporary CSS files. `ContentOpfParser` also uses a manifest `.items.bin` temporary. See `lib/Epub/Epub.cpp:load`, `lib/Epub/Epub/BookMetadataCache.cpp:beginWrite/endWrite`, `lib/Epub/Epub/parsers/ContentOpfParser.cpp`.

The first requested chapter additionally writes `html/<spine>.html` via a temporary HTML extraction and `sections/<spine>.bin` via a temporary section build. Section files include page serialization, page/anchor/paragraph/list-item/visible-offset lookup tables and optional partial-build watermarks. Images are extracted lazily; pixel caches and cover/thumbnail BMPs are conditional. Progress goes through `progress.bin.tmp` to `progress.bin`; remembered book/recent JSON changes after painting. Bookmarks are a separate global JSON store, and loading a book alone does not require creating a bookmark. Evidence: `Section::startBuild/commitBuildFile/suspendBuild`, `EpubReaderActivity::loadBook/renderContents`, `ProgressFile.h`, `ReaderActivity::rememberBookOnceRendered`, `BookmarkFile::save`.

On a warm second open, `Epub::load` reads `book.bin` and inspects/loads CSS cache as needed. `loadBook` reads progress and any saved links/bookmarks/clippings; `Section::loadSectionFile` validates layout parameters and reads cached page/LUT data; images/fonts may still read SD. A partial section can resume rebuilding and write more data; a settings/CSS/version mismatch rebuilds layout. Opening is therefore **not read-only even with warm caches**. Exact sector counts/order for the user's EPUB remain TODO(verify): no file-I/O trace was collected, and no book was opened on hardware during this audit. See [05](05_FONTS_STORAGE_CACHE.md).

### 3. Partial/full selection and interval

`ReaderUtils.h:displayWithRefreshCycle` uses FAST normally, HALF when the counter reaches one, then resets the counter to `SETTINGS.getRefreshFrequency()`. The more complex EPUB `renderContents` also accounts for AA, image pages, forced cleanup and asynchronous stages. `CrossPointSettings.h:refreshFrequency` defaults to `REFRESH_10` only for WS397; `SettingsList.cpp` exposes the display setting. Saved settings override defaults. `CrossPointSettings::getRefreshFrequency` maps choices to 1/5/10/15/30 pages or an effectively infinite counter for Never; forced/cold/gray cleanup can still refresh independently.

HAL names alone are insufficient: `Ssd1677Driver.cpp:ssd1677StickyConfig`, selected for `Board::WsEpaper397`, uses FAST sequence `0xFF`, FULL `0xF7`, and HALF falls back to `0xF7` because `halfSeqOverride == 0`. Cold/gray controller state can promote a requested FAST to an absolute clean (`displayImpl`). Change the user interval through settings; changing its default requires `CrossPointSettings.h`, not waveform edits. LUT changes require separate visual/hardware validation.

### 4. Deep-sleep wake

GPIO5 low wakes EXT1; the CPU restarts into `setup`, not the old Activity instruction pointer. `HalGPIO::getWakeupReason` recognizes deep-sleep EXT1; `verifyPowerButtonWakeup` accepts profiles with `input.power < 0`. `ws397::configure` releases RTC GPIO5 ownership and the display reset hold, and resets the classifier's wake suppression. SDK input, PMIC polling, power, IMU, RTC and SD mount initialize again. Settings/state and selected font are reloaded. The retained state selects persisted sleep resume, and display/ActivityManager initialization precedes restored frame/book routing. The saved frame is consumed/removed by the resume path; later rendering rebuilds a valid controller baseline. The held wake click is consumed until release. Evidence: `main.cpp:setup/setupDisplayAndFonts`, `HalGPIO::begin/getWakeupReason/verifyPowerButtonWakeup`, `Ws397ButtonState::update`, `Ssd1677Driver::displayImpl`. Physical wake/current on this user's card-equipped unit remains TODO(verify).

### 5. Tasks and SD access

Application `loopTask` runs boot/input/activity loops, incremental layout, HTTP/WebDAV, persistence and shutdown. `ActivityManagerRender` runs Activity rendering, page-cache/image/font reads and some section/cache/progress writes. They share the HAL's recursive SD mutex, including file close/destruction (`lib/hal/HalStorage.cpp:StorageLock`, `HalFile::Impl`). Incremental layout is cooperative work on these existing tasks, not a third pagination thread.

Optional BLE startup (`lib/BlePageTurner/src/SdkRadio.cpp`) and SDK BLE connection work (`BleKeyboardHost.cpp`) create additional tasks. SDK display BUSY completion is an ISR/semaphore, not a file-writing thread (`EpdBus.cpp:epdBusyIsr`). SDK asynchronous input/audio task APIs exist but their existence does not mean WS397 starts them. Framework Wi-Fi/lwIP/event/timer/idle tasks also exist; their exact runtime list and stack high-water marks were not captured. No SD use is established for the BLE worker bodies in this audit. See [07](07_MEMORY_AND_TASKS.md) for evidence and limits.

### 6. PWR and Voice Notes attachment

The existing hook is `lib/hal/Ws397Board.cpp:onReservedVoiceNotePowerPressed`, called by `pollPowerKey` from `HalGPIO::update` after acknowledging TG28 REG49 bit1. It currently logs only. It does not emit logical Power or keep the inactivity timer alive. A future HAL event should be consumed by an application service/main-loop dispatcher; navigation and recording must not run inside an ISR or a PMIC register helper.

A `VoiceNotesActivity` can follow `Activity`/`UiListActivity` with owned answer/recording state and deferred navigation. Home integration requires coordinated edits to `HomeActivity` count/index/activation/label code and `HomeMenuItem`, plus CoverGrid UI when enabled. The menu is not a generic runtime Activity plugin registry. Browser JS plugins cannot install native microphone drivers. Resources competing with recording/modem work include shared I2C41/42, audio GPIO13/14/47/21/48 and amplifier/IMU GPIO39, internal DMA RAM, SD bandwidth, panel refresh locks, PMIC peak current, cellular transport and sleep/wake policy. ES8311 recording support is not currently supplied by the WS profile (`NO_AUDIO`, `MicInput::None`). See the planning-only [08](08_EXTENSION_GUIDE.md).
