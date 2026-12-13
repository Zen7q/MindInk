#if FREEINK_DEVICE_WS397
#include "VoiceConfig.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
namespace mindos {
bool VoiceConfig::load() {
  auto file = Storage.open("/mindink/config.json");
  JsonDocument doc;
  if (file) {
    if (file.size() <= 4096) {
      if (deserializeJson(doc, Storage.readFile("/mindink/config.json"))) {
        LOG_ERR("VOICE", "Invalid SD configuration");
        doc.clear();
      }
    }
    file.close();
  }
  baseUrl = doc["server_url"] | "";
  apiKey = doc["api_key"] | "";
  ssid = doc["wifi_ssid"] | "";
  password = doc["wifi_password"] | "";
  apn = doc["apn"] | "";
  caFile = doc["ca_file"] | "/mindink/ca.pem";
  auto state = Storage.open("/mindink/settings.json");
  if (state) {
    JsonDocument overrides;
    if (state.size() <= 4096 && !deserializeJson(overrides, Storage.readFile("/mindink/settings.json")))
      doc["settings"] = overrides.as<JsonObject>();
    state.close();
  }
  JsonObject values = doc["settings"];
  transport = static_cast<TransportKind>(constrain(values["transport"] | int(transport), 0, 2));
  resultSeconds = constrain(values["result_timeout"] | 20, 0, 300);
  recordSeconds = constrain(values["record_limit_seconds"] | 0, 0, int(MAX_RECORD_SECONDS));
  gain = constrain(values["mic_gain"] | 2, 0, 7);
  adcVolume = constrain(values["adc_volume"] | 200, 0, 255);
  minimumMv = constrain(values["minimum_mv"] | 3500, 3300, 4100);
  language = values["language"] | "uk";
  if (language.length() > 12) language = "uk";
  return !baseUrl.isEmpty() && !apiKey.isEmpty();
}
bool VoiceConfig::savePublic() const {
  JsonDocument doc;
  doc["transport"] = int(transport);
  doc["result_timeout"] = resultSeconds;
  doc["record_limit_seconds"] = recordSeconds;
  doc["mic_gain"] = gain;
  doc["adc_volume"] = adcVolume;
  doc["minimum_mv"] = minimumMv;
  doc["language"] = language;
  auto file = Storage.open("/mindink/settings.tmp", O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  const bool ok = serializeJson(doc, file) > 0;
  file.flush();
  file.close();
  return ok && Storage.replaceFile("/mindink/settings.tmp", "/mindink/settings.json");
}
}  // namespace mindos

#endif
