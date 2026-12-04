#pragma once
#include <Arduino.h>

#include <array>
#include <atomic>

#include "VoiceConfig.h"
namespace mindos {
struct NetReply {
  int status = 0;
  String body;
};
class BackendTransport {
 public:
  virtual ~BackendTransport() = default;
  virtual NetReply request(const VoiceConfig&, const String& path, const String& id, const String& metadata, bool poll,
                           std::atomic<bool>& cancel) = 0;
};
class WifiTransport final : public BackendTransport {
 public:
  NetReply request(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&) override;
};
class ModemTransport final : public BackendTransport {
  uint32_t lastSignalCheck = 0;
  bool signalChecked = false;
  bool sessionReady = false;
  uint32_t sessionStarted = 0;
  unsigned sessionBaud = 115200, sessionRequests = 0;
  String sessionApn, sessionBaseUrl, sessionCaFile;
  std::array<unsigned char, 32> sessionCaDigest{};
  NetReply requestOnce(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&);

 public:
  void close(std::atomic<bool>& cancel);
  bool signalCheckDue(uint32_t now) const;
  void checkSignal(std::atomic<bool>& cancel);
  NetReply request(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&) override;
};
}  // namespace mindos
