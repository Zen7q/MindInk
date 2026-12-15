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

## AI голосовий записник. І читалка як додаткова можливість.

Утримуй **PWR**, говори й відпусти. MindInk перетворює думки на впорядковані Markdown-нотатки у сховищі Obsidian та показує результат на e-ink екрані.

Голосові нотатки — головне призначення проєкту. Читання книжок — корисна додаткова функція на основі **CrossPoint Reader**.

> [!NOTE]
> **Робочий прототип, який активно шліфується.** AI-нотатки вже працюють, тестуються й оптимізуються для точнішого розпізнавання та швидших відповідей. Тривалий запис без фіксованого таймера реалізований і ще тестується; діють обмеження пам’яті, батареї, мережі та AI-сервісу.

<p align="center">
  <img src="assets/media/prototype-demo.gif" width="320" alt="Коротка демонстрація реального прототипу в режимі читання.">
  <br><sub>Коротка демонстрація реального прототипу в режимі читання.</sub>
</p>

## Від думки до нотатки

1. Утримуй PWR під час розмови; відпусти, щоб завершити запис.
2. Raspberry Pi отримує аудіо. Gemini розпізнає його, підбирає наявну папку-категорію або створює нову та оформлює нотатку.
3. Прочитай результат на MindInk, а Markdown-файл збережеться в Obsidian.

- **Тривалі записи:** без фіксованого таймера; довге аудіо передається частинами з можливістю продовження й обробляється в одну нотатку.
- **Нотатки на власному сервері:** Markdown-сховище та черга обробки на Pi, синхронізація Obsidian LiveSync через Tailscale.
- **Контекст читання:** записана під час читання думка прив’язується до книги та збереженої сторінки.
- **Додаткова читалка:** бібліотека, прогрес читання та перехід до сторінки з пов’язаної нотатки.

Для Gemini потрібен інтернет; аудіо передається Google. Сховище й черга залишаються на твоєму сервері.

## Реальний прототип

<table><tr><td align="center"><img src="assets/media/prototype-outdoors.jpg" width="240" alt="Надворі"><br>Надворі</td><td align="center"><img src="assets/media/reading-mode.jpg" width="240" alt="Режим читання"><br>Режим читання</td><td align="center"><img src="assets/media/about-prototype.jpg" width="240" alt="Екран About"><br>Екран About</td></tr></table>

<sub>Справжні фото попередніх збірок; відтоді інтерфейс Notes уже змінився.</sub>

## Що зараз шліфується

AI-нотатками вже можна користуватися. Зараз покращуються швидкість відповіді, розпізнавання, надійність довгих записів і відновлення після втрати мережі. Додатковий LTE-шлях ще перевіряється; реєстрація та передача залежать від модема, SIM і мережі.

### Далі — Telegram

Інтеграція з Telegram запланована на майбутню ітерацію. Зараз її ще не реалізовано.

## Початок роботи

На 64-бітній Raspberry Pi OS / Debian arm64 виконай із кореня клонованого репозиторію:

```bash
sudo bash install.sh
```

Пройди [налаштування Pi](INSTALL_PI.md), потім скопіюй [приклад конфігурації пристрою](sd-card.example/mindink/config.example.json) у `/mindink/config.json` на TF-карті. Ключ Gemini зберігай на сервері.

Збірка прошивки з підтримкою модема через PlatformIO:

```bash
pio run -d firmware -e ws397-modem
```

[Інструкція пристрою](MINDOS_RUN.md) · [Розробка сервера](BACKEND_DEVELOPMENT.md) · [Obsidian LiveSync](deploy/livesync/README.md)

## Обладнання та документація

Прототип використовує плату з 3,97-дюймовим e-paper екраном 800 × 480, аудіокодеком ES8311 і TF-картою. Wi-Fi вбудований, а мобільний зв’язок працює через окремий модуль.

| Компонент | Документація |
|---|---|
| Waveshare ESP32-S3-ePaper-3.97 | [Матеріали плати](https://docs.waveshare.com/ESP32-S3-ePaper-3.97/Resources-And-Documents) · [Схема](hardware/reference/ESP32-S3_e-Paper-3.97-schematic.pdf) |
| Мікроконтролер ESP32-S3 | [Офіційний даташіт](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) |
| Зовнішній модем SIMCom A7672E / A76XX | [Виробник і завантаження](https://www.simcom.com/product/A7672.html) |
| Плата модема | [Локальна апаратна документація](hardware/reference/24mmX24mm%20Small-Size.pdf) |
| Протокол модема | [AT-команди](hardware/reference/A76XX_AT.pdf) · [HTTP(S)](hardware/reference/A76XX_HTTP.pdf) |

---

Автор — **BinioDev**. Основа читалки — [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) та його FreeInk SDK; вдячність і оригінальні повідомлення про авторство збережено за їхніми авторами. Див. [ліцензії сторонніх компонентів](THIRD_PARTY_LICENSES.md).

[Блог](https://blog.a-binio.dev) · [Повідомити про проблему](https://github.com/Zen7q/MindInk/issues)
