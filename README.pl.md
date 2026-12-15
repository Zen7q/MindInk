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

## Notatnik głosowy AI. Czytnik książek jako dodatek.

Przytrzymaj **PWR**, powiedz myśl i puść przycisk. MindInk zamienia nagranie w uporządkowaną notatkę Markdown w skarbcu Obsidiana i pokazuje wynik na ekranie e-ink.

Notatki głosowe są głównym celem projektu. Czytanie książek to dodatkowa funkcja oparta na **CrossPoint Reader**.

> [!NOTE]
> **Działający prototyp, nadal rozwijany.** Notatki AI już działają, są testowane i optymalizowane pod kątem rozpoznawania mowy oraz szybkości odpowiedzi. Długie nagrania bez stałego limitu czasu są zaimplementowane i nadal testowane; obowiązują ograniczenia pamięci, baterii, sieci i usługi AI.

<p align="center">
  <img src="assets/media/prototype-demo.gif" width="320" alt="Krótka prezentacja fizycznego prototypu w trybie czytania.">
  <br><sub>Krótka prezentacja fizycznego prototypu w trybie czytania.</sub>
</p>

## Od myśli do notatki

1. Przytrzymaj PWR podczas mówienia; puść, aby zakończyć nagranie.
2. Raspberry Pi odbiera dźwięk. Gemini tworzy transkrypcję, wybiera pasujący istniejący folder kategorii lub tworzy nowy i formatuje notatkę.
3. Odczytaj wynik na MindInk. Plik Markdown pozostaje w Obsidianie.

- **Długie nagrania:** bez stałego limitu czasu; dźwięk jest wysyłany we wznawialnych częściach i przetwarzany w jedną notatkę.
- **Własne dane:** skarbiec Markdown i kolejka przetwarzania na Pi, synchronizacja Obsidian LiveSync przez Tailscale.
- **Kontekst czytania:** myśl nagrana podczas lektury jest powiązana z książką i zapisaną stroną.
- **Dodatkowy czytnik:** biblioteka, postęp czytania i powrót do strony z powiązanej notatki.

Gemini wymaga internetu i przesyłania nagrań do Google. Skarbiec oraz kolejka pozostają na własnym serwerze.

## Prawdziwy prototyp

<table><tr><td align="center"><img src="assets/media/prototype-outdoors.jpg" width="240" alt="Na zewnątrz"><br>Na zewnątrz</td><td align="center"><img src="assets/media/reading-mode.jpg" width="240" alt="Tryb czytania"><br>Tryb czytania</td><td align="center"><img src="assets/media/about-prototype.jpg" width="240" alt="Ekran About"><br>Ekran About</td></tr></table>

<sub>Autentyczne zdjęcia wcześniejszych wersji; obecny interfejs Notes od tego czasu się zmienił.</sub>

## Co teraz dopracowujemy

Z notatek AI można już korzystać. Obecne prace dotyczą szybkości odpowiedzi, jakości transkrypcji, niezawodności długich nagrań i odzyskiwania połączenia. Opcjonalna ścieżka LTE nadal jest weryfikowana; rejestracja i transmisja zależą od modemu, karty SIM oraz sieci.

### W planach: Telegram

Integracja z Telegramem jest planowana na przyszły etap. Nie została jeszcze zaimplementowana.

## Pierwsze kroki

Na 64-bitowym Raspberry Pi OS / Debian arm64 uruchom w katalogu sklonowanego repozytorium:

```bash
sudo bash install.sh
```

Wykonaj [konfigurację Pi](INSTALL_PI.md), a następnie skopiuj [przykładową konfigurację urządzenia](sd-card.example/mindink/config.example.json) do `/mindink/config.json` na karcie TF. Klucz Gemini przechowuj na serwerze.

Budowanie firmware z obsługą modemu w PlatformIO:

```bash
pio run -d firmware -e ws397-modem
```

[Instrukcja urządzenia](MINDOS_RUN.md) · [Rozwój serwera](BACKEND_DEVELOPMENT.md) · [Obsidian LiveSync](deploy/livesync/README.md)

## Sprzęt i dokumentacja

Prototyp korzysta z płytki z ekranem e-paper 3,97 cala, 800 × 480, kodekiem audio ES8311 i kartą TF. Wi-Fi jest wbudowane; łączność komórkowa wymaga osobnego modułu.

| Element | Dokumentacja |
|---|---|
| Waveshare ESP32-S3-ePaper-3.97 | [Materiały producenta](https://docs.waveshare.com/ESP32-S3-ePaper-3.97/Resources-And-Documents) · [Schemat](hardware/reference/ESP32-S3_e-Paper-3.97-schematic.pdf) |
| Mikrokontroler ESP32-S3 | [Oficjalna karta katalogowa](https://documentation.espressif.com/esp32-s3_datasheet_en.pdf) |
| Zewnętrzny modem SIMCom A7672E / A76XX | [Producent i pliki](https://www.simcom.com/product/A7672.html) |
| Płytka modemu | [Lokalna dokumentacja sprzętowa](hardware/reference/24mmX24mm%20Small-Size.pdf) |
| Protokół modemu | [Komendy AT](hardware/reference/A76XX_AT.pdf) · [HTTP(S)](hardware/reference/A76XX_HTTP.pdf) |

---

Autor: **BinioDev**. Podstawy czytnika pochodzą z [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader) i jego FreeInk SDK; uznanie oraz oryginalne informacje o autorstwie należą do ich twórców. Zobacz [licencje zależności](THIRD_PARTY_LICENSES.md).

[Blog](https://blog.a-binio.dev) · [Zgłoś problem](https://github.com/Zen7q/MindInk/issues)
