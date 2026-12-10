<div align="center">



<p align="center">
  <img src="assets/mindink-logo-transparent.svg" alt="MindInk" width="180">
</p>

### Your second brain that lives in your pocket.

![Hardware](https://img.shields.io/badge/hardware-ESP32--S3-E7352C?logo=espressif&logoColor=white)
![Display](https://img.shields.io/badge/display-E--Ink%203.97%22-111111)
[![Built with Pinway](https://pinway.a-binio.dev/assets/badges/pinway-white.svg)](https://pinway.a-binio.dev)
![Raspberry Pi](https://img.shields.io/badge/server-Raspberry%20Pi-C51A4A?logo=raspberrypi&logoColor=white)
![Obsidian](https://img.shields.io/badge/vault-Obsidian-7C3AED?logo=obsidian&logoColor=white)
![Gemini](https://img.shields.io/badge/AI-Gemini-4285F4?logo=googlegemini&logoColor=white)
![Status](https://img.shields.io/badge/status-active%20development-orange)
<!--![Firmware](https://img.shields.io/badge/firmware-PlatformIO-F5822A?logo=platformio&logoColor=white)-->
<!--![Backend](https://img.shields.io/badge/backend-Python%203.12-3776AB?logo=python&logoColor=white)-->
<!--![Tests](https://img.shields.io/badge/tests-73%20passing-brightgreen)-->

</div>

---

## What is MindInk

MindInk is a standalone e-ink voice notebook and e-reader built on the
**Waveshare ESP32-S3-ePaper-3.97** module. Hold a button, say a thought,
release. The recording is uploaded to your own Raspberry Pi, transcribed,
filed into the right folder of your Obsidian vault and indexed for search.
Later you can ask a question by voice and read a short answer on the
paper-like screen.

No phone app, no Bluetooth pairing, no notifications. Notes are plain
Markdown files on hardware you own, and the device is built for focus: one
screen, one button, one thought at a time.

Reading books is an additional feature. Capturing and finding your thoughts
is the main purpose.

> **Status:** an active hardware project, not a finished consumer appliance.
> Wi-Fi upload and note creation are tested on the target board. Cellular
> operation and the full question/answer path on hardware are still being
> verified (see [Status](#hardware-and-status)).

> **Privacy:** your vault, index and processing queue live on your Raspberry
> Pi. Audio and note excerpts needed for Gemini requests are sent to Google,
> so MindInk is self-hosted, not fully offline.

## How it works

```
 ┌────────────┐  Wi-Fi   ┌──────────────────────┐        ┌──────────────┐
 │  MindInk   │ ───────► │   Raspberry Pi       │ ─────► │ Obsidian     │
 │  e-ink     │          │  queue · Gemini      │        │ Markdown     │
 │  device    │ ◄─────── │  ChromaDB index      │        │ vault        │
 └────────────┘  answer  └──────────────────────┘        └──────────────┘
```

**Speak → save → find**

1. While the device is awake, hold **PWR**, speak, then release to stop.
2. The recording is kept on the TF card and uploaded over Wi-Fi.
3. The Pi uses Gemini to transcribe the speech and create a Markdown note in
   a suitable vault folder, keeping the language of the recording.
4. Notes are indexed in ChromaDB. Ask a voice question and a short answer
   based on retrieved notes appears on the e-ink screen.
5. Open the vault in Obsidian at any time.

API failures leave recordings in a durable queue for later attempts.
"Accepted, processing" means the server received the recording; it does not
mean a Markdown note has already been saved.

## Features

| Part | Purpose |
|---|---|
| AI voice notes | Microphone recording, transcription, folder selection, tags and Markdown creation |
| Search and questions | Retrieval over your notes, with short answers based on retrieved material |
| Raspberry Pi service | Browser setup, separate admin/device credentials, background startup, persistent queue |
| E-ink device | Notes interface, local recording queue, sleep images, power management |
| Optional reader | CrossPoint-based book reading, fonts, saved positions, TF-card library |
| Book preparation | Backend EPUB/FB2 conversion and book API |

The Pi stores your Markdown vault, index and queue. The device keeps local
recordings and result data on its card; it is not a cloud-only recorder.

## Hardware and status

- **Target:** Waveshare ESP32-S3-ePaper-3.97 — 800 × 480 e-paper, ES8311
  microphone, TF card, rotary control, Li-Po battery.
- **Transport:** Wi-Fi. The board has no built-in cellular modem.
- **Firmware:** the `ws397` and `ws397-selftest` profiles are built; the
  custom firmware has been flashed and exercised on the target board.
- **Backend:** 73 automated tests pass with mocked Gemini. Live Pi processing
  has created Markdown notes from device recordings.
- **Languages:** Ukrainian, English, Russian and Polish in the device UI.

**TODO(verify):** external A7672E modem wiring and 4G operation, battery
runtime, recovery after power loss, and the full question/answer path on
hardware.

Use the Waveshare profile for this project. Upstream profiles and
documentation are included for provenance and do not imply MindInk support
on every upstream board.

## Install on Raspberry Pi

Use 64-bit Raspberry Pi OS / Debian arm64. Clone this repository, enter its
folder, then run:

```bash
sudo bash install.sh
```

The installer sets up Docker, installs the service in `/opt/mindink` and
enables background startup. Open the management link printed by the
installer, enter your Gemini key, select available models and check the
connection. Setup uses your own credentials; no production key is included
in this repository.

| What | Where |
|---|---|
| Management | `http://PI_ADDRESS:8080/` |
| Device API | `http://PI_ADDRESS:8000/` |
| Notes | `/opt/mindink/data/vault/` |

The backend needs internet access to Gemini. Management is intended for your
private network; configure verified HTTPS for access beyond it. Full
instructions: [INSTALL_PI.md](INSTALL_PI.md).

## Configure and build the device

1. Copy `config.example.json` to `/mindink/config.json` on the TF card.
2. Set your server URL, device API key, Wi-Fi name and password.
3. Keep the Gemini key on the Pi only.
4. For HTTPS, provide the trusted public CA certificate at the configured
   `ca_file` path.

Install PlatformIO, then build from the repository root:

```bash
pio run -d firmware -e ws397
pio run -d firmware -e ws397-selftest
```

Flashing, controls and sleep-screen setup: [MINDOS_RUN.md](MINDOS_RUN.md).
Pin assignments are centralized in `config.h`. Do not infer modem pins from
the header or reuse GPIO0 for project features.

## Backend development

Requires Python 3.12:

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
contracts, queue behavior and the developer Docker Compose setup.

## Voice note cards

Notes show recording time, category, title and body.

- **Categories** are vault folders. Gemini compares the spoken content with
  existing folders, reuses a suitable one and creates a new folder only when
  none fits. The label is the folder name (`Загальне` for the root). Reading
  context never determines the category.
- **Reading context.** A note recorded with an open reader is linked to the
  current book without asking the model. Device paths, cached-cover paths,
  chapter/page and text offset stay in local TF metadata; only
  title/author/chapter/page travel as reading context. The note view offers
  a return-to-page action through the reader.
- **Date and order.** Time prefers the device RTC; otherwise the server
  acceptance time is shown for accepted notes. New captures carry a local
  sequence so the newest stays first across reboots even without a clock.
- **Old results** are enriched two at a time by the existing worker without
  editing existing vault Markdown files.
- **Power.** On WS397, PWR is reserved for recording: firmware disables both
  TG28 held-PWR cutoff controls and checks their readback. Full power-off is
  in the settings menu; inactivity sleep remains available.
- **Limits.** Replies stay below 16 KiB. The device projection omits the raw
  transcript and full body; authenticated body chunks contain at most 2048
  Unicode scalars. Complete text is streamed to TF before the result is
  committed. The detail view uses a checked PSRAM buffer up to 256 KiB, never
  an internal-RAM fallback. The validated display limit is 65536 Unicode
  scalars / 262144 UTF-8 bytes.

**TODO(verify):** physical 20–30 second PWR hold on USB and battery; all
display orientations, renamed/missing books, cover generation, heap peaks and
page return after reflow.

## Obsidian LiveSync over Tailscale

MindInk uses a dedicated local Obsidian vault outside iCloud. The Pi runs
CouchDB and the upstream LiveSync Bridge, which synchronizes the actual
Markdown vault in both directions. Obsidian clients use **Self-hosted
LiveSync**. See the setup and operations notes. The old Mac rsync LaunchAgent
is disabled; its previously imported files are preserved.

## Credentials and security

Real `.env` files, filled device configuration, private keys, recordings,
vault contents, logs and build outputs must stay outside Git. Examples
contain placeholders only. Read [SECURITY.md](SECURITY.md) before sharing a
configuration or diagnostic file. The Git history was scanned with Gitleaks
before publication.

## Credits and licenses

MindOS builds on [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
and its FreeInk SDK. Credit for the original reader, UI foundations and
shared device support belongs to their upstream authors; this is an
independent adaptation. The Waveshare port and codec integration use the
board vendor's published references.

Original copyright and license notices remain in place; see
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md), CrossPoint's MIT license
and FreeInk's license. Dependencies retain their own licenses. Publishing
this source does not relicense third-party components.

---

<div align="center">

Built by **BinioDev** · Ukrainian, English, Russian, Polish

</div>
