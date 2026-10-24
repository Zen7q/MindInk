#if FREEINK_DEVICE_WS397
#include <HalStorage.h>
#include <HardwareSerial.h>
#include <Logging.h>

#include "../voice_notes/Transport.h"
#include "AtParser.h"
namespace mindos {
namespace {
enum class State { Power, Attention, Echo, Sim, Registration, Apn, Tls, Http, Upload, Action, Read, Stop };
class AtSession {
 public:
  HardwareSerial uart{1};
  std::atomic<bool>& cancel;
  bool sim = false, network = false;
  AtAction action;
  char line[512] = {};
  size_t used = 0;
  explicit AtSession(std::atomic<bool>& stop) : cancel(stop) {}
  bool wait(const char* expected, uint32_t timeout) {
    const uint32_t start = millis();
    while (millis() - start < timeout && !cancel.load()) {
      while (uart.available()) {
        const char c = uart.read();
        if (c == '>' && std::strcmp(expected, ">") == 0) return true;
        if (c == '\r') continue;
        if (c == '\n') {
          line[used] = 0;
          used = 0;
          if (terminalError(line)) return false;
          if (std::strcmp(line, "+CPIN: READY") == 0) sim = true;
          if (registered(line)) network = true;
          AtAction parsed;
          if (parseAction(line, parsed)) action = parsed;
          if (std::strcmp(line, expected) == 0) return true;
          if (std::strcmp(expected, "ACTION") == 0 && action.method >= 0) return true;
        } else {
          if (used >= sizeof(line) - 1) return false;
          line[used++] = c;
        }
      }
      delay(5);
    }
    return false;
  }
  bool command(const String& command, const char* expected = "OK", uint32_t timeout = 5000) {
    used = 0;
    uart.print(command);
    uart.print("\r\n");
    return wait(expected, timeout);
  }
  bool transfer(HalFile& file, size_t length) {
    uint8_t data[256];
    size_t sent = 0;
    const uint32_t start = millis();
    while (sent < length && !cancel.load() && millis() - start < 420000) {
      const int count = file.read(data, std::min(sizeof(data), length - sent));
      if (count <= 0 || uart.write(data, count) != size_t(count)) return false;
      sent += count;
      delay(20);  // SIMCom CFTRANRX resource pacing; UART has no RTS/CTS header.
    }
    return sent == length && wait("OK", RESPONSE_TIMEOUT_MS);
  }
};
bool safeAt(const String& text) {
  for (size_t i = 0; i < text.length(); ++i)
    if (static_cast<unsigned char>(text[i]) < 32 || text[i] == '"' || text[i] == '\\') return false;
  return true;
}
}  // namespace
NetReply ModemTransport::request(const VoiceConfig& config, const String& path, const String& id,
                                 const String& metadata, bool poll, std::atomic<bool>& cancel) {
  NetReply result;
  if (!MODEM_UART_LEVEL_VERIFIED || MODEM_RX < 0 || MODEM_TX < 0 || MODEM_PWREN < 0) return result;
  if (!config.baseUrl.startsWith("https://") || !safeAt(config.baseUrl + path) || !safeAt(config.apiKey) ||
      !safeAt(config.apn) || config.apiKey.length() > 80)
    return result;
  AtSession at(cancel);
  bool ok = true;
  // PWREN is only ever driven after an explicitly verified GPIO allocation.
  pinMode(MODEM_PWREN, OUTPUT);
  digitalWrite(MODEM_PWREN, !MODEM_OFF_HIGH);
  const uint32_t sessionStart = millis();
  State state = State::Power;
  String uploadName = "mindos-" + id + ".req";
  String caName = "mindos-ca.pem";
  bool httpActive = false;
  for (unsigned step = 0; step < 12 && ok && !cancel.load() && millis() - sessionStart < 600000; ++step) {
    switch (state) {
      case State::Power:
        delay(1000);
        state = State::Attention;
        break;
      case State::Attention: {
        ok = false;
        for (unsigned baud : {115200u, 9600u, 57600u, 38400u}) {
          at.uart.end();
          at.uart.begin(baud, SERIAL_8N1, MODEM_RX, MODEM_TX);
          if (at.command("AT", "OK", 1500)) {
            ok = true;
            break;
          }
        }
        state = State::Echo;
        break;
      }
      case State::Echo:
        ok = at.command("ATE0");
        state = State::Sim;
        break;
      case State::Sim:
        ok = at.command("AT+CPIN?") && at.sim;
        state = State::Registration;
        break;
      case State::Registration: {
        const uint32_t start = millis();
        while (!at.network && millis() - start < 60000 && !cancel.load()) {
          at.command("AT+CEREG?");
          if (!at.network) delay(500);
        }
        ok = at.network;
        state = State::Apn;
        break;
      }
      case State::Apn:
        ok = at.command("AT+CGDCONT=1,\"IP\",\"" + config.apn + "\"");
        state = State::Tls;
        break;
      case State::Tls: {
        auto ca = Storage.open(config.caFile.c_str());
        ok = ca && ca.size() > 0 && ca.size() <= 10240;
        if (ok)
          ok = at.command("AT+CCERTDOWN=\"" + caName + "\"," + String(ca.size()), ">") && at.transfer(ca, ca.size());
        ca.close();
        ok = ok && at.command("AT+CSSLCFG=\"sslversion\",0,3") && at.command("AT+CSSLCFG=\"authmode\",0,1") &&
             at.command("AT+CSSLCFG=\"cacert\",0,\"" + caName + "\"") && at.command("AT+CSSLCFG=\"enableSNI\",0,1");
        state = State::Http;
        break;
      }
      case State::Http: {
        ok = at.command("AT+HTTPINIT");
        httpActive = ok;
        // USERDATA is limited to 256 bytes by A76XX manual; context stays in the body.
        String headers = "X-API-Key: " + config.apiKey + "\\r\\nIdempotency-Key: " + id + "\\r\\nPrefer: respond-async";
        ok = ok && headers.length() <= 256 && at.command("AT+HTTPPARA=\"SSLCFG\",0") &&
             at.command("AT+HTTPPARA=\"URL\",\"" + config.baseUrl + path + "\"") &&
             at.command("AT+HTTPPARA=\"RECVTO\",15") && at.command("AT+HTTPPARA=\"USERDATA\",\"" + headers + "\"");
        state = State::Upload;
        break;
      }
      case State::Upload: {
        if (poll) {
          state = State::Action;
          break;
        }
        // HTTPDATA only accepts 153600 bytes. Stage larger WAVs with CFTRANRX/HTTPPOSTFILE.
        auto audio = Storage.open(("/mindink/notes/" + id + ".wav").c_str());
        auto combined = Storage.open("/mindink/modem-upload.tmp", O_WRONLY | O_CREAT | O_TRUNC);
        const String prefix = "--MindOSBoundary\r\nContent-Disposition: form-data; name=\"metadata\"\r\n\r\n" +
                              metadata +
                              "\r\n--MindOSBoundary\r\nContent-Disposition: form-data; name=\"audio\"; "
                              "filename=\"note.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
        ok = audio && combined && combined.print(prefix) == prefix.length();
        uint8_t buf[1024];
        while (ok && audio.available() && !cancel.load()) {
          int n = audio.read(buf, sizeof(buf));
          ok = n > 0 && combined.write(buf, n) == size_t(n);
          delay(1);
        }
        const String tail = "\r\n--MindOSBoundary--\r\n";
        ok = ok && combined.print(tail) == tail.length();
        combined.flush();
        combined.close();
        audio.close();
        combined = Storage.open("/mindink/modem-upload.tmp");
        ok = ok && combined && at.command("AT+CFTRANRX=\"c:/" + uploadName + "\"," + String(combined.size()), ">") &&
             at.transfer(combined, combined.size());
        combined.close();
        Storage.remove("/mindink/modem-upload.tmp");
        ok = ok && at.command("AT+HTTPPARA=\"CONTENT\",\"multipart/form-data; boundary=MindOSBoundary\"");
        state = State::Action;
        break;
      }
      case State::Action: {
        const String command = poll ? "AT+HTTPACTION=0" : "AT+HTTPPOSTFILE=\"" + uploadName + "\",1,1,1";
        at.action = {};
        ok = at.command(command) && (at.action.method >= 0 || at.wait("ACTION", RESPONSE_TIMEOUT_MS));
        result.status = at.action.status;
        ok = ok && at.action.bytes > 0 && at.action.bytes <= int(MAX_RESULT_BYTES);
        state = State::Read;
        break;
      }
      case State::Read: {
        // HTTPREAD's body is length-framed; never scan binary data for OK/ERROR.
        const int length = at.action.bytes;
        at.uart.print("AT+HTTPREAD=0," + String(length) + "\r\n");
        ok = at.wait("OK", RESPONSE_TIMEOUT_MS);
        const String expected = "+HTTPREAD: " + String(length);
        ok = ok && at.wait(expected.c_str(), RESPONSE_TIMEOUT_MS);
        result.body.reserve(length);
        const uint32_t start = millis();
        while (ok && result.body.length() < size_t(length) && millis() - start < RESPONSE_TIMEOUT_MS &&
               !cancel.load()) {
          if (at.uart.available())
            result.body += char(at.uart.read());
          else
            delay(5);
        }
        ok = ok && result.body.length() == size_t(length) && at.wait("+HTTPREAD: 0", RESPONSE_TIMEOUT_MS);
        state = State::Stop;
        break;
      }
      case State::Stop:
        step = 12;
        break;
    }
  }
  if (httpActive) at.command("AT+HTTPTERM", "OK", 3000);
  at.command("AT+FSCD=\"c:/\"");
  at.command("AT+FSDEL=\"" + uploadName + "\"", "OK", 3000);
  digitalWrite(MODEM_PWREN, MODEM_OFF_HIGH);
  at.uart.end();
  if (!ok || cancel.load()) result = {};
  return result;
}
}  // namespace mindos

#endif
