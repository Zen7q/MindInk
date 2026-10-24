#pragma once
#include <Arduino.h>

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
 public:
  NetReply request(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&) override;
};
}  // namespace mindos
