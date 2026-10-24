# Memory, tasks and safety

## Actual pools and historical measurements

WS397 is configured as N16R8: 16 MB flash, 8 MB OPI PSRAM. `HalMemory.cpp:getInternalHeap/getPsramHeap` queries capabilities separately (free/total/minimum/largest). `ESP.getFreeHeap()` alone is not proof a DMA/stack/internal allocation can succeed; the largest compatible contiguous block matters. `allocatePsram` is explicit and does not silently spend internal RAM on PSRAM failure.

Earlier on this user's **SD-error screen**, internal free214,332/total291,452/min210,636/largest147,444 and PSRAM free8,336,120/total8,388,608/min8,336,120/largest8,257,524 bytes were recorded (`ports/ws397/FLASH_RESULT.md`). These were not collected again here and say nothing conclusive about a font-heavy EPUB, TLS, AP or future recording session. Linked static RAM81,196 bytes and app5,317,040 bytes are prior build figures, not dynamic heap measurements (`ports/ws397/VALIDATION.md`).

## Significant working sets

| Object / phase | Size or bound | Evidence / implication |
|---|---:|---|
| Native 1-bit panel plane | 48,000 bytes | 800×480/8; profile and display/reader code; snapshots/gray planes can multiply this |
| EPUB gray strip | 8000 bytes at native width | `EpubReaderActivity::renderContents`, 80 rows; optional full-plane overlap buffers also exist |
| SDMMC DMA bounce | 4096 bytes internal DMA | `SdmmcBlockDevice::begin`, eight512-byte sectors; persistent until end |
| Multipart upload | 4096 bytes heap buffer | `CrossPointWebServer.h:UploadState/FontUploadState` |
| WebDAV COPY | 4096 bytes task stack | `WebDAVHandler::handleCopy`; existing exception to small-stack-buffer guidance |
| CSS input per stylesheet | 128 KiB maximum input | `Epub.cpp` CSS loader; input limit is not all-resident-rule memory size |
| Pixel-cache band | intended24 KiB ceiling plus spare row | `PixelCache.h:begin`; height/block constraints can refuse caching |
| Resident TTF source | up to6 MiB each subject to heap checks | `SdCardFontSystem::openTtfSource`; sources/styles share faces but can occupy much of PSRAM |
| Streamed TTF prefix | up to1 MiB per source | Same function, PSRAM/headroom gated |
| TTF reader glyph budget | 1 MiB /4096 glyphs on PSRAM | `loadTtfFamily`; UI/style/variant caches add more |
| Dictionary definition | capped64 KiB | `Dictionary.h`; dictzip inflate working state is additional |
| Web relay body | capped32 KiB | `CrossPointWebServer::handleRelay`; TLS state is additional |
| Crypto Base64 field | capped64 KiB encoded | `handleCrypto`; decoded buffers/key operations add working memory |

These are source bounds, not simultaneous peak measurements. Do not add them mechanically and call the result a measured maximum. PSRAM helps fonts/images, but peripheral DMA, some stacks, TLS and framework allocations still compete for internal SRAM.

`lib/Memory/Memory.h:makeUniqueNoThrow` handles the first object/array allocation without exceptions. It does not make allocations inside that object's constructor, strings or STL growth fallible. `shrinkToFit` explicitly allocates a replacement vector because libstdc++ shrink_to_fit can be ineffective with exceptions disabled. `WordStore`/`ParsedText` reduce per-word allocation churn; raw new, make_unique and growing strings/vectors still exist elsewhere. OOM coverage is not universal.

SDK `MemoryManager.h` provides cache sinks, pressure watermarks, named retained task-stack slots and bump arenas. Those APIs' existence is not proof every reader component registers a sink or uses a static stack. Its full implementation/call-site coverage remains TODO(verify).

## Task / interrupt map

| Context | Creation / stack / priority | SD access and confidence |
|---|---|---|
| Arduino application loop | `main.cpp` uses 24 KiB loop stack in vector-font builds | Boot, persistence, Activity loops, cooperative layout, HTTP/WebDAV, plugin drains and sleep definitely touch SD |
| `ActivityManagerRender` | `ActivityManager::begin`; 16 KiB when PSRAM, otherwise8 KiB; priority1; core1 on dual-core | Activity paint paths read fonts/pages/images and may build sections/save progress; definitely SD |
| BLE startup `ble-start` | `lib/BlePageTurner/src/SdkRadio.cpp` task creation,3072 bytes,priority2 | Worker body not fully audited; no SD claim made |
| BLE connection `ble-conn` | SDK `BleKeyboardHost.cpp`,4096 bytes,priority3 | Optional connection work; worker SD reachability not fully audited |
| SDK optional `fi_input` | `InputManager.cpp` async API,4096 bytes | HAL currently calls synchronous update; do not count optional async API as an active WS task |
| SDK optional `audio_play` | `AudioManager.cpp`,8192 bytes,priority10/core0 | Not a base-linked/started WS audio service; not current recording support |
| Framework Wi-Fi/lwIP/event/NimBLE/timers/idle | Arduino/ESP-IDF/NimBLE runtime | Exact active names/cores/high-water marks require a runtime capture; not established by this audit |
| Display BUSY ISR | `EpdBus.cpp:epdBusyIsr` | Gives semaphore from ISR; no SD, allocation, parsing or UI navigation |
| Optional touch IRQs | SDK input drivers | No touch selected for WS397; no evidence they are active here |

The stale main-file comment about rendering on the loop does not override `ActivityManager::begin/renderTaskLoop`: there is a separate renderer. "Background" chapter work is incremental on existing loop/render contexts, serialized by RenderLock; no pagination xTaskCreate was found in the Section/parser orchestration. Runtime radio tasks can come and go, so this is a source task map, not a measured complete scheduler dump.

## Locks and ordering

**Render mutex:** nonrecursive RAII `RenderLock`, implementation in `ActivityManager.cpp`, header `RenderLock.h`. It protects current-Activity/render state and transitions. `requestUpdateAndWait` asserts it is neither on the render task nor holding this lock and allows only one registered waiter. A callback that waits for a render while holding the lock can deadlock. Pop result callbacks are deliberately invoked after unlock.

**Storage mutex:** recursive FreeRTOS mutex in `HalStorage.cpp`. Each HAL operation and HalFile close/destruction serializes the SDK filesystem and its shared DMA bounce buffer. An unwrapped raw SDK filesystem call can bypass this protection; a new service must use HalFile. A seek then read on a **shared handle** is still a multi-operation logical transaction and needs appropriate ownership beyond individual-operation locking.

**Store mutex:** `PersistableStore<T>` serializes load/save for that store. Render-side reads intentionally avoid acquiring it: a save can hold the store mutex while waiting on SD; acquiring it from render would introduce lock-order hazards. Resave happens after load unlock. New settings readers must follow the same snapshot/ownership design, not add reader locking reflexively.

**Power lock:** `HalPowerManager::Lock` manages CPU frequency modes under a mutex and is not a nestable reference-counted performance lease; attempting nested acquisition logs/ignores according to implementation. Do not hold it across unrelated service lifetimes without checking policy.

**I2C:** `Axp2101.h` uses global Wire and read/modify/write helpers without an application-wide multi-register lock. PMIC edge polling runs on loop while battery/status reads may occur in render. Existing core Wire locking does not by itself prove an entire codec-init or read-modify-write sequence is atomic. Introduce a documented shared-bus policy before a recording worker uses codec/PMIC/RTC/IMU concurrently.

Other synchronization includes render notifications/waiter portMUX, atomic render/model flags and a GIF cover-generation mutex (`Epub.cpp`). Not all framework/SDK mutexes were audited; a future modem task cannot assume these are the only locks in the system.

## Watchdog, logging and error behavior

`src/util/TaskWatchdog.h:resetTaskWatchdogIfSubscribed` checks registration before reset. WebServer startup deliberately avoids serving-task subscription; a comment elsewhere saying it is subscribed is stale. The interrupt watchdog and framework scheduling remain separate. Adding more reset calls does not make a long CPU/lock stall safe.

`HalSystem.cpp` wraps panic abort/backtrace, performs bounded IRAM-safe retention, stores a marker/message and up to32 stack windows in RTC_NOINIT, and writes `/crash_report.txt` on a later successful SD boot. Brownout/reset without the capture marker is not necessarily a captured software panic. `Logging` supplies retained last-log data; the complete logger implementation was not read. Never log future bearer tokens, raw recordings or private answers by default.

Reader failures include SD-error boot routing, failed protection/metadata loads, layout OOM abandonment, invalid-cache rebuild, image fallback and checked buffer failures. This is not a full fault-injection result. Progress and cache temp replacement are separate from durable annotation recovery; see [05](05_FONTS_STORAGE_CACHE.md).

## What PSRAM changed in this port

The port enables `BOARD_HAS_PSRAM`; upstream gates consequently activate vector-font discovery/rendering, larger font budgets, PSRAM-capable Home/UI and the larger render/loop-stack choices. The port itself adds memory logging and a self-test Activity, **not custom larger caches or a recording task** (`platformio.ws397.ini`, `VectorFontSupport.h`, `SdCardFontSystem.cpp`, `UITheme::supportsCoverGrid`, `ActivityManager::begin`). Actual EPUB+font+AP peaks remain unmeasured. Before audio work, measure both pools and largest blocks at every transition, plus stack high-water marks and recording overrun/drop counters.
