# USB flash and first boot - 2026-10-21

The user connected the Waveshare and explicitly authorized flashing. No TF card was inserted.

## Flash

Command: `pio run -t upload -e ws397 --upload-port /dev/cu.usbmodem101`.

Result: SUCCESS in 72.80 seconds; esptool verified hashes of all written blocks and reset the board. Only the identified native USB device was selected. No TF card format or filesystem operation was performed.

Device reported ESP32-S3 revision v0.2, native USB VID:PID 303A:1001, MAC 44:b1:76:b9:76:34 and embedded 8 MB PSRAM. App SHA256 matches the delivered file: `3d12e71192e2a50cd0a25f474fe5d932a49c7fba1e280681d4bc63f3980e3438`.

Full upload log: `logs/ws397-upload.log`.

## Observed serial boot

- `TG28 PWR hardware: off_enable=1 action=power-off hold=6s (unchanged)`.
- `SDK IMU initialized` and `SDK RTC found`.
- `Device: ws397`.
- SDMMC retries return ESP_ERR_TIMEOUT, followed by `SD card initialization failed`, as expected without a card.
- Display initializes, enters FullScreenMessage and reports a completed full refresh in 2074 ms. This confirms controller communication/BUSY completion, not a visual inspection of the glass.
- Two `PWR pressed (reserved for voice notes)` messages were observed without a subsequent reset or activity transition in the capture. Physical button timing and long-hold shutdown have not been tested by the agent.
- No panic, watchdog reset or boot loop appeared in the captured logs.

Logs: `logs/ws397-first-boot.log` and `logs/ws397-memory-boot.log`.

## Actual memory readings at the SD-error screen

| Heap | Free bytes | Total bytes | Minimum free bytes | Largest free block |
|---|---:|---:|---:|---:|
| Internal RAM | 214,332 | 291,452 | 210,636 | 147,444 |
| PSRAM | 8,336,120 | 8,388,608 | 8,336,120 | 8,257,524 |

Repeated readings were unchanged. These are boot/error-screen measurements, not reading-session or AP-mode results.

## Next hardware steps

Power off/disconnect USB, insert an existing FAT32 TF card containing the supplied `Books/` and `fonts/` folders, then power on again. No formatting is required or performed by this workflow. Select NotoSerif in Settings > Reader > Font Family. Use the checklist in README.md for reading, stick navigation, sleep/wake, PWR, AP upload and ghosting. RTC detection alone does not establish that its calendar time is valid.
