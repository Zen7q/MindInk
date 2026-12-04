# MindOS v1 implementation plan and evidence

## Baseline and scope

The current human request supersedes the original phased reader scope and the upstream
SCOPE.md restriction on voice features. No reader redesign or control remapping is authorized.
Branch: `mindos-v1`. Backend baseline: `06e5002`. Reader imported unchanged from local
`Reader github` commit `fc85edc`, upstream `a585ccbb9cbb6d2c54e8275fc004e70c19210da5`;
SDK `e67e889117a99f709f37c180af1a4bcc6e72e0ef`. Upstream MIT notices stay intact.
Source firmware was in a separate sibling checkout, not merged into this directory as the
prompt assumed. It is now mirrored under firmware/; that sibling is left untouched.
Read the study chat `Port CrossPoint to Waveshare ePaper`, including its final audit and
flash reports. The audit explicitly says substantial source bodies remain unread, and
actual earlier hardware verification was flash + SD-error boot, not proven EPUB reading.
Do not amplify those historical results into validation of MindOS.

## Sources / electrical constraints

- `firmware/docs/internals/02_HARDWARE_AND_PINS.md` and `firmware/PORT_NOTES.md`.
- Official Waveshare demo revision `9b12d40731a80213b927ee8a421cae4082952819`,
  cached audio sources in hardware/reference/vendor/.
- Supplied schematic and modem board PDF retained in hardware/reference/.
- TG28 datasheet V1.0, register tables 22, 41, 49, downloaded from Waveshare.
- Audio: vendor IDF es8311_bsp.h confirms MCLK13/BCLK14/WS47/input21/output48/PA39.
  Shared I2C41/42; no Wire.begin reconfiguration from audio.
- GPIO0 is never driven or used for MindOS input. The earlier MOSFET assumption was wrong:
  schematic T1 gate is wired to PWR, not a new independently controllable GPIO0 output.
- Original plan (historical; see [current runbook](MINDOS_RUN.md#cellular-signal-next-to-the-battery-ws397)): no spare exposed GPIO pair was established while UART43/44 was reserved.
  Modem RX/TX/PWREN therefore remain UNASSIGNED (-1), not invented numbers. UART1
  driver can be built, but enabling it requires an approved rewiring/pin allocation.
- MODEM_UART_LEVEL_VERIFIED=0 by default. Do not connect 4GTX/4GRX until measured or
  level-shifted; SLEEP is 1.8V and stays disconnected. VIN is Li-Po, never 5V.
- PWR is PMIC PWRON, not IRQ38 as a button. TG28 REG49 bits1/0 report falling/rising;
  REG22 bit1 enables held-key shutdown. Prior boot measured six seconds. MindOS must
  disable only bit1 and verify read-back before permitting hold-to-record; no changes to
  charging, overtemperature or low-voltage protection. TODO(verify): USB and battery tests.

## Architecture / ownership

Feature is board-gated. Add service-owned bounded state and a FreeRTOS worker; Activities
only consume snapshots and submit intents. Push one voice overlay over the reader so the
parent and its exact pagination state stay alive. A new hold reuses that overlay, never
adds an unbounded stack. Worker owns its SD handles; all access uses HalStorage mutex.
Audio startup/configuration runs at the HAL boundary, on the application task while the
renderer is quiesced; capture DMA and file/network pumping run on the worker. No codec
I2C calls concurrently with RTC/PMIC/IMU: HAL serializes access. Never hold SD/I2C locks
across network waits or requestUpdateAndWait. Explicit/inactivity sleep must stop/flush
capture and transport before unmounting SD. Raw SD ownership blocks voice recording.

Budget (estimates, not measurements): 16kHz PCM16 mono = 32kB/s; 60s = 1,920,044-byte WAV,
below server 2MiB payload limit. Bounded DMA + 4KiB I/O buffer and a worker stack; no full
PCM buffer. Retained reader RAM, renderer, TLS and JSON coexistence must be measured.
WAV first, compression omitted because no verified encoder is present. Default soft limit
60s, configurable no higher than 60s under the 2MiB contract. <400ms captures discarded.

State machines:
- capture: Idle -> Recording -> Finalizing -> Pending -> Uploading -> Accepted -> Done/Failed.
- new PWR press cancels/waits for active network operation, then records a new file.
- every finalized recording has UUID and metadata sidecar; header is patched and flushed;
  startup recovers interrupted files rather than erasing them.
- transport: configured primary -> alternate -> persistent SD queue, bounded retries/backoff.
- UI: Recording (static Запис) -> Processing -> Queued/Result; Back/default20s returns parent.
- screen saver: reuse SleepActivity existing cover/image rendering, add /screensavers selection
  and cache conversion rather than another framebuffer/decoder stack.

## API contract

`POST /api/v1/voice-note`: WAV + JSON metadata multipart, `Idempotency-Key` = note UUID,
`X-API-Key` required. Metadata: timestamp, device_id, firmware_version, language_hint,
optional reading_context {title,author,chapter,page,progress}. Canonical metadata and audio
hash detect same-ID/different-payload conflicts (409). SQLite unique identity survives restart.
Response: status, type, transcript, saved_path, answer, sources[{path,title}], legacy folder/title,
job_id. Device sends `Prefer: respond-async`: server persists and replies 202 immediately;
`GET /api/v1/jobs/{job_id}` returns final result. Response wait is bounded below25s;
upload-body transfer has its own bounded budget. Note/query intent and relevance of book
context were initially structured model decisions. Updated 2026-11-26: category
is the vault folder: Gemini compares speech with existing folders and creates a new one only if none fits; open-reader book context is attached automatically.
Context is formatted by the server, never paths
from the model. Questions use retrieved notes only. Preserve legacy /query and offline demo.

## Verification / handoff

Backend: full pytest including legacy tests, retries, concurrent identity conflicts, contextual
frontmatter and question sources. Firmware: host tests (queue/protocol/text/bitmap), format,
PlatformIO ws397 build, size report. Four independent read-only reviews required by the
imported firmware-handoff skill; main agent runs all checks. User explicitly authorized local
commits and USB flash, but never TF formatting or remote publication.
TODO(verify): actual board identity/USB availability before flash; no inferred hardware success.
TODO(verify): audio analogue gain/mic bias, PWR edges, SD stalls and recovery, reader resume,
Ukraine glyphs, TLS heap, e-paper QR scanning, real LTE power peaks and AT firmware versions.
Future image sync over modem is documentation-only.

Implementation and verification results will be appended here; this plan is not a completion claim.

## Implementation results (2026-10-21)

Backend: 66 pytest tests pass, including idempotent restart/concurrency, failed-job
retry, 60s WAV, the then model-controlled context and voice questions with sources. Ruff
passes for backend application and changed test files. Pi installer archive rebuilt.
Actual Gemini/Pi execution remains TODO(verify); the original live smoke instructions
and offline demo remain available. Docker vault is a bind mount; credentials are
not included in firmware or the release archive.

Firmware host checks: ASAN/UBSAN TextWrap (Ukrainian, emoji, long tokens, empty
lines and small output capacity), UTF-8 context bounds, WAV header, strict AT
terminal/action/registration parsing, protected paths and RadioLease transitions.
Original WS397 button-state tests pass. Initial and integrated ws397 builds passed;
final build/flash logs are under logs/ (ignored). This does not prove live audio.

Four independent review axes completed across two bounded rounds. Initial three
review turns hit service usage limits; the final targeted turns completed.
Correctness found permanent422 head-of-queue blocking and a settings61s cap;
fixed with bounded UTF-8 metadata, permanent4xx failure state, and limits at both
UI and capture boundary. Screenshot titles were already only64 bytes; voice now
uses the reader's full title accessor before bounding, avoiding a split UTF-8
screenshot title. Embedded review found partial codec shutdown; end() now uses
Espressif es8311_suspend's complete standby register sequence and keeps PA low.
Source: https://github.com/espressif/esp-adf/blob/release/v2.x/components/esp_codec_dev/device/es8311/es8311.c
Hardware sleep-current confirmation is still required. I18n review's stale GPIO0
README statement and duplicated labels were fixed. Architectural review judged the
service/task/lease structure sound; future activity-name based radio policy should
be replaced by an explicit capability if this surface grows. Final narrow fixes
were checked by main agent; no automatic third review round was run.

Latest human decision: ordinary idle paints a screensaver and enters deep sleep;
full PMIC shutdown is an explicit confirmed Settings action, never a PWR hold.
User explicitly authorizes USB flashing and local commits. GPIO0 is never driven,
TF formatting/erasure and remote publication are not authorized. Hardware acceptance
and maintenance handoff remain pending the bench checks in MINDOS_RUN.md; a built
or flashed binary is not described as production-verified.

## Existing firmware files changed

The added modules are under src/voice_notes, src/modem, lib/MindOSCodec and
lib/hal/HalVoiceAudio. No FreeInk SDK sources were changed. Existing files below
are integration points for service lifecycle, PMIC edges, menus, branding,
private voice paths and target version/build identity:

- `firmware/lib/I18n/translations/english.yaml`
- `firmware/lib/hal/Ws397Board.cpp`
- `firmware/lib/hal/Ws397Board.h`
- `firmware/platformio.ws397.ini`
- `firmware/src/activities/ActivityManager.cpp`
- `firmware/src/activities/ActivityManager.h`
- `firmware/src/activities/boot_sleep/BootActivity.cpp`
- `firmware/src/activities/boot_sleep/SleepActivity.cpp`
- `firmware/src/activities/home/HomeActivity.cpp`
- `firmware/src/activities/home/HomeActivity.h`
- `firmware/src/activities/network/CrossPointWebServerActivity.cpp`
- `firmware/src/activities/settings/AboutActivity.cpp`
- `firmware/src/activities/settings/AboutActivity.h`
- `firmware/src/activities/settings/SettingsActivity.cpp`
- `firmware/src/activities/settings/SettingsActivity.h`
- `firmware/src/components/CoverGridHomeUi.cpp`
- `firmware/src/components/CoverGridHomeUi.h`
- `firmware/src/main.cpp`
- `firmware/src/network/OtaUpdater.cpp`
- `firmware/src/network/ProtectedPaths.h`
- `firmware/src/network/WebDAVHandler.cpp`
- `firmware/src/network/html/FilesPage.html`
- `firmware/src/network/html/FontsPage.html`
- `firmware/src/network/html/HomePage.html`
- `firmware/src/network/html/RunnerPage.html`
- `firmware/src/network/html/SettingsPage.html`
- `firmware/src/network/html/shared/Footer.html.inc`
- `firmware/src/network/html/shared/Header.html.inc`
- `firmware/src/util/QrUtils.cpp`

## USB bench result

Final source commit: b4f785a. PlatformIO ws397 succeeded, 98,436 bytes static RAM,
5,493,015 bytes app flash. Application binary SHA256:
cd7288159b8ebd175d089460503db9f963b1b9ff24a4e6b531cffaf9bd79cb36.
USB upload succeeded on the explicitly identified ESP32-S3 /dev/cu.usbmodem101;
esptool verified hashes for bootloader, partition/OTA metadata and application.
TF was not formatted or erased. Logs: logs/mindos-final-build.log,
logs/mindos-flash.log, logs/mindos-boot.log.

Observed after reset: TG28 off_enable=0 (six-second cutoff disabled), RTC and IMU
found, SDMMC mounted, existing settings/recent book and SD NotoSerif discovered;
Home rendered and user input opened MindOSNotes. Startup internal free189,724,
largest131,060; PSRAM free8,329,280. At20s internal free171,284/largest114,676.
One Preferences nvs_open NOT_FOUND message occurred at first boot; startup
continued. No panic/reboot was observed in the initial25s capture. This is boot
and menu evidence only; audio/network/sleep behavior needs the bench test.

### USB-power follow-up

Actual PWR edge events were observed, but capture did not start. Main-agent
inspection found BatteryMonitor::isExternalPowerPresent has no TG28 branch;
it returned unknown/false on this board. Voice now reads VBUS_GOOD through
ws397::BatterySnapshot and the existing SDK isVbusPresent accessor, matching
TG28 REG00[5] (datasheet text). Battery threshold remains enforced when VBUS
is absent. Added serial mV/VBUS/threshold diagnostics. This is a narrow bench
fix after the bounded review rounds; independent coverage of it and hardware
acceptance remain pending. No third automatic round was launched.
Build logs/mindos-usb-power-build.log passed; final application hash is recorded
in dist/mindos-v1/SHA256SUMS. Previous hashes above refer to the first flashed image.

### Confirmed recording on the board

Final USB-powered image flashed successfully (27191ae sources), with hash
2e8df80513128efb1cc5bc9c631d06d97c5e071c8e2de113b058d82dae037af3.
In the live PWR test, TG28 reported VBUS=1; capture completed with118,784 PCM
bytes (3.712s), ok=1 and stack_free=1760, with no DMA-overflow report. This
confirms the digital capture/file-write path, not the acoustic recording quality.
Raw battery telemetry was313mV on this USB bench setup; do not infer a valid
battery reading without an installed cell and measurement. Battery operation
and ADC interpretation remain TODO(verify). A missing .result log immediately
after capture is expected while the note is queued; no server configuration or
end-to-end upload was verified. Final flash log: logs/mindos-usb-power-flash.log.
