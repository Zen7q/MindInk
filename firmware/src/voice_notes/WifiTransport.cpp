#if FREEINK_DEVICE_WS397
#include <HTTPClient.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "RecordingSlice.h"
#include "Transport.h"
namespace mindos {
namespace {
class MultipartStream final : public Stream {
  String prefix, suffix = "\r\n--MindOSBoundary--\r\n";
  RecordingSlice file;
  size_t at = 0, length = 0;
  std::atomic<bool>& cancel;

 public:
  MultipartStream(const String& path, const String& metadata, const VoiceConfig& config, std::atomic<bool>& stop)
      : file(path.c_str(), config.uploadOffset, config.uploadBytes), cancel(stop) {
    prefix = "--MindOSBoundary\r\nContent-Disposition: form-data; name=\"metadata\"\r\n\r\n" + metadata +
             "\r\n--MindOSBoundary\r\nContent-Disposition: form-data; name=\"audio\"; "
             "filename=\"note.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
    if (file) length = file.size();
  }
  size_t total() const { return prefix.length() + length + suffix.length(); }
  bool valid() const { return bool(file) && length > 44; }
  int available() override { return cancel.load() ? 0 : total() - at; }
  int read() override {
    if (!available()) return -1;
    int result;
    if (at < prefix.length())
      result = prefix[at];
    else if (at < prefix.length() + length) {
      uint8_t byte;
      result = file.read(&byte, 1) == 1 ? byte : -1;
    } else
      result = suffix[at - prefix.length() - length];
    if (result >= 0) ++at;
    return result;
  }
  size_t readBytes(char* buffer, size_t wanted) override {
    size_t count = 0;
    while (count < wanted && available()) {
      if (at >= prefix.length() && at < prefix.length() + length) {
        size_t n = std::min(wanted - count, prefix.length() + length - at);
        int got = file.read(buffer + count, n);
        if (got <= 0) break;
        count += got;
        at += got;
      } else {
        int c = read();
        if (c < 0) break;
        buffer[count++] = c;
      }
    }
    return count;
  }
  int peek() override { return -1; }
  size_t write(uint8_t) override { return 0; }
};
class BoundedReply final : public Stream {
 public:
  char data[MAX_RESULT_BYTES + 1] = {};
  size_t used = 0;
  size_t write(uint8_t value) override {
    if (used == MAX_RESULT_BYTES) return 0;
    data[used++] = value;
    data[used] = 0;
    return 1;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};
// Exactly one network worker owns this bounded response buffer.
BoundedReply response;
}  // namespace
NetReply WifiTransport::request(const VoiceConfig& config, const String& path, const String& id, const String& metadata,
                                bool poll, std::atomic<bool>& cancel) {
  NetReply result;
  const bool owned = WiFi.getMode() == WIFI_MODE_NULL;
  if (!owned) return result;  // Reader/AP/web flows retain exclusive radio ownership.
  if (config.ssid.isEmpty()) {
    LOG_ERR("VOICE_NET", "Wi-Fi SSID is missing from SD config");
    return result;
  }
  if (cancel.load()) return result;
  WiFi.mode(WIFI_STA);
  WiFi.begin(config.ssid.c_str(), config.password.c_str());
  const uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 12000 && !cancel.load()) delay(20);
  LOG_INF("VOICE_NET", "Wi-Fi join status=%d cancelled=%u", int(WiFi.status()), unsigned(cancel.load()));
  if (WiFi.status() == WL_CONNECTED && !cancel.load()) {
    WiFiClient plain;
    WiFiClientSecure tls;
    HTTPClient http;
    String ca;
    const String url = config.baseUrl + path;
    bool opened = false;
    if (url.startsWith("https://")) {
      char pem[4097];
      const size_t n = Storage.readFileToBuffer(config.caFile.c_str(), pem, sizeof(pem));
      if (n > 0 && n < sizeof(pem) - 1) {
        ca = pem;
        tls.setCACert(ca.c_str());
        opened = http.begin(tls, url);
      }
    } else if (url.startsWith("http://"))
      opened = http.begin(plain, url);
    if (!opened) LOG_ERR("VOICE_NET", "Cannot open backend URL; check scheme and HTTPS CA file");
    if (opened) {
      http.setConnectTimeout(5000);
      http.setTimeout(RESPONSE_TIMEOUT_MS);
      http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      http.addHeader("X-API-Key", config.apiKey);
      http.addHeader("Idempotency-Key", id);
      http.addHeader("Prefer", "respond-async");
      if (poll)
        result.status = http.GET();
      else {
        http.addHeader("Content-Type", "multipart/form-data; boundary=MindOSBoundary");
        MultipartStream body("/mindink/notes/" + id + ".wav", metadata, config, cancel);
        if (body.valid()) result.status = http.sendRequest("POST", &body, body.total());
      }
      response.used = 0;
      response.data[0] = 0;
      if (result.status > 0 && http.getSize() <= int(MAX_RESULT_BYTES) && !cancel.load() &&
          http.writeToStream(&response) >= 0)
        result.body = response.data;
      LOG_INF("VOICE_NET", "%s HTTP status=%d reply_bytes=%u", poll ? "GET" : "POST", result.status,
              unsigned(result.body.length()));
      http.end();
    }
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return result;
}
}  // namespace mindos

#endif
