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

## Голосовой AI-блокнот. Чтение книг — дополнительная функция.

Удерживай **PWR**, говори и отпусти кнопку. MindInk превращает мысли в упорядоченные Markdown-заметки в хранилище Obsidian и показывает результат на e-ink экране.

Голосовые заметки — основное назначение проекта. Чтение книг — полезная дополнительная функция на базе **CrossPoint Reader**.

> [!NOTE]
> **Рабочий прототип, который активно дорабатывается.** AI-заметки уже работают, тестируются и оптимизируются для более точного распознавания и быстрых ответов. Длительная запись без фиксированного таймера реализована и ещё тестируется; действуют ограничения памяти, батареи, сети и AI-сервиса.

<p align="center">
  <img src="assets/media/prototype-demo.gif" width="320" alt="Короткая демонстрация реального прототипа в режиме чтения.">
  <br><sub>Короткая демонстрация реального прототипа в режиме чтения.</sub>
</p>

## От мысли к заметке

1. Удерживай PWR во время речи; отпусти, чтобы закончить запись.
2. Raspberry Pi получает аудио. Gemini распознаёт речь, выбирает подходящую существующую папку-категорию или создаёт новую и оформляет заметку.
3. Прочитай результат на MindInk. Markdown-файл сохранится в Obsidian.

- **Длительные записи:** без фиксированного таймера; длинное аудио передаётся частями с возможностью продолжения и обрабатывается в одну заметку.
- **Данные на своём сервере:** Markdown-хранилище и очередь обработки на Pi, синхронизация Obsidian LiveSync через Tailscale.
- **Контекст чтения:** мысль, записанная во время чтения, связывается с книгой и сохранённой страницей.
- **Дополнительная читалка:** библиотека, прогресс чтения и переход к странице из связанной заметки.

Для Gemini нужен интернет; аудио передаётся Google. Хранилище и очередь остаются на твоём сервере.

## Настоящий прототип

<table><tr><td align="center"><img src="assets/media/prototype-outdoors.jpg" width="240" alt="На улице"><br>На улице</td><td align="center"><img src="assets/media/reading-mode.jpg" width="240" alt="Режим чтения"><br>Режим чтения</td><td align="center"><img src="assets/media/about-prototype.jpg" width="240" alt="Экран About"><br>Экран About</td></tr></table>

<sub>Реальные фотографии предыдущих сборок; с тех пор интерфейс Notes изменился.</sub>

## Что сейчас дорабатывается

AI-заметками уже можно пользоваться. Сейчас улучшаются скорость ответа, распознавание, надёжность длительных записей и восстановление после потери сети. Дополнительный LTE-путь ещё проверяется; регистрация и передача зависят от модема, SIM и сети.

### Далее — Telegram

Интеграция с Telegram запланирована на будущий этап. Сейчас она ещё не реализована.

## Начало работы

На 64-битной Raspberry Pi OS / Debian arm64 выполни из корня клонированного репозитория:

```bash
sudo bash install.sh
```

Пройди [настройку Pi](INSTALL_PI.md), затем скопируй [пример конфигурации устройства](sd-card.example/mindink/config.example.json) в `/mindink/config.json` на TF-карте. Ключ Gemini храни на сервере.

Сборка прошивки с поддержкой модема через PlatformIO:

```bash
pio run -d firmware -e ws397-modem
```

[Инструкция устройства](MINDOS_RUN.md) · [Разработка сервера](BACKEND_DEVELOPMENT.md) · [Obsidian LiveSync](deploy/livesync/README.md)

## Оборудование и документация

Прототип использует плату с e-paper экраном 3,97 дюйма, 800 × 480, аудиокодеком ES8311 и TF-картой. Wi-Fi встроен, для мобильной связи используется отдельный модуль.

| Компонент | Документация |
|---|---|
| Waveshare ESP32-S3-ePaper-3.97 | [Материалы платы](https://docs.waveshare.com/ESP32-S3-ePaper-3.97/Resources-And-Documents) · [Схема](hardware/reference/ESP32-S3_e-Paper-3.97-schematic.pdf) |
| Микроконтроллер ESP32-S3 | [Официальный даташит](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) |
| Внешний модем SIMCom A7672E / A76XX | [Производитель и загрузки](https://www.simcom.com/product/A7672.html) |
| Плата модема | [Локальная аппаратная документация](hardware/reference/24mmX24mm%20Small-Size.pdf) |
| Протокол модема | [AT-команды](hardware/reference/A76XX_AT.pdf) · [HTTP(S)](hardware/reference/A76XX_HTTP.pdf) |

---

Автор — **BinioDev**. Основа читалки — [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) и его FreeInk SDK; благодарность и оригинальные уведомления об авторстве сохранены за их создателями. См. [лицензии сторонних компонентов](THIRD_PARTY_LICENSES.md).

[Блог](https://blog.a-binio.dev) · [Сообщить о проблеме](https://github.com/Zen7q/MindInk/issues)
