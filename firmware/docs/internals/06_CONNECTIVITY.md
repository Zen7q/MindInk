# Connectivity and web API

## Network lifecycle

`CrossPointWebServerActivity` owns transfer mode/state and the server. Its states are MODE_SELECTION, WIFI_SELECTION, AP_STARTING, SERVER_RUNNING and SHUTTING_DOWN (`src/activities/network/CrossPointWebServerActivity.h`). STA delegates connection selection to `WifiSelectionActivity`; AP creates SSID `CrossPoint-Reader`, channel1, up to four clients, with `AP_PASSWORD=nullptr`. It provides wildcard DNS on port53 and mDNS hostname `crosspoint`. These are checked-in defaults, not a runtime SSID/password measurement.

`startWebServer` installs cancellation checks and starts `CrossPointWebServer`; Activity `loop` pumps requests, monitors disconnects and permits recovery for up to five minutes. `preventAutoSleep/skipLoopDelay` are true while serving. `onExit` stops transfer/network resources; some Wi-Fi transitions use silent restart to reclaim fragmented heap. Evidence: `CrossPointWebServerActivity.cpp:onEnter/onExit/startAccessPoint/startWebServer/loop`, `SilentRestart.h`, `main.cpp` silent-resume handling. Full Wi-Fi scan/authentication and Calibre activity bodies were not line-audited.

`CrossPointWebServer::begin` requires STA connectivity or AP mode, disables Wi-Fi sleep, enables autoreconnect and CORS, starts HTTP port80 and WebSocket port81, and discovery UDP local8134 with discovery ports54982/48123/39001/44044/59678. It explicitly does not subscribe the serving task to the task watchdog because blocking WebServer client waits can exhaust the window; lower-level reset helpers are conditional. A later relay comment claiming watchdog subscription is stale relative to this code.

The server uses synchronous Arduino `WebServer`, not AsyncWebServer. Slow inbound/outbound work blocks that calling Activity loop. `suspendTransferServices` frees idle WebSocket/discovery buffers around outbound TLS, preserving an active upload; cleanup resumes them. Do not add concurrent modem/HTTP calls to this stateful implementation without a transport/concurrency design.

## Every explicitly registered HTTP route

Source of truth for every row: `src/network/CrossPointWebServer.cpp:begin`, route registration lines204–271; named handlers in the same file. This is a complete registration catalogue for this snapshot. It is not a complete schema/error-code audit of all 3100+ handler lines; inspected and uninspected bodies are distinguished in [09](09_GLOSSARY_AND_INDEX.md).

| Method | Path | Handler / contract |
|---|---|---|
| GET | `/` | `handleRoot`: embedded home page |
| GET | `/files` | `handleFileList`: embedded file UI |
| GET | `/js/jszip.min.js` | `handleJszip`: gzip JS asset |
| GET | `/assets/web.css` | `sendStaticContent`: CSS asset |
| GET | `/assets/icons.svg` | `sendStaticContent`: icon sprite |
| GET | `/assets/crosspoint-icon.svg` | `sendStaticContent`: application icon |
| GET | `/api/status` | `handleStatus`: device/transfer/plugin status |
| GET | `/api/files` | `handleFileListData`: directory listing, optional `path` |
| GET | `/download` | `handleDownload`: `path` resource download |
| POST | `/upload` | `handleUpload` chunk callback + `handleUploadPost` completion; multipart file, query `path` |
| POST | `/mkdir` | `handleCreateFolder`: form `name`, optional parent `path` |
| POST | `/rename` | `handleRename`: form `path`, new `name`; file-only rename via clipping-aware move |
| POST | `/move` | `handleMove`: form `path`, destination `dest` |
| POST | `/delete` | `handleDelete`: `path` or `paths` arguments |
| GET | `/settings` | `handleSettingsPage`: embedded settings UI |
| GET | `/api/settings` | `handleGetSettings`: visible key/type/value/options/range metadata |
| POST | `/api/settings` | `handlePostSettings`: JSON object of keys; validates known types/ranges then saves |
| GET | `/fonts` | `handleFontsPage`: embedded fonts UI |
| GET | `/api/fonts` | `handleFontList`: discovered font families |
| POST | `/api/fonts/upload` | `handleFontUploadData` + `handleFontUpload`: multipart family/font upload |
| POST | `/api/fonts/delete` | `handleFontDelete`: JSON request; full schema not audited |
| GET | `/api/opds` | `handleGetOpdsServers`: configured catalogue servers |
| POST | `/api/opds` | `handlePostOpdsServer`: server configuration JSON |
| POST | `/api/opds/delete` | `handleDeleteOpdsServer`: remove server configuration |
| GET | `/api/plugins` | `handlePluginList`: JS-bearing plugin name/dir/title/mount records |
| GET | `/plugin` | `handlePluginFile`: `name` and safe single-component `file` |
| GET | `/plugins-run` | `handlePluginRunnerPage`: browser-side background runner |
| POST | `/api/plugin-jobs` | `handlePluginJobSubmit`: `{plugin,action,args?}` → id |
| GET | `/api/plugin-jobs/claim` | `handlePluginJobClaim`: `plugin` → leased job/claim or id0 |
| POST | `/api/plugin-jobs/complete` | `handlePluginJobComplete`: `{id,claim,ok,result?}`; rejects stale running claim |
| GET | `/api/plugin-jobs/status` | `handlePluginJobStatus`: `id` → state/result or unknown |
| POST | `/api/relay` | `handleRelay`: `{plugin,method,url,headers,body}`; raw response plus relay status/headers |
| POST | `/api/crypto` | `handleCrypto`: operation plus Base64 fields; wolfSSL hash/random/AES/RSA/PKCS12 primitives |
| POST | `/api/fetch` | `handleFetch`: URL/destination/headers, optional offset/maxBytes; staged resumable SD transfer |
| POST | `/api/book-key` | `handleBookKey`: path, Base64 16/32-byte content key, optional nonnegative expires |
| POST | `/api/plugin-fs` | `handlePluginFs` + `handlePluginFsUpload`: small-file/streamed temporary plugin writes |
| GET | `/api/wifi` | `handleGetWifiNetworks`: saved network configuration |
| POST | `/api/wifi` | `handlePostWifiNetwork`: saved network JSON |
| POST | `/api/wifi/delete` | `handleDeleteWifiNetwork`: delete saved network |
| fallback | other URLs | `handleNotFound`; WebDAV handler also participates; inspect precedence before adding a catch-all |

`/upload` rejects unsafe filenames, protected credential paths and existing-file collisions, allocates a checked 4096-byte batching buffer, removes partial files on failure/cancel, then clears the new book's cache and marks library index dirty on success. Thus ordinary browser upload does not silently replace an existing book; WebDAV PUT has different replacement semantics (`handleUpload`, `WebDAVHandler::raw/handlePut`).

`handleGetSettings` hides obfuscated string values, reports `hasPassword`, and skips web-hidden/action-only settings; each response item uses a bounded 512-byte serialization buffer. `handlePostSettings` applies declared type/range setters and saves settings. Handler persistence does not itself prove every active Activity refreshes every changed setting immediately; investigate live-change semantics when extending settings.

Font upload validates family/filename and accepts vector filenames only with detected PSRAM, otherwise cpfont; first bytes are checked later in the multipart path. Evidence: `handleFontUploadData` around2897–2970 and `FontInstaller` validation calls. Old port documentation saying web supports cpfont only does not describe this current branch accurately.

## WebDAV

`WebDAVHandler::canHandle/handle` accepts OPTIONS, PROPFIND, GET, HEAD, PUT, DELETE, MKCOL, MOVE, COPY, LOCK and UNLOCK on resource paths. This is a generic path handler, not twelve additional `/api/...` routes.

| Method | Actual behavior / evidence in `WebDAVHandler.cpp` |
|---|---|
| OPTIONS | Advertises DAV class1 and method list (`handleOptions`) |
| PROPFIND | Streams XML resource/children metadata; missing/infinity Depth becomes1, not recursive infinity (`handlePropfind/getDepth`) |
| GET/HEAD | Streams file or headers; directory GET405, HEAD200; fixed fallback modification date (`handleGet/handleHead`) |
| PUT | Raw chunks stage `<path>.davtmp`; parent must exist; end closes, removes old destination and renames; completion clears book cache (`raw/handlePut`) |
| DELETE | Rejects root/protected path, removes only empty directories; files use `removeBookFile` for cache/clipping cleanup |
| MKCOL | Rejects body/existing path/missing parent, then mkdir |
| MOVE | Destination header, Overwrite default true; clears old cache and calls `ClippingStore::moveBook` |
| COPY | Files only; 4096-byte stack copy buffer, overwrite support; no directory copy |
| LOCK/UNLOCK | Dummy compatibility replies; no real resource lock enforcement |

Path normalization is distinct from authorization. `isProtectedPath` rejects dot-prefixed segments and named hidden folders. `ProtectedPaths.h:isSensitivePath` adds case/canonicalization/8.3-alias handling for Wi-Fi/OPDS/KOReader credential paths on file/plugin APIs; WebDAV has its own rules. `handlePropfind` does not first invoke `isProtectedPath` before reporting the requested resource: direct hidden-resource metadata disclosure and short-alias behavior deserve a dedicated security test. No network exploitation was performed here.

COPY's read loop treats `bytesRead<=0` as end without separately marking a negative read as failure; a fault can plausibly produce a truncated successful copy. PUT remove/rename is not power-loss atomic. These are source-level concerns, not newly observed device failures.

## Plugins and remote service boundaries

`PluginLocations` discovers direct child folders across historical/visible/hidden roots; earlier roots win names, and `.installing` quarantines incomplete installs. Global `pluginsEnabled` gates discovery. `plugin.js` executes in the **browser**; `device.json` describes catalogue/background requests, not arbitrary native code. `PluginEvents.h` whitelists reader.open/exit/session, book.downloaded and sleep.enter, writes `events.jsonl` outboxes and later drains synchronous request/download handlers. Failed delivery stays queued (at-least-once), so future server operations need idempotency.

The six fixed web job slots have 24-byte plugin/action buffers, 192-byte args/result buffers and ten-minute leases (`CrossPointWebServer.h:PluginJob`). A runner page must be open to execute JS jobs. `handleRelay` caps a collected response at32 KiB; `handleFetch` stages `.part` with requested offset validation and caps requested segments at4 MiB. Crypto Base64 input fields are capped at64 KiB. These capabilities do not provide on-device recording or a native Activity loader.

The AP is open by default and registration enables cross-origin API access. No authentication middleware is installed in `begin`; this is not a complete endpoint authorization/security audit. Adding private voice recordings, modem credentials or answer data requires an explicit local-network exposure/authentication policy before reusing generic file/relay APIs.

## OPDS, downloads and other network consumers

`OpdsHttpTransport::get/postForm/resolveUrl` adapts SDK OPDS transport to `HttpDownloader`, carrying Basic/Bearer/custom headers, Accept/Accept-Language and optional error-body capture. `OpdsBookBrowserActivity`, OPDS settings/store/token modules and SDK `libs/network/Opds` are the integration surface. Their full feed/auth/pagination implementation was not read; do not equate the inspected adapter with verification of every OPDS1/2/OAuth flow.

`HttpDownloader.h` declares streaming fetch, form POST, download and POST-to-file with cancellation/progress/error status. It advertises CA-verified HTTPS, origin-sensitive credentials, redirect/resume behavior, TLS free-heap floors40,000/20,000 largest-block, and optional downgrade-to-HTTP behavior. `PluginHttp.h` shares bounded declarative transport/token/template helpers with plugin events/catalogues. Exact certificate exceptions, downgrade callers, timeout/resume/error cleanup and transport fallback need full body review before cellular reuse. Header comments may lag implementations, as the OTA example below demonstrates.

Other consumers include KOReader progress sync (`lib/KOReaderSync` and `KOReaderSyncActivity`), Calibre (`CalibreConnectActivity`), LCP fulfilment/protection (`LcpDevice`, passphrase store, SDK ContentProtection), BLE page-turner (`lib/BlePageTurner` and SDK BleKeyboardHost), NTP (`HalClock`, `TrustedTime`) and plugins. These are not removed by hiding File Transfer. WebDAV serving PDF merely assigns a MIME type; it adds no PDF rendering support.

## OTA and SD firmware update

`OtaUpdater.cpp:checkForUpdate` streams GitHub latest-release JSON, picks `crosspoint-<tag>-<board>.bin` (`x3-x4` special case), and returns NO_UPDATE if that asset is absent. WS board tag is `ws397` (`FirmwareBoardTag.cpp`). Current upstream CI/release availability of that custom asset is not established locally.

`installUpdate` in this snapshot streams through `HttpDownloader::fetchUrl` directly into `esp_ota_begin/write/end`, scans the first14 bytes for chip identity and the entire stream for mismatched board tags, aborts on failure, and sets the boot partition only after verification. The comment in `FirmwareFlasher.h` saying OTA first stages to SD is stale: **the implementation is authoritative**.

SD update uses `firmware_flash::validateImageFile/flashFromSdPath` and `ota_boot::switchTo`: the declared checks include magic, segments, XOR checksum, optional SHA trailer, chip/board and size. The raw SD flashing implementation was range/symbol-read, not fully audited. `FirmwareBoardTag.h` explicitly permits untagged images; the tag is a compatibility guard, not a signature/authenticity guarantee. `OtaUpdater::isUpdateNewer` ignores sscanf conversion counts, so malformed tags can reach comparisons with uninitialized version variables; record as a concrete code concern, not evidence of a bad official release.

## Web UI build

Source assets are `src/network/html/` (Home/Files/Settings/Fonts/Runner, assets, shared includes and jszip). `scripts/build_html.py` scans `src`, resolves HTML include comments before minification, preserves selected whitespace blocks, gzip-compresses with deterministic timestamps, emits `.generated.h` PROGMEM byte arrays and SHA-derived ETags. `sendStaticContent` serves the compiled assets. Edit original HTML/CSS/JS/includes when authorized; generated headers are build output. Full browser UI scripts, bundled jszip internals and all API response compatibility were not read during this audit.
