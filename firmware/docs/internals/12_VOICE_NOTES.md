# MindOS voice notes

This fork keeps the pinned reader and its stick mapping. The imported port is
`fc85edc`, based on upstream `a585ccbb9cbb6d2c54e8275fc004e70c19210da5`, with
SDK `e67e889117a99f709f37c180af1a4bcc6e72e0ef`. Existing reader cache paths stay
`/.crosspoint`; plugin JavaScript identifiers and board identity tags stay compatible.
The embedded web pages, Waveshare boot/sleep/About, USB product, access-point name,
and OTA release source use MindOS. OTA expects `mindos-<tag>-ws397.bin` on
Zen7q/Mindink; no release existence or signing is claimed.

## Controls and power

UP/DOWN turn pages; short stick press is OK, 700ms stick press is Back.
PWR starts microphone capture while held and release stops it. It never navigates.
TG28 REG10[2] (16-second cutoff) and REG22[1] (OFFLEVEL) are cleared and
read back at boot; recording is refused unless both readbacks succeed. Charging, thermal and battery
protection settings are preserved. Both PWR edges come from TG28 REG49[1:0],
not GPIO38 as a button. GPIO0 is never driven. Source: supplied schematic and
Waveshare TG28 V1.0 datasheet. Menu shutdown uses REG10[0]. TODO(verify): hold PWR for 20–30 seconds on USB/battery.

Normal inactivity/menu sleep paints a screensaver, flushes voice files, stops
workers and Wi-Fi, then enters ESP deep sleep. The image remains visible. Wake
uses stick press, with the port's existing external pull-up. Full shutdown is
an explicit Settings item with OK confirmation; it writes TG28 REG10[0] only
after the same file/worker shutdown. Back cancels. TODO(verify): PMIC full-off
on USB may behave differently from battery; do not describe it as a measured cutoff.

## Ownership and resource budget

`src/voice_notes/VoiceService` owns one capture task and one network task for the
life of the process. Activities own only UI snapshots. One voice overlay is
pushed over the current reader, preserving its object and exact page. No worker
holds Activity pointers. Main-task codec setup/teardown uses RenderLock; vendor
ES8311 register access reuses Wire on 41/42. Capture uses I2S0 RX DMA, a 4096-byte
buffer and an 8192-byte task stack. The network stack is 16384 bytes. These are
budgets, not stack high-water measurements. Codec teardown uses Espressif es8311_suspend register standby (ADC, DAC, analog
bias and clock shutdown), with the speaker PA held low; compare actual sleep
current before/after recording. DMA overflow marks capture failed
instead of silently treating missing audio as valid.

All file handles use HalStorage's recursive lock, with each open/seek/read/write
serialized and no network wait inside a storage critical section. Sleep asks
workers to stop, waits up to 18s, and defers sleep if they have not acknowledged;
SD is never detached while a voice worker is still using it. Raw USB storage
blocks recording. New holds cancel prior network work without waiting on the UI.
Wi-Fi transport acquires an atomic RadioLease before starting and releases it
after disconnect. ActivityManager reserves foreground ownership before entering
network-capable screens; a pending transition requests cancellation and waits
across UI loop passes for the worker to release its lease. Reader page turns and
new recording overlays continue without waiting. Raw USB storage additionally
waits for capture and network worker acknowledgments before SD handover.
TODO(verify): radio handover timing under TLS and reader network transitions.

60s at 16kHz/PCM16/mono is 1,920,044 bytes including WAV header. This fits the
2MiB backend limit. No compression is claimed. A <400ms capture is discarded.
Each note has a random 128-bit id, immutable `.json` metadata, `.wav`, optional
`.accepted` server job, `.result` and `.failed` records under `/mindink/notes`.
The WAV header is checkpointed every 8KiB and repaired from file length after
reboot. This cannot guarantee FAT32 survival after arbitrary power loss.
The local list is capped at 100 entries; delete local entries when full. Failed
entries require explicit Retry and retain their WAV. Deleting locally never
removes an Obsidian file. Queue retry delays are bounded to ten minutes.

A single global network worker owns a 16KiB response buffer. Results must fit
that bound. Metadata is capped at 4KiB. No full audio buffer is allocated in PSRAM.
Screensaver decoding temporarily requests one panel-sized PSRAM buffer (~48KiB)
for the cached 1-bit image; allocation failure falls back to the original screen.
Book cover mode reuses the existing reader conversion. The custom image cache
keys path, size, mtime and dimensions. TODO(verify): SD modification timestamps,
corrupt same-size cache files, image decoder limits and memory under TLS.

## Protocol and modem constraints

Wi-Fi and modem implement `BackendTransport`. Wi-Fi and Modem modes use only the selected transport. Auto tries Wi-Fi first,
then modem, then retains the SD queue.
`POST /api/v1/voice-note` is multipart `audio` plus JSON `metadata`, with
`X-API-Key`, UUID `Idempotency-Key`, and `Prefer: respond-async`.
202 means persisted server job; poll `GET /api/v1/jobs/{job_id}`. Same identity
and same payload reuses the job; changed payload gets 409. Manual retry can
resubmit a failed job with its original identity. The network response timeout
is 15s versus backend default foreground budget 25s. Body transfer has a separate
finite budget. The server supplies transcript, path, type, answer and sources.

Question classification uses speech intent. Category is the vault folder: Gemini
compares speech with existing folders and creates one only if none fits. Book association is the automatic recording-time reader snapshot, never a
category decision. Reading context remains untrusted data. A supplied snapshot
adds book/author/chapter/page frontmatter to new notes; path containment and the
no-overwrite rule remain active.

All new GPIO constants live in `include/config.h`. Audio pins come from official
Waveshare demo revision `9b12d40731a80213b927ee8a421cae4082952819` (cached in
`hardware/reference/vendor`). The WS397 header maps UART1 RX to GPIO43 and TX
to GPIO44. PWREN remains unassigned. Shared builds leave the UART level gate
off; the local assembly profile enables status polling and HTTPS uploads. See the
[runbook](../../../MINDOS_RUN.md#cellular-signal-next-to-the-battery-ws397) for
voltage and GPIO43 startup isolation requirements. VIN goes to LiPo, never 5V;
SLEEP stays disconnected.

The modem uses its built-in HTTPS stack with server CA verification and SNI,
not PPP. SIMCom A76XX AT V1.06 and HTTP(S) application note V1.02 are retained in
hardware/reference. HTTPDATA's 153600-byte limit cannot carry a 60s WAV; the driver
uses CFTRANRX and HTTPPOSTFILE for a staged multipart file. UART chunks are paced
because the module header lacks RTS/CTS. TODO(verify): actual A7672E firmware's
CFTRANRX capacity, prompt/URC order, HTTPPOSTFILE raw HTTP request behavior,
CCERTDOWN/CA format, certificate clock, TLS failure cleanup,
power-enable polarity and peak-current supply. Strict length-framed HTTPREAD
never scans response bytes for OK. On 2026-11-25 the corrected app completed
real HTTPS GET (200) and multipart POST (202) on the assembled device; SIM READY,
RSSI 26–28 and CEREG=5 confirmed roaming. A 202 reply confirms durable server
acceptance, not completed transcription or a saved note. Later the current note
was confirmed saved in the vault and its completed result received over LTE.
The Pi generation model was changed to gemini-3.5-flash-lite after real
gemini-3.8-flash requests returned 429 RESOURCE_EXHAUSTED.

## New UI and settings

New Ukrainian labels are centralized in `src/voice_notes/Strings.h` by explicit
human request; these screens intentionally do not follow upstream English-fallback
translations yet. Entry keys remain in english.yaml for the existing settings UI.
Settings are saved separately in `/mindink/settings.json`; credentials stay in
`/mindink/config.json`. See root `sd-card.example`. Font/gain/threshold values do
not change reader settings. Result text scrolls with UP/DOWN; OK opens View,
Retry and local Delete. Back returns; default timeout is 20s, zero disables it.
Local list rows include timestamp, state and recognized text when available.

About contains embedded thresholded MindInk/GitHub assets, two generated QR codes,
board, version, build date and free memory. URLs live in config.h. Original SVGs
are in assets; regenerate with scripts/generate_mindos_assets.cjs and sharp.
Third-party notices are listed in root THIRD_PARTY_LICENSES.md.

TODO(verify): microphone bias/gain, sample polarity/mono slot, 60s card stalls,
PWR release latency, repeated overlay holds, all four orientations, Ukrainian
і/ї/є/ґ glyphs, list paging, result timeout and exact reader-page return,
QR scanning from a real panel, and battery current in sleep/full shutdown.
Future image sync over modem is intentionally not implemented.

## External-power modem uploads and voice display (2026-11-25)

The external-power profile supports uploads without driving PWREN. Each session
ends stale HTTP state, replaces the CA certificate, removes its previous staged
request and uses `HTTPPOSTFILE` with `send_header=0`. The staged file contains the
HTTP request line, literal CRLF headers (including authentication, UUID,
`Prefer: respond-async`, and user agent) and multipart body. GET job polls use
the same raw-request mechanism. TLS still verifies the configured server CA.
AT V1.06 sections 13.2.1, 16.2.8 and 19.2.2 define this protocol.

After a binary prompt, cancellation completes the announced frame before cleanup
and never posts the cancelled request. This can delay sleep until staging and its
acknowledgement finish (420 s transfer plus 120 s acknowledgement budgets).
Frame size is checked against detected baud and pacing before a binary prompt;
unsupported size/speed combinations remain queued without entering data mode.
A lost prompt or incomplete frame quarantines UART requests until both ESP and modem are power-cycled together; PWREN is physically unavailable. TODO(verify): recovery after ESP reset
while the independently powered modem is receiving a frame. Do not reset the ESP
mid-upload. Stage/command names and HTTP status are logged without credentials.

WS397 themes hide the simulated physical-button footer and reclaim its height.
Voice status uses the existing bitmap font at up to 3x scale, without another
framebuffer. Pending recordings keep the result view awake for up to ten minutes,
then show an honest timeout with retry actions; the audio remains queued. The
configured result timer starts after a terminal response. Back still exits.
Typed per-note state from VoiceService controls waiting and sleep. Completed
notes reject Retry; questions are labelled as answers rather than saved notes.
The optional poll audio handle is never flushed/closed when absent; the host
shim checks this HAL contract after a live assertion exposed the missing guard.
Results show category, title and full note body. Technical paths/UUIDs and the
saved-confirmation label are hidden. Book metadata has its own panel/action. TODO(verify): final screen appearance, maximum recording length,
all four display orientations, and repeated record/upload/sleep transitions.

Host UART regression: `python3 firmware/test/modem_transport_host/run.py`.
The harness compiles the production FSM with only transport-type/HAL test shims;
it covers roaming, HTTP framing, repeat requests, cancellation during both CA and
request frames, and lost-prompt quarantine. It does not emulate cellular or TLS.

## Note cards and recording-time book association (2026-11-26)

The list retains UiListActivity/FreeInkApp input and viewport ownership. Blank
fixed-height rows publish the hit areas; firmware draws the matching rounded
cards in that same screen build. Six visible-card cache slots are bounded by
WS397's oriented screen; only a changed viewport or note revision reads SD.
The detail uses the existing framebuffer, built-in fonts, and BMP cover cache.
No per-screen task or second framebuffer is added. Estimated extra live strings:
up to six preview bodies (200 Unicode scalars each), bounded title/category/book
metadata, and a separate full-text PSRAM buffer of at most 262145 bytes. The checked
allocation never falls back to internal RAM. JSON replies remain below 16 KiB.
The parent list remains alive while a detail is pushed; runtime heap peaks need
hardware measurement. Existing HAL readers and thumbnail generation own I/O.

Category is Gemini's independent semantic field; book association is determined
by a render-locked reader snapshot when recording starts. Local paths and precise
text offset are stripped from wire metadata. The on-card snapshot is immutable.
Opening a book replaces the activity stack, then overrides the normal saved
position once, after load; this prevents reader exit from overwriting the jump.
Missing or renamed files remain an explicit error. Existing legacy notes can
show the captured title/page but cannot recover a missing local path by guessing.

Legacy result enrichment updates only job JSON and the replaceable device result
cache. It never rewrites saved vault notes. Active recording replies take priority
over background upgrades. TODO(verify): all four orientations, long Cyrillic
labels/body, no stale actions after record/back/delete, coverless books, missing
files, return to chapter/page after font changes, and repeated recording/sleep.

The device opts into `?display=1`: metadata plus a short preview, no duplicated
transcript/full body. Semantic results use version 2; complete local device
projection/caches use version 3. Legacy version 1 stays unsealed until its body is loaded and its category is
derived from the existing saved folder, without moving or rewriting the note. `GET /api/v1/jobs/{id}/body?offset=N` returns at most 2048
Unicode scalars (including JSON escaping, below 16 KiB). Up to 32 chunks cover
65536 scalars/262144 UTF-8 bytes. The worker writes `.body.part`, checks character
progress and byte totals, replaces `.body`, then commits metadata/removes WAV.
A cancelled or failed transfer retains the audio/result and never claims Done.
One bounded 60-second retry per chunk handles the existing API rate-limit window.
Complete-body acquisition has a ten-minute scheduling budget plus an in-flight
bounded transport call. Large-body line counts are cached; wrapping yields to
FreeRTOS every 64 lines. The same renderer never needs another framebuffer.

### Recording corrections (2026-11-26)

WS397 bypasses the generic power-hold sleep action. The board HAL configures and
reads back both held-PWR shutdown controls before recording; this is a register
policy check, not a measured long-hold result. No pin changes.
Menu shutdown and inactivity sleep remain; recording keeps the inactivity guard.
Each immutable metadata file stores `record_order`, derived as max remaining
sequence +1 at capture start. No extra persistent counter or task. This field
is removed before upload. Legacy entries sort by server acceptance time when
available, otherwise device timestamp/FAT time; unknown old order cannot be
reconstructed. The device cache requests `recorded_at` once for older results
and uses it for a missing RTC date. Server dates are UTC; RTC dates retain local
time. Cards share one left inset, 170-pixel row pitch and separate date, category,
title and preview baselines.

TODO(verify): hold PWR for 20–30 seconds without reset, release ends one capture;
newest note stays first after sleep/reboot; near-capacity SD start latency, all
orientations, long titles/book badges and unavailable RTC.

### Independent TG28 16-second cutoff

TG28 V1.0 printed page 25 REG10[2] enables a separate PWRON 16-second shutdown.
Clearing only OFFLEVEL (REG22[1]) does not disable that timer. `beginPowerKey()`
now clears and reads back both bits before allowing capture through
`voicePowerSafe()`. This remains a board-HAL policy; no new pins/tasks/settings.
Read-modify-write preserves protection controls and menu soft-off REG10[0].
Startup logs report `16s_enabled=0 offlevel_enabled=0 verified=1` on success.
TODO(verify): hold/release PWR 20–30 seconds, battery-only and USB, menu power-off.

### Return to Notes after capture (2026-12-03)

The hold-to-record screen routes directly to the existing notes list once the
capture task leaves Recording, including its short WAV-finalization state. The
full-screen processing view is skipped for this flow; the existing worker keeps
uploading in the background and the list refreshes on its normal revision signal.
The list replaces the activity stack: a reader saves progress on exit, and Back
from Notes returns Home. Book association was already captured at record start.
Manually opening an unfinished card retains its existing detail/status view.
Checked allocation failure keeps the old detail view rather than losing input.
The destination keeps the existing busy-worker sleep guard and a ten-minute
pending-result grace period for the capture flow. Manual sleep/Back remains
available. No new tasks, protocol changes, or performance optimizations.
TODO(verify): release after a normal/short recording, hard recording cap, capture
failure, recording from reader/list/detail, About/Home return, and background LTE.

### Note latency optimizations (2026-12-03)

The newest active recording is selected first even after returning to the notes
list. Uploads and polls reuse the modem's HTTP configuration and uploaded CA
while work remains, with a ten-minute / forty-request bound. SIM readiness and
network registration are still checked. This reuses modem setup, not a guaranteed
persistent TCP/TLS socket. Certificate verification and SNI remain enabled.
Changes to the host, APN, CA path or CA content force full setup. Failed reused
GET polls have one cold retry; POST retries retain the existing idempotent queue.
Ambiguous binary-transfer state remains quarantined until a physical power cycle.
The worker owns the small session cache. HTTP cleanup acquires the existing
background radio lease when idle, on config reload and before stopping. When a
foreground screen owns the radio, cleanup waits until a later idle pass or the
next worker's cold setup; no AT commands bypass ownership. No new task, GPIO
allocation or SD format is added.

The server wakes its durable queue immediately on submission and favors new
recordings over retries. One Gemini call returns the transcript and note plan,
including a category selected against existing folders. Saving the Markdown and
committing the visible result precede embedding. A transactional SQLite outbox
retries indexing after restart; indexing failure cannot demote a saved note.
Semantic search may briefly omit a new note until indexing completes. Existing
transcript/plan checkpoints remain readable. Reconciliation yields between files
when foreground processing is busy. An in-flight API call is not preempted.

Host checks cover one-call SDK serialization, queue wake/priority, durable index
retry/deletion, CA/APN/host/expiry invalidation, bounded GET recovery and previous
UART cancellation/quarantine cases. TODO(verify): repeated real LTE recordings,
network loss/recovery, idle/sleep cleanup and Ukrainian transcription quality.
Measure device-to-visible-note latency before claiming a numerical speed gain.

### Fast short-note path and microphone audit (2026-12-04)

Automatic UART-rate changes are disabled. The firmware discovers the modem's
existing rate without sending IPR/IPREX writes. Discovery includes the cached
rate, 115200, intermediate rates and manual-listed high/low rates. Each probe
is logged; up to sixteen candidates are tried with duplicates skipped and
cancellation between probes. Rates above 921600 are discovery-only: requests
refuse them before binary upload. Successful AT probing alone cannot validate
sustained UART traffic.

Fast UART uses one-millisecond receive and per-256-byte upload pacing; slower
rates keep the previous pacing. The same pacing enters the bounded frame budget.
No new task, pin or receive buffer is added. UART payload duration/rate and
capture gain/ADC volume are logged without content. Real link reliability and
note latency still require device verification.

Modem POST no longer forces an asynchronous response. The existing bounded
foreground window may return a ready note directly; queued work still falls back
to the durable queue/polling path. Waiting callers recheck retry schedules under
the processor lock, avoiding a stale caller bypassing a newly deferred job.
With inline=1, ready short bodies may share the display response. Inline content
is capped at 4096 UTF-8 bytes and 8192 serialized JSON bytes. Larger notes or older
servers retain chunk retrieval. The device validates the expected byte length,
writes text through .body.part, and removes the inline field before caching result
metadata. Existing .body/.result formats and old clients remain compatible.

One user-spoken 8.448-second WAV had peak -27.56 dBFS, RMS -47.49 dBFS, no samples
near full scale, and negligible DC. The supplied Ukrainian test phrase was
transcribed correctly. This sample establishes low level, not a defective mic or
the cause of every reported recognition error. Gain remains unchanged pending
further samples; no clipping/quality fix is claimed. Temporary one-shot server
capture was disabled after collecting the sample. Private audio is not committed.
The host-only scripts/audio_audit.py reports numeric levels for further diagnosis.

## Journal layout and untimed capture (2026-12-13)

Notes uses dated journal rows: time in a left gutter, category, two title lines,
two preview lines, and an optional book/page footer. The selected row has a thick
vertical rule. Existing UiListActivity owns input and viewport; the six-card cache
is refreshed on revision, viewport or visible-row-count changes. Metrics and font
line heights determine row geometry. No framebuffer, task or font is added.
About shows only `by BinioDev`.

Capture defaults to no elapsed-time cutoff. `record_limit_seconds=0` means hold
PWR until release; optional 10–60 second limits remain in Voice Settings. The old
`record_seconds` cap is intentionally not migrated. Audio is streamed to SD using
the existing 4096-byte buffer. SD write failure, device shutdown, and RIFF/FAT32's
32-bit file bound still stop capture; this is not infinite storage.

Recordings over 60 seconds use authenticated, sequential, idempotent minute-sized
WAV parts. Each transport reads an upload window of the existing WAV with a
44-byte synthetic header; no full-recording copy enters RAM. The modem's existing
bounded frame transfer/cancellation protocol is unchanged. The backend checkpoints
parts in SQLite, validates offsets, sizes, metadata and content identity, then
creates one durable note job. Duplicate parts resume at the next missing part.
Unsubmitted uploads expire after seven inactive days; successful replay refreshes
retention. Uploads already owned by a durable job never expire through this path.
Transcription is checkpointed per minute and audio for that part is released only
after its transcript is durable. One organization pass chooses a category against
existing folders for the combined transcript. Short recordings keep the existing
one-call path. The API request limit stays 2 MiB; existing books/query behavior
is unchanged. Long recordings need the matching backend; an older server rejects
the new route and the local WAV remains available for retry. Provider/context,
disk-space and network limitations still apply; long LTE uploads are not instant.

Checks: backend replay/conflict/gap/restart and partial transcription recovery;
production modem host tests cover WAV slice framing and existing cancellation.
Hardware plan: release after >60 seconds, verify one note with both portions;
retry after a lost part acknowledgment; inspect narrow/landscape journal layout,
newest-first selection, opening a book at its captured page, and PWR release.

### Compact rows and visible focus (2026-12-13)

The follow-up journal layout reduces padding and date-heading size without
shrinking title/body fonts. At the shipping 24/29-pixel font advances, row pitch
is 203 pixels, fitting three complete portrait rows for all current themes.
Titles still wrap to two lines; a one-line title no longer reserves a blank line
before its preview. Landscape and larger user fonts retain as many complete rows
as fit. Existing UiListActivity owns selection and scrolling.

Only the selected entry has a light-gray dithered background and a line beneath
the last title line. The former vertical selection rule is removed. No new task,
framebuffer, fonts, allocations or persistent state is introduced. Host checks
exercise production row geometry and the shared viewport across theme paddings,
selection follow, title lengths, and book/footer separation. Device checks:
three portrait entries, clear focus while moving the stick, opening the focused
note and Back, long titles/book attachments and both landscape orientations.

### Open-note journal view (2026-12-13)

Opened notes use a larger existing title font (Noto Sans18 in portrait, UI12 in
landscape; Noto Sans14 for OMIT_FONTS builds), readable UI12 body text, and a
scroll indicator. Title height and body viewport share one geometry contract.
Only the linked book title appears beneath the note heading. Per the final user
choice, there is no cover, author/page panel or bottom attachment block; more
space belongs to the text. Cover-thumbnail generation is no longer invoked when
opening/updating a note. The immutable captured book/page remains intact and the
existing OK Actions > Open book page still opens it. Input and delete/retry flows
are unchanged; pending/recording screens retain their existing behavior.

No new font assets, tasks, framebuffer or persistent state are added. The existing
bounded full-text PSRAM allocation remains. Host geometry checks cover title
lengths, linked/unlinked notes, portrait/landscape, and the last visible body line.
Device plan: read and scroll a long note, Back to the correct list selection,
linked title without cover, OK Actions > Open book page, missing book file,
plain note using the extra text space, and font/orientation changes.
