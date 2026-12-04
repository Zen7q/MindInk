# MindOS controls and native sleep image

Latest requirement (2026-10-22): remove the added screensaver mechanism entirely
and restore the existing reader tool: /sleep, /sleep.bmp and image-viewer selection.
This supersedes the custom picker released in 46f77b3. Comparison base: 46f77b3.
The previously approved optional-module removals and EN/UK/RU/PL remain unchanged.

## Existing tool restored

SleepActivity uses the native Sleep screen setting. Custom first reads /sleep.bmp
in the root of SD, then chooses a BMP from /.sleep or /sleep, then falls back to
the logo. The added VoiceConfig image-path priority has been removed; neither
old /screensavers images nor voice-configuration image/screen-mode fields override
the native file. Added picker/preview/cache source files, menu action, translations
and configuration fields are removed. No image files on SD are deleted.

Open a JPG/JPEG or BMP through Settings → System → Browse Files. In the existing
image viewer, press OK, confirm Sleep image. In ordinary (non-transparent) mode,
BMP is copied to /sleep.bmp. JPEG uses the existing decoder and temporary bitmap
conversion and selects Custom. When a transparent mode is already active,
BMP/PNG keeps that mode and updates /sleep-overlay.bmp or /sleep-overlay.png
instead; choose Custom first if a BMP should replace the ordinary sleep image. No new converter,
file format, image-selection screen, cache, worker, setting or allocation is added.
PNG selection remains available only in the existing transparent-overlay modes. Native button hints/confirmation are clarified in all
four retained languages.

Selecting an image now disables timeout Quick Resume on WS397, which previously
could keep the current page instead of displaying the chosen sleep image.
The existing mode-settings save is checked; failure restores previous in-memory
mode/timeout values and reports failure. A successfully copied /sleep.bmp remains
on disk even if the separate mode save fails; the files are not one transaction.
Other board profiles retain their prior mode-save behavior.

## Device checks

TODO(verify): open a JPG/BMP, select Sleep image, confirm /sleep.bmp is created,
then enter idle sleep and verify this image appears. Repeat with timeout Quick
Resume initially enabled: selecting the image must disable it. Restart and check
persistence. With /sleep.bmp absent, check random BMP selection from /sleep.
Back on confirmation must leave the current root image unchanged. Check settings
write failure shows failure rather than Done. Do not erase SD or /.crosspoint.
Verify reader orientations and transparent-overlay PNG/BMP behavior separately.

The prior real board checks established boot, SDMMC, RTC and 8 MiB PSRAM; they do
not establish the new image-selection behavior. Current review/build/upload
results are recorded below after verification.

## Candidate verification

Formatting wrapper and git diff --check passed. Host gesture/helper/layout tests
passed, as did five existing confirmation-translation checks. A focused sanitizer
harness compiled the actual doSetSleepCover body with fake storage/config owners
for WS397 and non-WS397: existing root BMP selection, JPEG decode failure,
settings-write failure, timeout handling and transparent mode retention passed.
This checks mode/error branches, not real file writes or image conversion.
The harness source is /tmp/mindos-native-sleep-check.cpp. Generated-language
sanitizer checks confirm only EN/UK/RU/PL in the picker and translated native
Sleep image labels. Candidate build evidence: logs/mindos-native-sleep-candidate-build.log.

All four independent read-only reviews completed against candidate
3471349644299f19f76691199a54586c34543491c1e3ac27a45c0d143e2a41a6.
Correctness, architecture and embedded reviews were clean. The documentation
finding about BMP selection in transparent modes was corrected and checked by
the main agent; no firmware behavior changed for that correction.

Final ws397 and ws397-selftest builds passed
(logs/mindos-native-sleep-final-build.log). Normal app: 88,844 bytes static RAM,
4,801,923 bytes flash. Final ELF contains the native viewer/custom renderer and
none of the removed picker/preview/renderer symbols. Native root/folder rendering
and JPEG-to-BMP conversion match their original 8e456f5 implementations exactly.
USB upload subsequently passed on the matching ESP32-S3 44:b1:76:b9:76:34,
/dev/cu.usbmodem101. All flashed blocks passed hash verification
(logs/mindos-native-sleep-usb-flash.log). A 20-second serial capture confirms
SDMMC mounting, RTC discovery, 8 MiB PSRAM and entry into Home/Settings without
a captured panic (logs/mindos-native-sleep-boot.log). This installs the restoration;
actual image selection and displayed sleep images remain TODO(verify).
Release: dist/mindos-native-sleep-update.zip.

## Fix: selected image was replaced by the moon icon

The owner observed that native image selection succeeds and Custom is selected,
but timeout sleep retains the current screen with a small moon at the bottom
left. That icon is drawn by renderLastScreenSleepScreen. The old timeout condition
entered that branch whenever quickResumeSleepScreen was enabled, even if Custom
was selected. Changing only the mode could preserve this independent preference.

WS397 now uses the selected Sleep screen mode as its single authority. Only the
explicit Quick Resume mode retains the current page. The separate timeout override
is hidden from device/web settings and its settings-side auto-enable logic is
inactive for WS397. Other boards retain the old timeout override behavior.
Both framebuffer persistence and rendering call the same settings-owned decision
method, avoiding different mode decisions during sleep. A sleep log records the
selected mode, timeout origin and resulting Quick Resume decision. There are no
new allocations, tasks, image formats or image storage changes.

Host regression test: firmware/test/test_sleep_screen_policy.py compiles the real
C++ decision method and enum definitions for both profiles under ASAN/UBSAN.
All 72 combinations of nine modes, timeout origin and old override on/off pass.
The test is registered with the existing host CMake suite. Test evidence:
logs/mindos-sleep-priority-tests.log. This is a separate logical fix from the
native-tool restoration, compared against 435c6a6.

TODO(verify): on the device, select Custom with an existing valid /sleep.bmp,
let the inactivity timer expire and confirm the image replaces the page and
moon. Restart and repeat. Explicit Quick Resume must still retain the page and
moon. Ordinary logo/cover/blank modes must also honor their selection.

Additional human request: rotate the Notes icon90 degrees left. The SVG group
now rotates -90 degrees around (16,16); the existing asset generator regenerated
the 32x32 PNG and 128-byte bitmap. Exact pixel comparison against a left rotation
of the previous PNG passed using the existing sharp runtime. No layout, icon
size, resource lifetime or input behavior changes. Other brand assets are unchanged.
The host CMake SleepScreenPolicy registration also passed via ctest
(logs/mindos-sleep-priority-ctest.log).

Final priority/icon change verification: all four initial independent read-only
reviews completed against 61df6a5c61e1e831c17e42900d5826bd2342243170ed524e5fb473168f0b5bae.
The USER_GUIDE timeout qualifier finding was fixed. All four targeted follow-up
reviews covered the icon addition and docs against
cb2a534dbe77b3cb344685b2a16bdf7537d8ec756ad9057b2ecabd66cdce5290;
no verified issue remains. Final ws397 and ws397-selftest builds passed after
asset generation (logs/mindos-sleep-priority-verified-build.log). Normal build:
88,844 bytes static RAM, 4,801,383 bytes app flash. The actual method/enums host
sanitizer regression and registered CTest both passed. No allocation or image
storage changes were introduced. Human requested continuation of the mode fix
and explicitly requested the left rotation.

The priority/icon revision was subsequently uploaded successfully to the matching
ESP32-S3 44:b1:76:b9:76:34 on /dev/cu.usbmodem101. All flashed blocks passed hash
verification (logs/mindos-sleep-priority-usb-flash.log). The actual image-after-
timeout and icon appearance checks remain TODO(verify) on hardware.

Post-upload serial capture: 75 seconds, normal Boot → Home → Settings → Home,
SDMMC and RTC initialized; no captured panic or error
(logs/mindos-sleep-priority-boot.log). Navigation occurred during the capture,
so the inactivity timer did not fire. The physical sleep image remains a device
check; startup evidence does not establish its appearance.

## Auto image and About author (2026-10-22)

The owner confirmed the selected-image sleep fix works and requested a random
image mode plus “by BinioDev” under the About logo. Comparison base: 33db5a1.
Auto image is appended as mode 9 for WS397; existing saved values 0–8 keep
their meaning, and other profiles retain nine modes. The native BMP folder
selector is reused, merging /sleep and /.sleep, skipping /sleep.bmp and falling
back to the logo if no valid folder image is available. Custom keeps its
root-file priority. Recent-image avoidance is bounded and can still repeat.
No new decoder, image copy, task, framebuffer, persistent field or GPIO is added.

WS397 uses a scrolling UiListActivity for the ten sleep modes so the final
option remains reachable in landscape. It owns a fixed ten-entry StrId array
and one checked, temporary child allocation; the existing Settings parent
retains ownership while selection is open. Cancel leaves the mode unchanged;
a failed settings save restores the previous in-memory value. All four built-in
languages include the option and exact author credit. About layout reserves an
extra text line in portrait and landscape.

Initial evidence: actual enum/method ASAN+UBSAN regression passes 76 policy
combinations and checks stable mode ordinals; About layout sanitizer checks
pass for 480×800 and 800×480. The candidate normal build compiles successfully
(logs/mindos-auto-image-candidate-build-2.log).

TODO(verify): place at least three valid BMP photos in /sleep, select Auto image,
sleep/wake several times and confirm folder images appear even when /sleep.bmp
exists. Restart to check selection persistence. Check Custom still shows its
single image, and an empty Auto folder set falls back to the logo. Verify the
last mode is reachable in both orientations and About author/QR cards do not
overlap. No SD files should be removed for this test.

Four independent read-only reviews (correctness, architecture, embedded,
i18n/docs) found no actionable issue in candidate SHA256
7fdd3c2740fafbb5e294c3a051aeb058b51a18f403b14b7bd7d7cda29eaa659f.
No review fixes or additional review round were required. Five existing
translation tests pass; actual generated EN/UK/RU/PL string lookups pass under
ASAN/UBSAN (logs/mindos-auto-image-generated-i18n.log). About geometry evidence:
logs/mindos-auto-image-about-layout.log. User authorized this additive feature
and requested no clarification questions; the existing native image mechanism
and settings ownership are retained. Physical checks above remain pending.

Final ws397 and ws397-selftest builds both pass after the final substantive
change (logs/mindos-auto-image-final-build.log). Normal static RAM: 88,844 bytes;
app flash: 4,803,703 bytes. Self-test static RAM: 88,244 bytes; app flash:
4,621,235 bytes. Format wrapper and git diff --check pass.

Uploaded successfully to ESP32-S3 44:b1:76:b9:76:34 on /dev/cu.usbmodem101,
with four verified flash hashes (logs/mindos-auto-image-usb-flash.log). A
25-second serial capture reaches Home and reports 8 MiB PSRAM without a panic
(logs/mindos-auto-image-boot.log). It includes Preferences nvs_open NOT_FOUND;
startup continues and settings load from file. This capture does not verify
physical Auto image rendering or author appearance. Release archive:
dist/mindos-native-sleep-update.zip.

## PWR voice wake (2026-10-22)

Human reports that PWR cannot wake the device and requests hold-to-wake-and-
record. Base: c1fb382. Existing WS397 sleep arms only the wheel RTC GPIO5.
The schematic maps TG28 IRQ to GPIO38, which is outside S3 RTC GPIO0–21.
This revision uses GPIO light sleep for normal WS397 standby, preserving the
selected e-ink image and stopped storage/display/radios. Other boards retain
their existing behavior. Standby current is higher than deep sleep and needs
measurement; no quantitative battery-life claim is made.

The HAL temporarily saves three TG28 IRQ-enable registers 40H–42H, enables
only PWR edges during standby and restores all masks before restarting.
Pending unrelated statuses are preserved, and hardware protection settings
are unchanged. TG28 datasheet V1.0 page23 documents these enable/status banks
and active-low open-drain IRQ. GPIO38 comes from the supplied official
schematic (PORT_NOTES.md pin table), not an invented direct PWR pin.

After a successful light wake, an eight-byte RTC-retained record passes the
PWR edges through a deliberate software restart. configure() consumes it once
and rejects it after any other reset. beginPowerKey() merges any release
latched during startup before acknowledging the key bits. Existing VoiceService
handles the resulting hold, existing WAV capture, overlay and release-to-stop.
A brief PWR click wakes without recording if released before service startup.
Wheel wake carries no voice hold. No new task, heap allocation, decoder,
persistent setting, SD file or framebuffer is introduced. Sleep preparation
and radio/capture shutdown still belong to the existing owners. A setup error
falls back to the original wheel-only deep sleep rather than leaving a busy CPU.

Host sanitizer regression exercises all retained edge masks, one-shot
consumption and non-software reset rejection. It is also registered in the
host CMake suite. Early candidate compilation checks the ESP-IDF GPIO
light-sleep API and RTC-retained trivial struct.

TODO(verify): on USB and battery, enter sleep with a known photo, hold PWR
until the voice screen appears, record a phrase and release; expect one WAV,
then normal queue/result behavior. Repeat, including a release during startup
(no recording), wheel-only wake (no recording), sleep from a book and full
shutdown. Watch for immediate/spurious wake, missing release, PMIC fallback,
a reboot loop or GPIO wake errors. Measure actual standby current.

Initial four-axis review of candidate
7d997f505db1474e07a74437888a4fdba315adffb3c3963ea537877478cba21e
found two issues, both accepted: a release between startup status sampling
and W1C could be lost, and light sleep lacked deep sleep's GPIO isolation.
Startup now acknowledges only sampled key bits. A fake-PMIC sanitizer test
compiles the actual beginPowerKey implementation and injects release between
read and acknowledgement for sampled status 0, 2 and 3; all cases preserve
release (logs/mindos-pwr-wake-release-tests.log). The retained-state check also
prints its successful assertions (logs/mindos-pwr-wake-state-tests.log).

Before standby, the board HAL now ends the shared EPD SPI instance and releases
all six EPD interface GPIOs to inputs, using official demo pin assignments
centralized in config.h. This avoids retaining HIGH CS/DC against unpowered
ALDO3. Both light sleep and the deep fallback use the parked pins; restart
restores SPI/display through the existing startup. Actual leakage remains
TODO(verify) on battery.

All four targeted follow-up reviews cover candidate
e1fb969b4649b040c4277396bec02a8c68a7902e18ada68406b5f4598aa713eb;
no verified finding remains. Final ws397 and ws397-selftest builds pass after
the fixes (logs/mindos-pwr-wake-final-build.log). Normal static RAM 88,852 B,
app flash 4,805,919 B; self-test static RAM 88,252 B, app flash 4,623,483 B.
The retained record additionally occupies 8 bytes of RTC no-init memory.
Host CMake configure/build and both registered wake tests pass
(logs/mindos-pwr-wake-ctest.log). Format wrapper and git diff --check pass.

Design handoff: standby CPU uses light sleep; PMIC masks are stack-owned until
wake; an eight-byte one-shot RTC record bridges the restart; VoiceService
remains the only recording owner. This is the board-specific power tradeoff
needed for the requested PWR wake. User requested this behavior, autonomous
implementation and no clarification questions. Hardware acceptance remains
the concrete button/image/current checks above.

Uploaded successfully to ESP32-S3 44:b1:76:b9:76:34 on /dev/cu.usbmodem101;
all four flashed regions passed hash verification
(logs/mindos-pwr-wake-usb-flash.log). Startup capture reaches Home/Settings
and reports 8 MiB PSRAM (logs/mindos-pwr-wake-boot.log). Button wake and
recording appearance remain TODO(verify); startup alone is not their proof.

## Replace unreliable PWR wake with Down (2026-10-22)

The owner reports that PWR wake repeatedly repaints the logo and authorizes
moving voice wake to wheel Down. Base: 7ed864e. The preceding PWR standby
implementation intentionally called ESP.restart after light wake; its physical
behavior did not meet the requirement. The exact additional hardware cause
of the repeated logo is unverified. This revision removes that path, temporary
PMIC masks, software-wake classification and RTC no-init bridge. PWR while
awake keeps the existing hold-to-record behavior. No further PWR wake claim
is made. Normal standby returns to actual deep sleep, without a software
restart between wake and the normal startup path.

Wheel center GPIO5 wakes normally; Down GPIO6 additionally wakes for voice.
Both numbers already come from the official button_bsp demo and config.h.
A bounded two-second release check excludes held keys from ANY_LOW wake;
if both remain held, ANY_HIGH wakes on release. This avoids immediate wake
when one key is still held. The panel SPI/pins remain parked before sleep.

A small board-owned one-shot gesture creates the same voice press/release
edges used by VoiceService while Down remains held after wake. HalGPIO masks
that Down gesture from navigation through both raw and debounced release.
Subsequent Down presses navigate normally. Early release produces no capture;
center wake and cold/software resets cannot create a Down voice gesture.
No tasks, allocations, saved settings, framebuffer, dependencies or SD formats
are added. The old retained-wake test and fake-PMIC startup test are removed
with their implementation; the new sanitizer regression tests actual gesture
code, including early release and delayed debounce.

TODO(verify): sleep with a photo, hold Down until the recording screen appears,
speak then release; expect one recording that stops on release. Repeat on
USB and battery, from Home and a book. Verify the page number does not change
on the wake hold, later Down presses turn pages, center wakes without audio,
and PWR still records while awake. Test release during startup, both keys
held during sleep entry and the existing native image sleep modes. Measure
standby current; no quantitative power claim is made.

Four independent correctness/architecture/embedded/i18n-docs reviews covered
candidate b5e8f6eed888f406b2a31e15b09c0e141af62414803adc0cd11c50dab3bc21ec
and found no actionable code issue. Embedded review requested GPIO6 pull-up
evidence: schematic page1 maps PIR3101 to Button_Down/GP6 and PIR3102 to
VCC3V3; R31 is 10 kOhm. A targeted evidence follow-up confirmed this resolves
the deep-sleep floating-input concern without code changes. The normal GPIO5
wake still uses R67. Sanitizer gesture and registered host CTest passed
(logs/mindos-down-wake-test.log, logs/mindos-down-wake-ctest.log). No new
hardware pin is guessed, and no GPIO0 application control is added.

Final normal and self-test firmware builds pass after all substantive changes
(logs/mindos-down-wake-final-build.log). Normal: static RAM 88,844 B and app
flash 4,804,039 B. Self-test: static RAM 88,244 B and app flash 4,621,575 B.
The removed eight-byte RTC no-init bridge is no longer present. Formatting
and git diff --check pass. User explicitly authorized moving sleep recording
to Down; this retains the existing recording owner and returns standby to
deep sleep. Physical acceptance remains the button/audio/image checklist.

Uploaded to matching ESP32-S3 44:b1:76:b9:76:34 on /dev/cu.usbmodem101.
All four flash hashes verified (logs/mindos-down-wake-usb-flash.log). A
25-second capture reaches Home and reports 8 MiB PSRAM without a captured
panic (logs/mindos-down-wake-boot.log). This establishes startup, not physical
Down wake or recording completion; those remain TODO(verify).

## Remove sleep recording after repeated stick actions (2026-10-22)

The owner reports Up/Down continuing after release and explicitly requests
removing sleep recording. Base: b8d12cb. This revision removes the Down voice
wake classifier, raw/debounced navigation suppression, synthetic Down voice
edges, Down wake source and its now-obsolete test. Center-only deep-sleep
wake is restored; PWR while awake still owns recording. The common existing
button classifier and navigation repeat timing are unchanged. No causal claim
is made that the removed feature explains both directions: physical input
behavior still requires validation. The existing button-classifier regression
is now registered with CTest instead of the removed voice-wake test.

GPIO6 RTC deinitialization remains solely to release the previous installed
firmware's wake pad before ordinary digital input setup. It neither arms wake
nor masks or records navigation. No settings, SD contents, image modes, tasks,
allocations, new pins or framebuffers are added. Existing EPD pad parking and
bounded two-second center-release wait are retained.

TODO(verify): tap Up then Down separately and check motion stops on release;
repeat with long holds and after center sleep/wake, on USB and battery.
Verify Down does not wake or record, center wakes without audio, and awake
PWR records/stops on release. If navigation still repeats after release,
collect raw/debounced key state before changing unrelated repeat settings.

Four independent correctness, architecture, embedded and i18n/docs reviews
covered candidate 3b6fa018dcdc8e37449d31d4740021aa2d823ba82903c60f0539fb5f86a9732f
with no actionable findings. No follow-up round or firmware fix was required.
The existing actual button classifier passes ASAN/UBSAN; host CMake configure,
target build and registered Ws397Buttons CTest pass
(logs/mindos-remove-sleep-record-buttons.log,
logs/mindos-remove-sleep-record-ctest.log). User explicitly requested removal;
existing ownership is restored without a new maintenance mechanism.

Final ws397 and ws397-selftest builds pass after the final substantive edit
(logs/mindos-remove-sleep-record-final-build.log). Normal static RAM 88,844 B,
app flash 4,803,687 B; self-test static RAM 88,244 B, app flash 4,621,219 B.
Format wrapper and git diff --check pass. At handoff no matching USB serial
device is present; this revision has NOT been flashed. Release ZIP updated
at dist/mindos-native-sleep-update.zip. Physical release behavior is pending
and must not be inferred from host assertions.

Subsequent USB handoff: user reconnected the matching ESP32-S3
44:b1:76:b9:76:34. Revision b926c9f was uploaded successfully on
/dev/cu.usbmodem101 with four verified flash hashes
(logs/mindos-remove-sleep-record-usb-flash.log). A 25-second capture reaches
Home and reports 8 MiB PSRAM without a captured panic
(logs/mindos-remove-sleep-record-boot.log). It contains the existing
Preferences nvs_open NOT_FOUND message; startup continues. Physical stick
release and sleep/wake behavior remain TODO(verify) by the owner.

## Queued voice delivery from local screens (2026-10-24)

The owner configured the SD and reports persistent “send later” despite a
working backend. Live USB capture shows the worker checking queued metadata
while the user navigates FileBrowser and Library. These two local screens
previously requested an exclusive foreground radio lease, preventing background
voice delivery. The policy now allows background work in Library/FileBrowser
just as it already does in Home, readers and MindOS voice screens. Existing
network activities, USB storage and other previously excluded screens remain
exclusive. This fixes a confirmed blocker; it does not establish that the
owner's unseen SD credentials, URL and backend are correct. The SD is not
currently mounted on the host. Captured evidence:
logs/mindink-upload-investigation-serial.log.

Safe serial diagnostics report configuration-field presence, Wi-Fi join status
and numeric HTTP status/reply length. They do not print URLs, SSIDs, keys,
passwords, note content or response bodies. No UI text, driver, task, saved
setting, allocation or transport contract is added. Existing radio ownership
and bounded join/request timeouts are retained. The host sanitizer regression
compiles the actual ActivityManager policy and verifies local screens allow
uploads while foreground networking screens remain blocked
(logs/mindink-voice-network-policy-tests.log).

TODO(verify): restart to reload SD config, record a short phrase from Library
and FileBrowser, then return to each of these local screens with a queued
note. Confirm POST and result polling occur on both screens and the note
appears on Pi. Exercise
File Transfer/Wi-Fi selection to ensure foreground radio ownership remains
exclusive. Confirm on USB and battery. Do not remove queued WAVs during tests.

Four initial reviews covered candidate
f88dc41d30ec5f7a5f1bdd9580038761216de1ed579f42d2e0ebcfd7793b0602.
Accepted two mechanical findings: host test compiler discovery now follows
the existing clang++/c++ fallback pattern, and the device plan tests uploads
on the newly allowed Library/FileBrowser screens rather than only the already
allowed voice overlay. No substantive firmware change followed review.
Existing Wi-Fi/HTTP and local-screen allocations may now coexist; minimum
internal free heap, largest block and worker stack margin remain device
measurements, especially HTTPS alongside large folders/library rebuilds.

Final normal and self-test builds pass
(logs/mindink-voice-network-final-build.log). Normal static RAM 88,844 B,
app flash 4,804,163 B; self-test RAM 88,244 B, app flash 4,621,259 B.
Uploaded to matching board 44:b1:76:b9:76:34 on /dev/cu.usbmodem1101 with
four verified hashes (logs/mindink-voice-network-usb-flash.log).

Live diagnostics exposed a second, concrete failure: SD connection fields
are populated, Wi-Fi joins successfully (WL_CONNECTED), but HTTPS cannot
initialize before any HTTP request. The owner supplied the public domain,
and the mounted SD confirmed the URL is already valid HTTPS with no Markdown
wrapper/edge whitespace, but /mindink/ca.pem was absent. The authenticated
remote books endpoint and /health both returned HTTP200 when tested with
ESP32HTTPClient User-Agent and the selected trust root; credential values and
response contents were not printed.

Installed ISRG Root X1 from the local trusted CA store, after checking the
actual domain chain and validating a request with that root alone. Public
SHA256 fingerprint: 96bcec06264976f37460779acf28c5a7cfe8a3c0aae11a8ffcee05c0bddf08c6.
Validity ends 2035-06-04. Wrote /mindink/ca.pem and set ca_file accordingly;
backed up the original SD configuration and verified server URL, device key,
Wi-Fi credentials and settings are unchanged. No secrets were copied into
this repository. TLS verification remains enabled. This certificate covers
the current domain chain; a future issuer change requires updating the SD CA.

The firmware now attempts delivery on-device, and remote authorization works
from the host. Physical TLS/upload/result verification after reinserting the
card is still pending. Measured serial heap during the failing Wi-Fi/HTTPS
initialization run: minimum internal free 147,748 B, largest observed block
106,484 B; this is not a completed TLS/upload stress result.

After installing the CA, the real device POST returned HTTP202 and status
polling returned HTTP200. This confirms device TLS and authenticated transport.
The first job remained pending while new recordings stayed queued. Source
inspection confirms the worker always restarts at the first note and breaks
after that attempt, starving later uploads while a first job waits on Gemini.

The worker now resumes after its last attempted note ID and wraps around.
A 33-byte stack-owned cursor belongs only to the network worker; the existing
bounded ID list and global retry delays are unchanged. Deleted IDs fall back
to the beginning, and completed/failed entries are still skipped. No new
task, heap allocation or saved state is introduced. A host sanitizer test
checks fair rotation with a permanently pending first job, wrap, deletion,
empty and one-entry queues. Logs distinguish a locally saved backend result
from deferred backend processing, without recording response bodies/errors.

Second/final reviews cover candidate
4681646ec9c5bd36a4fe38333a1d70daf7978eb64c36ba4ad2fb78e7a356fe8e
with no actionable findings. Both registered policy/order CTests pass
(logs/mindink-voice-queue-ctest.log). Final ws397 and ws397-selftest builds
pass after the ordering change (logs/mindink-voice-queue-final-build.log):
normal static RAM 88,844 B, flash 4,804,599 B; self-test RAM 88,244 B, flash
4,621,263 B. The queue cursor additionally occupies 33 bytes of the existing
network task stack. Formatting and git diff --check pass.

Final firmware uploaded successfully to 44:b1:76:b9:76:34 on
/dev/cu.usbmodem1101; all four hashes verified
(logs/mindink-voice-queue-usb-flash.log). The 80-second live capture
(logs/mindink-voice-queue-live.log) records two initial Wi-Fi timeouts, then
successful joins and multiple different queued POST attempts returning HTTP202.
This verifies backlog delivery advances rather than polling only the first
job. Previous post-CA capture also verifies authenticated device GET200.
Completed Gemini processing/Markdown results were not observed in this window;
HTTP202 means accepted, not completed. Existing records were not deleted.

Human handoff: normal local browsing can coexist with the existing bounded
uploader; foreground networking remains exclusive. The network worker owns a
transient cursor and existing retry timing. Owner requested autonomous repair
of delivery; the CA/config change preserves all credentials and strict TLS.
Further HTTPS/large-library stress and completed AI results remain separate
physical/server verification items.


## Boot SD recovery — 2026-11-05

Requirement: recover after powering the assembled WS397 without its TF card;
insert the card later without formatting or re-flashing for every failed mount.
Production WS397 isolates failed startup from normal application/service work,
draws a recovery message once and retries the existing storage HAL about every
five seconds. A successful mount is shut down cleanly, then one restart runs the
existing complete setup. Self-test keeps its no-card diagnostics.

Recovery can sleep: hold centre/OK for two seconds and release, then press centre
again to wake and retry. Only the contact level from the debounced SDK input is
used; the WS397 gesture classifier deliberately masks centre from held state.
A release after a blocking mount cannot alone arm sleep: a pressed sample must
have been observed at or beyond the hold threshold. Normal input mapping is
unchanged. No GPIO assignments, storage formats or persisted state were added.
The helper owns 12 bytes on the tested host ABI and no dynamic allocation.
While polling without a card the device remains awake, consuming battery; manual
sleep pauses detection. Hardware current remains TODO(verify).

Four independent review axes completed against initial candidate
`c461f9cde687f378d37d97e9dcf92fc69ce3b982730967435e6d958051c867f1`.
The final targeted round covered sleep and i18n fixes against
`788789def593487eaaf0d3593707ece3dd1dcc28d6618ca54531339a860d1eea`.
After that round, the two verified integration findings were fixed as directed:
read the SDK contact through the GPIO HAL, and arm only on an observed long hold.
Main-agent source inspection plus an actual-accessor sanitizer harness verifies
both fixes; no third review round was run. New strings use English YAML keys and
tr(); generated i18n outputs remain ignored. The user requested preparation and
USB flashing; the runtime battery tradeoff and manual sleep escape are documented.

Checks: repository clang-format wrapper and diff whitespace check passed;
SdBootRecovery CTest passed with ASAN/UBSAN for pacing, delayed polling, wrap,
short taps, blocked-mount release and hold/release. The separate integration
harness compiles the actual HAL accessor, demonstrates gesture masking and
checks correct sleep detection. Logs: `logs/sd-recovery-tests.log` and
`logs/sd-recovery-contact-regression.log`.
Final PlatformIO builds both passed: ws397 RAM 88,852 bytes, flash 4,804,895 bytes;
ws397-selftest RAM 88,244 bytes, flash 4,621,411 bytes. Build log:
`logs/sd-recovery-build.log`. Private bench artifacts and checksums are in
`dist/mindos-sd-recovery/`.

The initial upload attempt did not write flash because the old firmware slept
before PlatformIO reached the port. A direct application-only upload is used on
the matched board to avoid that pre-upload delay and preserve NVS/partitions.
TODO(verify): USB upload completion, startup, missing/invalid card insertion,
hold/release sleep, wake, watchdog behavior, text fit and current on the real board.


## Cellular signal indicator — 2026-11-12

WS397 header and reader status show four outline/filled bars next to the
battery, or X without a valid sample. Home refreshes on a signal change;
reader and other headers update on natural paint. The existing network worker
and radio lease own bounded AT/CPIN/CSQ/CEREG checks. A fresh registration query
follows RSSI. No render-time UART, new task, or periodic modem power-on.

The supplied wiring PDF leaves PWREN open. Externally powered hardware supports
status only; HTTP upload still needs a controlled rail for data-mode recovery.
Waveshare schematic page 1 maps RX TP4 to GP43 and TX TP5 to GP44, unlike the
GPIO labels in the supplied PDF. UART levels at 4GRX and the actual header wires
remain TODO(verify). The flashed build intentionally keeps modem pins
unassigned and the electrical verification flag off; X is expected.

Four independent reviews covered the initial candidate
`5fb3da8ad68ec558f005a8ad55a81d87d8f284481e067d459ade277f3338f1a0`
and targeted follow-up candidate
`ecf57970fae25dfb63e6a1dd1b3a34dea8334d9b19f41b9d7204ca693b16cb20`.
Main-agent final correction distinguishes a bare CPIN OK from a known blocked
SIM, with a fake-UART regression. No third round. Tests: ASAN/UBSAN modem
parser/mapping and actual status probe with fake UART, FreeInkUI host suite
295969 checks, formatting wrapper and git diff whitespace check. Logs:
`logs/signal-modem-probe.log`, `logs/signal-ui-host.log`, `logs/signal-build.log`.

Both builds passed: ws397 88,852 B static RAM / 4,805,851 B flash, self-test
88,244 B / 4,622,183 B. Application-only USB write to 0x10000 succeeded on the
matched WS397; hash verified, no NVS/partition erase. Serial startup confirmed
the device booted and mounted its SD card. Existing boot SD recovery is included.
Logs: `logs/signal-usb-flash.log`, `logs/signal-usb-startup.log`.
TODO(verify): actual e-ink icon fit in all orientations, UART electrical and
pin verification, real modem reading, missing-card insertion and recovery sleep.


### Local UART activation — 2026-11-12

User confirmed the assembly uses WS397 header RX43/TX44 and UART-compatible
levels. Board constants now reflect that mapping. Ignored local
`firmware/platformio.local.ini` adds `ws397-modem` with the UART level gate
enabled, retaining the shared board flags. PWREN is open; status polling
only. Shared builds remain disabled. This change adds no task or runtime
ownership change beyond enabling the reviewed probe on this local image.

Four independent reviews of activation candidate
`d9202eb5a64937c3c23c2c002c992557186a6bc078706dd4cfb1fd570be43e16`
found no software mapping issue; docs corrected after review. Static assertions,
resolved PlatformIO flags, and ASAN/UBSAN fake UART checks passed. Builds:
`ws397` and `ws397-selftest` passed in `logs/uart-activation-build.log`;
`ws397-modem` passed in `logs/uart-activation-local-build.log` after reusing
identical pinned cached dependencies for a stalled Git fetch. Local image
uses 88,852 B static RAM / 4,819,007 B flash. Binary inspection finds AT+CSQ
only in the local image. Package: `dist/mindos-ws397-modem.zip`.

TODO(verify): GPIO43 is native UART0 TX during ESP32-S3 startup. Verify
isolation from the powered modem's 4GTX across reset, wake and download mode.
No connected reset or USB write was attempted with this image. Actual
modem communication and indicator on the assembly remain unverified.


### UART-enabled USB installation — 2026-11-18

After the user's explicit confirmation and USB reconnection, the prepared
ws397-modem application was written to 0x10000 on the matched project board.
Esptool returned 0 and verified the data hash. No flash erase, partition-table
write or TF formatting was performed. Serial startup confirms ws397, RTC,
SDMMC mount, display and fonts. Logs: `logs/uart-enabled-usb-flash.log` and
`logs/uart-enabled-startup.log`. UART RX43/TX44 is enabled in this image.
TODO(verify): actual modem reply, SIM registration and signal icon reading;
the startup log does not expose those diagnostic results.


### SIM detection diagnostics — 2026-11-18

Added safe USB logs to the existing read-only modem check: whitelisted SIM
errors, SIM-ready flag, RSSI, LTE registration and bars. No new AT commands,
network changes or credentials. Four independent reviews of pinned diagnostic
diff `1b85db3830fd47ecf5d204c67fce0a00c3fdaa6e490820051e5f40fd6f38632b`
reported no findings. Formatting/whitespace and ASAN/UBSAN host checks passed.
All three profiles built successfully (`logs/roaming-diagnostics-build.log`).
USB app-only update succeeded with hash verification; SD mounted after startup.

Live modem response: `+CME ERROR: SIM not inserted`; summary
`sim_ready=0 rssi=-1 cereg=-1 bars=0`. This establishes UART response and a SIM
detection failure, not a roaming rejection. Carrier or PIN status is not yet
available. User reports Kyivstar SIM while in Poland. Existing code accepts
roaming registration state 5. Logs: `logs/roaming-diagnostics-flash.log`,
`logs/roaming-modem-live.log`. Next hardware step: power the modem fully off
(disconnect its battery supply), reseat nano-SIM, power on with SIM already
inserted. USB reset of the ESP alone leaves this externally powered modem on.
