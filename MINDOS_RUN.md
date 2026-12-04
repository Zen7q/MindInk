# MindOS v1: запуск і перевірка

Це збірка для стендової перевірки Waveshare ESP32-S3-ePaper-3.97.
Прошивку записано й перевірено на підключеній ESP32-S3. У журналі підтверджені
запуск, SD, RTC, PMIC, відкриття Нотаток і 3,7с запису на SD без помилки.
Подальші перевірки підтвердили Wi-Fi upload і створення Markdown на Pi;
повний цикл голосового запитання з відповіддю на екрані ще потребує перевірки.
Публічна гілка: `main`. Сервер можна запускати у фоні на Raspberry Pi через
наявний [інсталятор](deploy/install.sh) та [інструкцію Pi](INSTALL_PI.md).
Gemini-ключ вводиться лише на сервері; у SD-конфіг — його URL та API_KEY.

## Збірка

З кореня проєкту:

```bash
.venv/bin/python -m pytest backend/tests -q
~/.platformio/penv/bin/pio run -d firmware -e ws397
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g firmware/test/mindos/test.cpp -o /tmp/mindos-host-tests
/tmp/mindos-host-tests
clang++ -std=c++17 -Ifirmware/lib/hal firmware/test/ws397/Ws397ButtonStateTest.cpp -o /tmp/mindos-button-tests
/tmp/mindos-button-tests
```

Основний файл: `firmware/.pio/build/ws397/firmware.bin` (application, offset 0x10000).
`firmware.factory.bin` — об'єднаний образ для початкового встановлення, offset 0.
Поточні релізні копії й SHA256: `dist/mindos-native-sleep/`.

## Прошивання

Під'єднайте плату USB-C й знайдіть її порт:

```bash
~/.platformio/penv/bin/pio device list
~/.platformio/penv/bin/pio run -d firmware -e ws397 -t upload --upload-port /dev/cu.usbmodemYOUR_BOARD
~/.platformio/penv/bin/pio device monitor -d firmware -e ws397 --port /dev/cu.usbmodemYOUR_BOARD
```

Замініть порт на фактичний ESP32. Не використовуйте Bluetooth/debug-console.
Команда не форматує TF-карту. Резервну копію карти/читання зробіть перед тестом.

## Cellular signal next to the battery (WS397)

The four-bar icon shows the most recent modem check in this boot. An X means
no valid reading (including a disabled or silent UART). Empty outlines mean
the modem replied but the SIM is not ready, LTE is not registered, or the RSSI
is a valid CSQ 0 or 99. For a registered modem, missing or malformed CSQ shows X.
One to four solid bars represent the reported signal: CSQ
1–7, 8–15, 16–23, 24–31. This is signal strength, not backend availability.
The header and the reader status bar reserve room for the icon next to the
battery. In the reader it follows the battery icon visibility setting and
updates on the next normal page paint. Home refreshes when the reading changes.
Wi-Fi strength is not used for the cellular icon.

For a confirmed, externally powered modem, the existing network worker can
check AT, SIM, LTE registration and signal at most once per minute when idle
and awake, subject to the existing foreground radio lease and recording state.
No extra task or render-time UART operation is added. PWREN is not driven with
the supplied always-on wiring; MCU sleep does not disconnect that supply.
External power also supports HTTPS uploads. Cancellation finishes the current
binary frame before cleanup. If UART command mode is lost, power-cycle both the
ESP and modem together; an ESP-only reset cannot recover the modem.

The supplied wiring PDF reverses the GPIO numbers. The user confirmed the
WS397 header directions shown on Waveshare schematic page 1: ESP RX is TP4 /
GPIO43 (from modem 4GTX), and ESP TX is TP5 / GPIO44 (to modem 4GRX). Use these
header directions for the remapped UART1; the chip's native UART0 directions
are different. PWREN remains open.

The shared WS397 build keeps UART disabled. For the user's assembled device
with confirmed UART levels, the `ws397-modem` environment in ignored
`firmware/platformio.local.ini` extends
`ws397`, preserves its flags, and adds `-DMODEM_UART_LEVEL_VERIFIED=1`. Build it
with `~/.platformio/penv/bin/pio run -d firmware -e ws397-modem`. Only use this
override on hardware with verified levels. Do not reuse BOOT for modem control.

Before flashing or resetting with the modem connected, verify that 4GTX cannot
fight GPIO43 when the ESP32-S3 uses that pin as native UART0 TX during startup.
The app's UART1 RX mapping does not apply before setup. Check isolation across
cold boot, wake and download mode. Do not reset with both outputs directly
connected until this is resolved. See [Espressif's UART pin reference](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html).
Check the icon at 0–4 bars and X, with/without percentage and clock, in all four
orientations. Verify actual modem responses, battery impact and SIM errors on
hardware once the wiring is confirmed.

Signal command reference: [SIMCom A76XX AT manual, AT+CSQ](https://www.rfsolutions.co.uk/content/download-files/A76XX_Series_AT_Command_Manual_V1.12%281%29.pdf).

## SD-карта

### Boot SD recovery (WS397)

If the normal WS397 firmware boots without a usable card, it displays a card
error and retries mounting about every five seconds without repainting each
attempt. Insert a valid FAT32 card: after mounting it, the device restarts once
to complete normal startup. No formatting or deletion is performed. This only
handles a failed boot mount, not removing a card during recording or reading.

The recovery screen uses built-in fonts and English fallback before settings
load. It stays awake to detect insertion, consuming battery. To pause recovery,
hold the centre/OK control for two seconds, then release: the existing power HAL
puts the device in deep sleep. Press centre/OK again to wake and retry. PWR and
BOOT are not recovery controls. Normal controls are unchanged once startup
succeeds. The self-test build retains its separate no-card diagnostics.

TODO(verify): on the real board, boot without a card, observe repeated failed
mounts, insert a valid FAT32 card, and confirm one restart into the normal menu.
Check a short centre tap does not sleep, a two-second hold sleeps only on release,
and centre wakes and restarts recovery. Also boot with the card already present,
record a note and check ordinary sleep. Never remove a card during filesystem
activity. Check text fit in four orientations; startup uses its default orientation
before saved settings load. An unreadable card must not enter the normal menu.
Measure battery current and check long/marginal-card retry behavior.

На наявній FAT32 карті створіть `/mindink` і `/sleep`; не видаляйте книги
або `/.crosspoint`. Скопіюйте config.example.json із `sd-card.example/mindink/`
як `/mindink/config.json`, введіть Wi-Fi, server_url та серверний API_KEY.
Не зберігайте цей заповнений файл у Git. Для локального HTTP URL потрібен IP Pi,
доступний пристрою; `127.0.0.1` означав би сам пристрій. Для HTTPS покладіть
довірений CA PEM у `/mindink/ca.pem`; перевірка сертифіката не вимикається.
Локальний HTTP передає ключ відкрито: використовуйте його лише у своїй тестовій LAN.
За замовчуванням Docker слухає localhost. Для локального стенда на Pi змініть
port mapping на `8000:8000`, або використовуйте налаштований HTTPS Tunnel.

Публічні налаштування записуються у `/mindink/settings.json`. Він має пріоритет
над секцією settings у config.json. `transport`: 0 Wi-Fi, 1 modem, 2 auto (Wi-Fi
першим). Екран сну використовує штатний механізм Reader:
відкрийте JPG/BMP через «Перегляд файлів», натисніть OK → «Екран сну» →
підтвердьте. У звичайному режимі BMP копіюється в `/sleep.bmp` у корені SD;
JPG перетворюється в цей BMP. JPG та звичайний BMP вмикають «Власне зображення».
Якщо активний прозорий режим, BMP/PNG натомість оновлює `/sleep-overlay.bmp`
або `/sleep-overlay.png` і зберігає прозорий режим. Для звичайного BMP спершу
виберіть «Власне зображення». На WS397 діє лише обраний режим екрана сну; окремий перемикач швидкого
відновлення за таймером прибрано. Щоб залишати сторінку з місяцем, виберіть
режим «Швидке відновлення», для картинки — «Власне зображення». Без `/sleep.bmp` вибирається BMP із `/.sleep` або `/sleep`.
PNG підтримується штатно лише як прозора накладка у відповідному режимі.
Старі поля `screensaver` та `image` у voice JSON і каталог `/screensavers` більше
не використовуються; наявні файли на карті автоматично не видаляються.
Записи/черга — `/mindink/notes`; максимум 100 локальних записів.

## Стендовий тест

1. Запустіть справжній backend; відкрийте `/health`, потім виконайте реальний
   Gemini smoke test з WAV за README. Демо на 8001 дає фіксовані відповіді.
2. Відкрийте книгу, запам'ятайте сторінку. Затисніть PWR на 3–5с, промовте
   українську нотатку й відпустіть. Очікується «Запис», стан черги, потім текст
   і шлях Markdown. Перевірте новий файл у vault, без редагування старих.
3. Скажіть «це до цієї книги»; перевірте джерело книги. Звичайна нотатка без
   такого наміру не повинна отримати джерело. Поставте голосове питання про
   збережені нотатки: відповідь має містити список джерел.
4. Вимкніть Wi-Fi, запишіть, перезапустіть пристрій, поверніть Wi-Fi. WAV має
   залишитися на карті й надіслатися без дубля. У Нотатках перевірте час/стан,
   текст, повтор і підтверджене локальне видалення.
5. Перевірте UP/DOWN прокручування, Back, таймер результату 20с та 0, новий PWR
   під час результату. Повернення має бути на ту саму сторінку. Повторіть із
   великим EPUB і всіма чотирма орієнтаціями; перевірте і/ї/є/ґ.
6. Утримуйте PWR понад 6с: плата не повинна вимкнутися. Запишіть 60с: перевірте
   WAV 16kHz/16bit/mono і чутність. Короткий <400мс запис має відкинутися.
   Перевірте лог помилок SD/DMA та запас стека/heap під час TLS.
7. Дочекайтеся простою: скрінсейвер лишається, пробудження — натискання стика.
   Перевірте наявні режими Sleep screen (логотип, порожній екран, обкладинка, Custom, Quick Resume)
   та штатний вибір: Перегляд файлів → JPG/BMP → OK → «Екран сну» → підтвердження. У налаштуваннях виберіть
   «Повністю вимкнути»: Back скасовує, OK вимикає. Виміряйте струм на батареї
   у deep sleep і після full-off; USB може утримувати живлення.
8. Відкрийте Про пристрій, відскануйте обидва QR. Перевірте обкладинку/текст
   після пробудження, обидва стилі головного меню і локальний файловий сервер.

## П'ять головних ризиків

- PWR/TG28: вимкнення довгого натискання, edge-події та REG10 ще не перевірені на платі.
- Аудіо/SD: gain, mono slot, затримки карти, DMA overflow, живлення та FAT32 після збою.
- Cellular: the local build enables status and HTTPS uploads; real LTE/TLS GET 200 and audio POST 202 were observed on 2026-11-25; final note processing and GPIO43 startup isolation still need checks. Lost binary framing requires restarting both ESP and modem.
- RAM і паралельність: TLS + відкритий EPUB + запис, radio handover і запас стека потребують вимірювань.
- Екран: орієнтації, українські шрифти, cache/decoder, QR, sleep current та точне повернення сторінки.

See the cellular signal section above for UART wiring, startup isolation,
and the local assembly build. In Modem mode, uploads and job polling use LTE;
Auto tries Wi-Fi first, then LTE. See `firmware/docs/internals/12_VOICE_NOTES.md` for
bounded binary-transfer cancellation and physical power-cycle recovery.

## Оновлення меню (2026-10-22)

На Waveshare: перегляд файлів — Налаштування → Система (System) → Browse Files;
передача — Налаштування → З'єднання (Connectivity) → File Transfer.
Головне меню містить Бібліотеку, Нотатки з мікрофоном, Налаштування й наявні
опційні каталоги/плагіни. Їх ще не видалено. У Про пристрій кнопка Докладніше
відкриває копірайт; OK або Back закриває вікно. Старт і логотипна заставка —
лише лого. Обкладинки та власні картинки скрінсейвера залишаються доступними.
