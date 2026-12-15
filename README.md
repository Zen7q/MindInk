<p align="center">
  <a href="README.md">English</a> · <a href="README.pl.md">Polski</a> · <a href="README.uk.md">Українська</a> · <a href="README.ru.md">Русский</a>
</p>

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

## An AI voice notebook. With an e-reader built in.

Hold **PWR**, speak, release. MindInk turns your thoughts into organized Markdown notes in your Obsidian vault, then brings the result back to its e-ink screen.

Voice capture is the heart of the project. Book reading is a useful extra, built on **CrossPoint Reader**.

> [!NOTE]
> **Working prototype, actively being refined.** AI notes already work and are being tested and optimized for better recognition and faster responses. Long recordings without a fixed timer are implemented and still being tested; storage, battery, network and AI service limits apply.

<p align="center">
  <img src="assets/media/prototype-demo.gif" width="320" alt="A short look at the physical prototype in reading mode.">
  <br><sub>A short look at the physical prototype in reading mode.</sub>
</p>

## From a thought to a note

1. Hold PWR while speaking; release it to finish.
2. Your Raspberry Pi receives the recording. Gemini transcribes it, chooses a suitable existing category folder or creates one, and formats the note.
3. Read the result on MindInk and keep the Markdown file in Obsidian.

- **Long recordings:** no fixed recording timer; longer audio is transferred in resumable parts and processed into one note.
- **Notes that stay yours:** Markdown vault and processing queue on your Pi, with Obsidian LiveSync over Tailscale.
- **Reading context:** capture a thought while reading and link it to that book and its saved page.
- **An optional e-reader:** book library, reading progress and a return-to-page action from linked notes.

Gemini processing needs internet access and sends audio to Google. The vault and queue stay on your own server.

## The real prototype

<table><tr><td align="center"><img src="assets/media/prototype-outdoors.jpg" width="240" alt="Outdoors"><br>Outdoors</td><td align="center"><img src="assets/media/reading-mode.jpg" width="240" alt="Reading mode"><br>Reading mode</td><td align="center"><img src="assets/media/about-prototype.jpg" width="240" alt="About screen"><br>About screen</td></tr></table>

<sub>Real photos from earlier firmware builds; the current Notes interface has evolved since these shots.</sub>

## What is being polished

AI notes are usable today. Current work focuses on response time, transcription quality, long-recording reliability and network recovery. The optional LTE path is still being verified; cellular registration and delivery depend on the modem, SIM and network.

### Next: Telegram

Telegram integration is planned for a future iteration. It is not implemented yet.

## Get started

On a 64-bit Raspberry Pi OS / Debian arm64 installation, run from the cloned repository:

```bash
sudo bash install.sh
```

Follow [Pi setup](INSTALL_PI.md), then copy the [device configuration example](sd-card.example/mindink/config.example.json) to `/mindink/config.json` on the TF card. Keep the Gemini key on the server.

Build the cellular firmware with PlatformIO:

```bash
pio run -d firmware -e ws397-modem
```

[Device guide](MINDOS_RUN.md) · [Backend development](BACKEND_DEVELOPMENT.md) · [Obsidian LiveSync](deploy/livesync/README.md)

## Hardware & reference documents

The prototype uses a 3.97-inch, 800 × 480 e-paper board with ES8311 audio and a TF card. Wi-Fi is built in; cellular connectivity uses a separate module.

| Part | Documentation |
|---|---|
| Waveshare ESP32-S3-ePaper-3.97 | [Board resources](https://docs.waveshare.com/ESP32-S3-ePaper-3.97/Resources-And-Documents) · [Schematic](hardware/reference/ESP32-S3_e-Paper-3.97-schematic.pdf) |
| ESP32-S3 chip | [Official datasheet](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) |
| External SIMCom A7672E / A76XX modem | [Manufacturer & downloads](https://www.simcom.com/product/A7672.html) |
| Carrier board | [Local hardware reference](hardware/reference/24mmX24mm%20Small-Size.pdf) |
| Modem protocol | [AT commands](hardware/reference/A76XX_AT.pdf) · [HTTP(S)](hardware/reference/A76XX_HTTP.pdf) |

---

Built by **BinioDev**. Reader foundations come from [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) and its FreeInk SDK; credit and original notices belong to their authors. See [third-party licenses](THIRD_PARTY_LICENSES.md).

[Blog](https://blog.a-binio.dev) · [Report an issue](https://github.com/Zen7q/MindInk/issues)
