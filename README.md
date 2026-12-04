<p align="center">
  <img src="assets/mindink-logo-transparent.svg" alt="MindInk" width="180">
</p>

# MindInk · AI voice notebook

**A pocket e-ink voice notebook that turns spoken thoughts into searchable notes.**
Built by **BinioDev** for the Waveshare ESP32-S3-ePaper-3.97, with a Raspberry Pi
backend. Reading books is an additional feature; capturing and finding your
thoughts is the main purpose.

MindInk uses custom **MindOS** firmware **based on
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)** and
its FreeInk SDK. Credit for the original reader, UI foundations and shared device
support belongs to their upstream authors. This is an independent adaptation.

## Speak → save → find

1. While the device is awake, hold **PWR**, speak, then release to stop recording.
2. The device keeps the recording on the TF card and uploads it over Wi-Fi.
3. The Pi uses **Gemini** to transcribe the speech and organize a new Markdown note
   into a suitable vault folder, keeping the language of the recording.
4. Notes are indexed in **ChromaDB**. Ask a voice question to retrieve relevant
   notes and display a short answer on the e-ink screen.

You can open the vault in **Obsidian**. API failures leave recordings in a durable
queue for later attempts. “Accepted, processing” means the server received the
recording; it does not mean a Markdown note has already been saved.

## What is included

| Part | Purpose |
| --- | --- |
| **AI voice notes** | Microphone recording, transcription, folder selection, tags and Markdown creation |
| **Search and questions** | Retrieval over your notes, with short answers based on retrieved material |
| **Raspberry Pi service** | Browser setup, separate admin/device credentials, background startup and persistent queue |
| **E-ink device** | Notes interface, local recording queue, sleep images and power management |
| **Optional reader** | CrossPoint-based book reading, fonts, saved positions and TF-card library |
| **Book preparation** | Backend EPUB/FB2 conversion and book API |

The Pi stores your Markdown vault, index and processing queue. Google receives
audio and note excerpts needed for Gemini requests. The device retains local
recordings and result data on its card; it is not a cloud-only recorder.

## Hardware and current status

- **Target:** Waveshare ESP32-S3-ePaper-3.97, 800 × 480 e-paper, ES8311 microphone,
  TF card, rotary control and Li-Po battery.
- **Current transport:** Wi-Fi. The board has no built-in cellular modem.
- **Firmware:** the `ws397` and `ws397-selftest` profiles have been built; the
  custom firmware has been flashed and exercised on the target board.
- **Backend:** 73 automated tests pass with mocked Gemini. Live Pi processing
  has created Markdown notes from device recordings.
- **Languages:** Ukrainian, English, Russian and Polish in the device UI.
- **TODO(verify):** external A7672E modem wiring and 4G operation, battery runtime,
  recovery after power loss, and the full question/answer path on hardware.

This is an active hardware project, not a finished consumer appliance. Use the
Waveshare profile for this project; upstream profiles and documentation are
included for provenance and do not imply MindInk support on every upstream board.

## Install on Raspberry Pi

Use **64-bit Raspberry Pi OS / Debian arm64**. Clone this repository, enter its
folder, then run:

```bash
sudo bash install.sh
```

The installer sets up Docker, installs the service in `/opt/mindink` and enables
background startup. Open the management link printed by the installer, enter your
Gemini key, select available models and check the connection. Setup uses your
own credentials; no production key is included in this repository.

- Management: `http://PI_ADDRESS:8080/`
- Device API: `http://PI_ADDRESS:8000/`
- Notes: `/opt/mindink/data/vault/`
- Full installation and update instructions: [INSTALL_PI.md](INSTALL_PI.md)

The backend needs internet access to Gemini. Management is intended for your
private network. Configure verified HTTPS for access beyond your local network.

## Configure and build the device

Copy [config.example.json](sd-card.example/mindink/config.example.json) to
`/mindink/config.json` on the TF card. Set your own server URL, **device API key**,
Wi-Fi name and password. Keep the Gemini key on the Pi. For HTTPS, provide the
trusted public CA certificate at the configured `ca_file` path.

Install PlatformIO, then build from the repository root:

```bash
pio run -d firmware -e ws397
pio run -d firmware -e ws397-selftest
```

Flashing, controls and sleep-screen setup: [MINDOS_RUN.md](MINDOS_RUN.md).
Pin assignments are centralized in [config.h](firmware/include/config.h).
Do not infer modem pins from the header or reuse GPIO0 for project features.

## Backend development

Requires Python **3.12**:

```bash
python3.12 -m venv .venv
.venv/bin/python -m pip install --require-hashes -r backend/requirements-dev.lock
.venv/bin/python -m pip install --no-deps -e backend
cp .env.example .env
# Fill .env with your own credentials before starting the server.
.venv/bin/python -m mindink
```

Tests use mocked Gemini and do not spend API quota:

```bash
.venv/bin/python -m pytest backend/tests -q
```

See [BACKEND_DEVELOPMENT.md](BACKEND_DEVELOPMENT.md) for curl examples, API
contracts, queue behavior and developer Docker Compose setup. The appliance
installer is the simpler path for a Pi that should run in the background.

## Credentials and upstream credit

Real `.env` files, filled device configuration, private keys, recordings, vault
contents, logs and build outputs must stay outside Git. Examples contain
placeholders only. Read [SECURITY.md](SECURITY.md) before sharing a configuration
or diagnostic file. The Git history was scanned with Gitleaks before publication.

MindOS builds on **CrossPoint Reader**, including its **FreeInk SDK**. The
Waveshare port and codec integration use the board vendor's published references.
Original copyright and license notices remain in place; see
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md),
[CrossPoint's MIT license](firmware/LICENSE) and
[FreeInk's license](firmware/freeink-sdk/LICENSE). Dependencies retain their own
licenses. Publishing this source does not relicense third-party components.

### Voice note cards

Notes show recording time, category, title and body. Categories are vault folders:
Gemini compares the spoken content with existing folders, reuses a suitable one,
and creates a new folder only when none fits. The category label is the selected
folder name (Загальне for root). Reading context never determines the category. A note recorded with an open reader receives the current book association
without asking the model. Device paths, cached-cover paths, chapter/page and a
text offset stay in the local TF metadata; only title/author/chapter/page travel
as reading context. The note view offers a return-to-page action through the
existing reader. Reflow uses the saved visible text offset when available.

Old server results are enriched two at a time by the existing worker, without
editing existing vault Markdown files. Firmware refreshes old result caches;
legacy metadata without a local book path cannot invent a working jump target.
Date/time prefers the device RTC; when unavailable it shows server acceptance time
for accepted notes. Unknown legacy dates remain empty. New captures carry a local
sequence so the newest stays first across reboot even without a working clock;
legacy results use server acceptance time when available. WS397 PWR is reserved
for recording: firmware disables both TG28 held-PWR cutoff controls and checks
their readback. TODO(verify): physical 20–30 second hold on USB and battery.
Full power-off remains in the settings menu; inactivity sleep remains available. Replies stay below 16 KiB: the device projection omits raw transcript/full body,
and authenticated body chunks contain at most 2048 Unicode scalars. Complete text
is streamed to TF before the result is committed. The detail uses a checked
PSRAM buffer up to 256 KiB, never an internal-RAM fallback. The validated display
limit is 65536 Unicode scalars / 262144 UTF-8 bytes. TODO(verify): all display orientations,
renamed/missing books, cover generation, heap peaks, and page return after reflow.

### Obsidian LiveSync over Tailscale

MindInk uses a dedicated local Obsidian vault, outside iCloud. The Pi runs
CouchDB and the upstream LiveSync Bridge, which synchronizes the actual Markdown
vault in both directions. Obsidian clients use Self-hosted LiveSync. See
[setup and operations](deploy/livesync/README.md). The old Mac rsync LaunchAgent
is disabled; its previous imported files are preserved.
