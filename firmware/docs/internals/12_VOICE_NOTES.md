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
TG28 REG22[1] is cleared and read back at boot to disable its timed PWR cutoff;
recording is refused if this cannot be verified. Charging, thermal and battery
protection settings are preserved. Both PWR edges come from TG28 REG49[1:0],
not GPIO38 as a button. GPIO0 is never driven. Source: supplied schematic and
Waveshare TG28 V1.0 datasheet. TODO(verify): hold beyond six seconds on USB/battery.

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

Wi-Fi and modem implement `BackendTransport`. Configured primary is tried first,
then the other transport, then the SD queue. Auto currently means Wi-Fi first.
`POST /api/v1/voice-note` is multipart `audio` plus JSON `metadata`, with
`X-API-Key`, UUID `Idempotency-Key`, and `Prefer: respond-async`.
202 means persisted server job; poll `GET /api/v1/jobs/{job_id}`. Same identity
and same payload reuses the job; changed payload gets 409. Manual retry can
resubmit a failed job with its original identity. The network response timeout
is 15s versus backend default foreground budget 25s. Body transfer has a separate
finite budget. The server supplies transcript, path, type, answer and sources.

Question classification and book-context use are model decisions for Ukrainian,
Polish and English; the device does not classify by keywords. Context is untrusted
input. Only an explicit model context decision adds book/chapter/page source
frontmatter. Existing path containment and no-overwrite rules remain active.

All new GPIO constants live in `include/config.h`. Audio pins come from official
Waveshare demo revision `9b12d40731a80213b927ee8a421cae4082952819` (cached in
`hardware/reference/vendor`), not guessed numbers. No safe exposed modem UART
pair is established with header UART43/44 reserved. Modem RX/TX/PWREN remain -1
and MODEM_UART_LEVEL_VERIFIED=0; default firmware cannot turn on LTE. A revised,
verified pin allocation and level measurement/shifter are required before enabling.
VIN goes directly to LiPo, never 5V; SLEEP stays disconnected.

The modem uses its built-in HTTPS stack with server CA verification and SNI,
not PPP. SIMCom A76XX AT V1.06 and HTTP(S) application note V1.02 are retained in
hardware/reference. HTTPDATA's 153600-byte limit cannot carry a 60s WAV; the driver
uses CFTRANRX and HTTPPOSTFILE for a staged multipart file. UART chunks are paced
because the module header lacks RTS/CTS. TODO(verify): actual A7672E firmware's
CFTRANRX capacity, prompt/URC order, escaped USERDATA CRLF headers, HTTPPOSTFILE
multipart behavior, CCERTDOWN/CA format, certificate clock, TLS failure cleanup,
power-enable polarity and peak-current supply. Strict length-framed HTTPREAD
never scans response bytes for OK. No real LTE success is claimed.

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
