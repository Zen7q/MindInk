#pragma once
#include <Arduino.h>

#include "../../include/config.h"
namespace mindos {
enum class TransportKind : uint8_t { Wifi, Modem, Auto };
struct VoiceConfig {
  TransportKind transport = static_cast<TransportKind>(MINDOS_DEFAULT_TRANSPORT);
  unsigned resultSeconds = 20, recordSeconds = 0, gain = 2, adcVolume = 200, minimumMv = 3500;
  // Worker-local upload window; never persisted as a user setting.
  uint32_t uploadOffset = 0, uploadBytes = 0;
  String language = "uk", baseUrl, apiKey, ssid, password, apn, caFile = "/mindink/ca.pem";
  bool load();
  bool savePublic() const;
};
}  // namespace mindos
