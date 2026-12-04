#pragma once

// Sources: PORT_NOTES.md and vendor revision 9b12d40731a80213b927ee8a421cae4082952819.
// GPIO0 is input-only in the existing board port and is never a MindOS control.
#ifndef MODEM_UART_LEVEL_VERIFIED
#define MODEM_UART_LEVEL_VERIFIED 0
#endif
#ifndef MINDOS_DEFAULT_TRANSPORT
#define MINDOS_DEFAULT_TRANSPORT 0
#endif
namespace mindos {
inline constexpr char VERSION[] = CROSSPOINT_VERSION;
inline constexpr char GITHUB_URL[] = "https://github.com/Zen7q/Mindink";
inline constexpr char BLOG_URL[] = "https://blog.a-binio.dev";
inline constexpr int AUDIO_MCLK = 13, AUDIO_BCLK = 14, AUDIO_WS = 47, AUDIO_IN = 21, AUDIO_OUT = 48;
inline constexpr int AUDIO_PA = 39;
inline constexpr int SDA = 41, SCL = 42;
inline constexpr int STICK_UP = 4, STICK_PRESS = 5, STICK_DOWN = 6;
inline constexpr int EPD_RESET = 46;
// Official Arduino 02_E-Paper_Example/DEV_Config.h: SCK, DIN, CS, DC, RST, BUSY.
inline constexpr int EPD_SLEEP_INPUTS[] = {11, 12, 10, 9, 46, 3};
inline constexpr int PORT_UNUSED_INPUTS[] = {0, 1, 2, 13, 14, 21, 38, 39, 40, 43, 44, 45, 47, 48};
// Supplied wiring leaves P1 PWREN open. The module has its own battery supply.
inline constexpr bool MODEM_EXTERNAL_POWER = true;
// WS397 header: RX/TP4 is GP43; TX/TP5 is GP44. UART1 is remapped here.
inline constexpr int MODEM_RX = 43, MODEM_TX = 44, MODEM_PWREN = -1;
inline constexpr bool MODEM_OFF_HIGH = false;
inline constexpr bool MODEM_UART_READY = MODEM_UART_LEVEL_VERIFIED && MODEM_RX > 0 && MODEM_TX > 0 &&
                                         MODEM_RX != MODEM_TX && (MODEM_EXTERNAL_POWER || MODEM_PWREN > 0);
static_assert(MODEM_RX != 0 && MODEM_TX != 0 && MODEM_PWREN != 0, "GPIO0 is never a MindOS feature pin");
inline constexpr unsigned SAMPLE_RATE = 16000, MIN_RECORD_MS = 400;
inline constexpr unsigned MAX_RECORD_SECONDS = 60, RESPONSE_TIMEOUT_MS = 15000;
inline constexpr unsigned MAX_RESULT_BYTES = 16384, MAX_LOCAL_NOTES = 100;
inline constexpr unsigned MAX_NOTE_BODY_CHARS = 65536, MAX_NOTE_BODY_BYTES = 262144;
}  // namespace mindos
