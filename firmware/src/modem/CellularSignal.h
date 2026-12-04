#pragma once

#include <cstdint>

namespace mindos {
enum class CellularSignal : int8_t { Unavailable = -1, Empty = 0, One, Two, Three, Four };

constexpr CellularSignal signalFromRssi(int rssi) {
  if (rssi == 0 || rssi == 99) return CellularSignal::Empty;
  if (rssi < 0 || rssi > 31) return CellularSignal::Unavailable;
  return static_cast<CellularSignal>(rssi / 8 + 1);
}

// Most recent completed modem session in this boot; renderers never poll UART.
CellularSignal cellularSignal();
}  // namespace mindos
