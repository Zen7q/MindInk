#if FREEINK_DEVICE_WS397
#include <HalStorage.h>
#include <HardwareSerial.h>
#include <Logging.h>
#include <mbedtls/sha256.h>

#include "../voice_notes/Transport.h"
#include "AtParser.h"
#include "CellularSignal.h"
namespace mindos {
namespace {
std::atomic<CellularSignal> lastSignal{CellularSignal::Unavailable};
// Without PWREN an incomplete binary transfer needs a physical modem power cycle.
bool commandModeLost = false;
enum class State { Power, Attention, Echo, Sim, Registration, Apn, Tls, Http, Upload, Action, Read, Stop };
class AtSession {
 public:
  HardwareSerial uart{1};
  std::atomic<bool>& cancel;
  bool sim = false, network = false, simBlocked = false;
  int registration = -1, rssi = -1;
  AtAction action;
  char line[512] = {};
  size_t used = 0;
  unsigned baudRate = 115200;
  bool terminalSeen = false, dataMode = false;
  explicit AtSession(std::atomic<bool>& stop) : cancel(stop) {}
  bool wait(const char* expected, uint32_t timeout, bool cleanup = false) {
    terminalSeen = false;
    const uint32_t start = millis();
    while (millis() - start < timeout && (cleanup || !cancel.load())) {
      while (uart.available() && millis() - start < timeout && (cleanup || !cancel.load())) {
        const char c = uart.read();
        if (c == '>' && std::strcmp(expected, ">") == 0) return true;
        if (c == '\r') continue;
        if (c == '\n') {
          line[used] = 0;
          used = 0;
          if (simUnavailable(line)) {
            simBlocked = true;
            // simUnavailable accepts only known SIM status strings/numeric errors.
            LOG_INF("MODEM", "SIM status: %s", line);
          }
          if (terminalError(line)) {
            terminalSeen = true;
            LOG_ERR("MODEM", "AT command rejected");
            return false;
          }
          if (std::strcmp(line, "+CPIN: READY") == 0) sim = true;
          if (parseRegistration(line, registration)) network = registration == 1 || registration == 5;
          parseSignal(line, rssi);
          AtAction parsed;
          if (parseAction(line, parsed)) action = parsed;
          if (std::strcmp(line, expected) == 0) {
            if (std::strcmp(line, "OK") == 0) terminalSeen = true;
            return true;
          }
          if (std::strcmp(expected, "ACTION") == 0 && action.method >= 0) return true;
        } else {
          if (used >= sizeof(line) - 1) return false;
          line[used++] = c;
        }
      }
      delay(baudRate >= 460800 ? 1 : 5);
    }
    return false;
  }
  bool command(const String& command, const char* expected = "OK", uint32_t timeout = 5000, bool cleanup = false) {
    simBlocked = false;
    if (commandModeLost || (cancel.load() && !cleanup)) return false;
    used = 0;
    uart.print(command);
    uart.print("\r\n");
    const bool ok = wait(expected, timeout, cleanup);
    if (!ok) {
      char name[32] = {};
      size_t i = 0;
      while (i + 1 < sizeof(name) && i < command.length() && command[i] != '=' && command[i] != '?') {
        name[i] = command[i];
        ++i;
      }
      LOG_ERR("MODEM", "%s failed terminal=%u cancelled=%u", name, unsigned(terminalSeen), unsigned(cancel.load()));
    }
    return ok;
  }
  bool findBaud(unsigned preferred = 115200) {
    const unsigned rates[] = {preferred, 115200, 921600, 9600, 57600, 38400};
    for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
      bool duplicate = false;
      for (size_t j = 0; j < i; ++j) duplicate = duplicate || rates[j] == rates[i];
      if (duplicate) continue;
      if (cancel.load()) break;
      uart.end();
      uart.begin(rates[i], SERIAL_8N1, MODEM_RX, MODEM_TX);
      baudRate = rates[i];
      if (command("AT", "OK", 1500)) return true;
    }
    return false;
  }
  bool preferFastBaud() {
    if (baudRate == 921600) return true;
    const unsigned previous = baudRate;
    const bool accepted = command("AT+IPR=921600", "OK", 9000);
    if (!accepted && terminalSeen) return !cancel.load();  // Explicit rejection leaves the old rate intact.
    if (cancel.load()) return false;
    uart.end();
    uart.begin(921600, SERIAL_8N1, MODEM_RX, MODEM_TX);
    baudRate = 921600;
    if (command("AT", "OK", 1500)) {
      LOG_INF("MODEM", "UART verified baud=%u", baudRate);
      return true;
    }
    // IPR is temporary (AT manual 10.2.3); restore before sending any binary frame.
    command("AT+IPR=" + String(previous), "OK", 9000, true);
    return findBaud(previous);
  }

  bool uploadFile(const String& command, HalFile& file) {
    if (cancel.load()) return false;
    const size_t length = file.size();
    const uint64_t wireMs = (uint64_t(length) * 10000 + baudRate - 1) / baudRate;
    const unsigned pacingDelay = baudRate >= 460800 ? 1 : 20;
    const uint64_t pacingMs = ((uint64_t(length) + 255) / 256) * pacingDelay;
    if (!length || wireMs + pacingMs + 10000 > 420000) {
      LOG_ERR("MODEM", "Frame exceeds UART budget: baud=%u bytes=%u", baudRate, unsigned(length));
      return false;
    }
    // A lost prompt is ambiguous: never send AT commands into a possible payload.
    dataMode = true;
    if (!this->command(command, ">", 120000, true)) {
      dataMode = !terminalSeen;
      commandModeLost = dataMode;
      if (commandModeLost) {
        lastSignal.store(CellularSignal::Unavailable);
        LOG_ERR("MODEM", "Binary prompt missing; power-cycle both ESP and modem before retrying");
      }
      return false;
    }
    uint8_t data[256];
    size_t sent = 0;
    bool valid = true;
    const uint32_t start = millis();
    // Complete the declared frame even after cancellation. The caller will not POST it.
    while (sent < length && millis() - start < 420000) {
      const size_t count = std::min(sizeof(data), length - sent);
      if (file.read(data, count) != int(count)) {
        valid = false;
        memset(data, 0, count);
      }
      const size_t written = uart.write(data, count);
      sent += written;
      if (written != count) break;
      delay(pacingDelay);
    }
    LOG_INF("MODEM", "UART payload bytes=%u elapsed_ms=%u baud=%u", unsigned(sent), millis() - start, baudRate);
    if (sent == length) {
      const bool acknowledged = wait("OK", 120000, true);
      dataMode = !terminalSeen;
      valid = valid && acknowledged;
    }
    commandModeLost = dataMode;
    if (commandModeLost) lastSignal.store(CellularSignal::Unavailable);
    if (commandModeLost) LOG_ERR("MODEM", "Binary transfer incomplete; power-cycle both ESP and modem before retrying");
    return valid && !dataMode && !cancel.load();
  }
};
bool certificateDigest(const String& path, std::array<unsigned char, 32>& digest) {
  auto file = Storage.open(path.c_str());
  if (!file) return false;
  const size_t expected = file.size();
  mbedtls_sha256_context hash;
  mbedtls_sha256_init(&hash);
  bool ok = expected > 0 && expected <= 10240 && mbedtls_sha256_starts(&hash, 0) == 0;
  uint8_t bytes[128];
  size_t read = 0;
  const uint32_t started = millis();
  while (ok && read < expected && millis() - started < 5000) {
    const int count = file.read(bytes, std::min(sizeof(bytes), expected - read));
    ok = count > 0 && mbedtls_sha256_update(&hash, bytes, count) == 0;
    if (count > 0) read += count;
    delay(1);
  }
  ok = ok && read == expected && mbedtls_sha256_finish(&hash, digest.data()) == 0;
  mbedtls_sha256_free(&hash);
  file.close();
  return ok;
}
bool safeAt(const String& text) {
  for (size_t i = 0; i < text.length(); ++i)
    if (static_cast<unsigned char>(text[i]) < 32 || text[i] == '"' || text[i] == '\\') return false;
  return true;
}
}  // namespace
CellularSignal cellularSignal() { return lastSignal.load(); }

bool ModemTransport::signalCheckDue(uint32_t now) const {
  constexpr uint32_t CHECK_INTERVAL_MS = 60000;
  return MODEM_UART_READY && MODEM_EXTERNAL_POWER && (!signalChecked || now - lastSignalCheck >= CHECK_INTERVAL_MS);
}

void ModemTransport::checkSignal(std::atomic<bool>& cancel) {
  if (!signalCheckDue(millis()) || cancel.load() || commandModeLost) return;
  constexpr uint32_t STATUS_TIMEOUT_MS = 9000;
  AtSession at(cancel);
  CellularSignal signal = CellularSignal::Unavailable;
  LOG_INF("MODEM", "Checking SIM and LTE registration");
  if (at.findBaud(sessionBaud) && at.preferFastBaud() && at.command("ATE0", "OK", 1500)) {
    sessionBaud = at.baudRate;
    at.sim = false;
    if (!at.command("AT+CPIN?", "OK", STATUS_TIMEOUT_MS) || !at.sim) {
      if (at.simBlocked) signal = CellularSignal::Empty;
    } else {
      at.rssi = -1;
      const bool measured = at.command("AT+CSQ", "OK", STATUS_TIMEOUT_MS);
      const auto strength = measured ? signalFromRssi(at.rssi) : CellularSignal::Unavailable;
      // Query registration last; its URCs may be disabled.
      at.registration = -1;
      if (at.command("AT+CEREG?", "OK", STATUS_TIMEOUT_MS) && at.registration >= 0) {
        signal = at.registration == 1 || at.registration == 5 ? strength : CellularSignal::Empty;
      }
    }
  }
  at.uart.end();
  lastSignalCheck = millis();
  signalChecked = true;
  if (!cancel.load()) {
    lastSignal.store(signal);
    LOG_INF("MODEM", "Status: sim_ready=%u rssi=%d cereg=%d bars=%d", unsigned(at.sim), at.rssi, at.registration,
            int(signal));
  }
}

void ModemTransport::close(std::atomic<bool>& cancel) {
  const bool active = sessionReady;
  sessionReady = false;
  if (!active || commandModeLost) return;
  AtSession at(cancel);
  at.uart.begin(sessionBaud, SERIAL_8N1, MODEM_RX, MODEM_TX);
  if (at.command("AT", "OK", 1500, true)) at.command("AT+HTTPTERM", "OK", 5000, true);
  at.uart.end();
}
NetReply ModemTransport::request(const VoiceConfig& config, const String& path, const String& id,
                                 const String& metadata, bool poll, std::atomic<bool>& cancel) {
  const bool reused = sessionReady;
  auto result = requestOnce(config, path, id, metadata, poll, cancel);
  // A read-only poll can recover immediately; ambiguous POST retries retain the existing idempotency flow.
  if (reused && poll && result.status == 0 && !cancel.load() && !commandModeLost)
    result = requestOnce(config, path, id, metadata, poll, cancel);
  return result;
}
NetReply ModemTransport::requestOnce(const VoiceConfig& config, const String& path, const String& id,
                                     const String& metadata, bool poll, std::atomic<bool>& cancel) {
  NetReply result;
  if (!MODEM_UART_READY || commandModeLost) return result;
  LOG_INF("MODEM", "Starting HTTPS %s", poll ? "poll" : "upload");
  if (!config.baseUrl.startsWith("https://") || !safeAt(config.baseUrl + path) || !safeAt(config.apiKey) ||
      !safeAt(config.apn) || config.apiKey.length() > 80 || !path.startsWith("/") || path.length() > 256 ||
      id.length() != 32)
    return result;
  std::array<unsigned char, 32> digest{};
  if (!certificateDigest(config.caFile, digest)) {
    close(cancel);
    return result;
  }
  const bool reuse = MODEM_EXTERNAL_POWER && sessionReady && millis() - sessionStarted < 600000 &&
                     sessionRequests < 40 && sessionApn == config.apn && sessionBaseUrl == config.baseUrl &&
                     sessionCaFile == config.caFile && sessionCaDigest == digest;
  AtSession at(cancel);
  bool ok = true;
  // PWREN is only ever driven after an explicitly verified GPIO allocation.
  if constexpr (!MODEM_EXTERNAL_POWER && MODEM_PWREN > 0) {
    pinMode(MODEM_PWREN, OUTPUT);
    digitalWrite(MODEM_PWREN, !MODEM_OFF_HIGH);
  }
  const uint32_t sessionStart = millis();
  State state = State::Power;
  String uploadName = "mindos-" + id + ".req";
  String caName = "mindos-ca.pem";
  bool httpActive = reuse;
  sessionReady = false;
  LOG_INF("MODEM", "HTTPS setup reused=%u", reuse);
  for (unsigned step = 0; step < 12 && ok && !cancel.load() && millis() - sessionStart < 600000; ++step) {
    LOG_INF("MODEM", "HTTPS stage=%u elapsed=%u", unsigned(state), millis() - sessionStart);
    switch (state) {
      case State::Power:
        if constexpr (!MODEM_EXTERNAL_POWER) delay(1000);
        state = State::Attention;
        break;
      case State::Attention:
        if (reuse) {
          at.baudRate = sessionBaud;
          at.uart.begin(sessionBaud, SERIAL_8N1, MODEM_RX, MODEM_TX);
          ok = at.command("AT", "OK", 1500);
        } else
          ok = at.findBaud(sessionBaud) && at.preferFastBaud();
        state = State::Echo;
        break;
      case State::Echo:
        ok = at.command("ATE0");
        if (ok) {
          at.command("AT+CMEE=2");
          // The ESP can restart while this independently powered modem stays on.
          if (!reuse) at.command("AT+HTTPTERM", "OK", 5000);
        }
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
        ok = reuse || at.command("AT+CGDCONT=1,\"IP\",\"" + config.apn + "\"");
        state = State::Tls;
        break;
      case State::Tls: {
        if (reuse) {
          state = State::Http;
          break;
        }
        auto ca = Storage.open(config.caFile.c_str());
        ok = ca && ca.size() > 0 && ca.size() <= 10240;
        if (ok) {
          at.command("AT+CCERTDELE=\"" + caName + "\"", "OK", 120000);
          ok = at.uploadFile("AT+CCERTDOWN=\"" + caName + "\"," + String(ca.size()), ca);
        }
        if (ca) ca.close();
        ok = ok && at.command("AT+CSSLCFG=\"sslversion\",0,3") && at.command("AT+CSSLCFG=\"authmode\",0,1") &&
             at.command("AT+CSSLCFG=\"cacert\",0,\"" + caName + "\"") && at.command("AT+CSSLCFG=\"enableSNI\",0,1");
        state = State::Http;
        break;
      }
      case State::Http: {
        ok = reuse || at.command("AT+HTTPINIT", "OK", 120000);
        httpActive = ok;
        ok = ok && at.command("AT+HTTPPARA=\"SSLCFG\",0") &&
             at.command("AT+HTTPPARA=\"URL\",\"" + config.baseUrl + path + "\"") &&
             at.command("AT+HTTPPARA=\"CONNECTTO\",60") && at.command("AT+HTTPPARA=\"RECVTO\",60");
        state = State::Upload;
        break;
      }
      case State::Upload: {
        auto audio = poll ? HalFile{} : Storage.open(("/mindink/notes/" + id + ".wav").c_str());
        auto combined = Storage.open("/mindink/modem-upload.tmp", O_WRONLY | O_CREAT | O_TRUNC);
        const String prefix = "--MindOSBoundary\r\nContent-Disposition: form-data; name=\"metadata\"\r\n\r\n" +
                              metadata +
                              "\r\n--MindOSBoundary\r\nContent-Disposition: form-data; name=\"audio\"; "
                              "filename=\"note.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
        const String tail = "\r\n--MindOSBoundary--\r\n";
        const String url = config.baseUrl + path;
        const int slash = url.indexOf('/', 8);
        const String host = slash < 0 ? url.substring(8) : url.substring(8, slash);
        const String target = slash < 0 ? String("/") : url.substring(slash);
        const size_t bodyLength = poll ? 0 : prefix.length() + audio.size() + tail.length();
        // HTTPPOSTFILE send_header=0 sends literal CRLF headers and body (AT manual 16.2.8).
        // Avoid undocumented backslash escapes in HTTPPARA USERDATA.
        String headers = String(poll ? "GET " : "POST ") + target + " HTTP/1.1\r\nHost: " + host +
                         "\r\nUser-Agent: MindInk/1.0\r\nX-API-Key: " + config.apiKey + "\r\nIdempotency-Key: " + id +
                         "\r\nConnection: close\r\n";
        if (!poll)
          headers +=
              "Content-Type: multipart/form-data; boundary=MindOSBoundary\r\nContent-Length: " + String(bodyLength) +
              "\r\n";
        headers += "\r\n";
        ok = combined && (poll || (audio && audio.size() > 44 && audio.size() <= 1920044)) &&
             combined.print(headers) == headers.length();
        if (!poll) ok = ok && combined.print(prefix) == prefix.length();
        uint8_t buf[1024];
        const uint32_t copyStart = millis();
        while (ok && !poll && audio.available() && !cancel.load() && millis() - copyStart < 30000) {
          int n = audio.read(buf, sizeof(buf));
          ok = n > 0 && combined.write(buf, n) == size_t(n);
          delay(1);
        }
        if (!poll) ok = ok && !audio.available() && combined.print(tail) == tail.length();
        ok = ok && !cancel.load();
        if (combined) {
          combined.flush();
          combined.close();
        }
        if (audio) audio.close();
        combined = Storage.open("/mindink/modem-upload.tmp");
        if (ok && combined) {
          at.command("AT+FSCD=\"c:/\"");
          at.command("AT+FSDEL=\"" + uploadName + "\"");
          LOG_INF("MODEM", "Staging request bytes=%u", unsigned(combined.size()));
          ok = at.uploadFile("AT+CFTRANRX=\"c:/" + uploadName + "\"," + String(combined.size()), combined);
        } else
          ok = false;
        if (combined) combined.close();
        Storage.remove("/mindink/modem-upload.tmp");
        state = State::Action;
        break;
      }
      case State::Action: {
        const String command = "AT+HTTPPOSTFILE=\"" + uploadName + "\",1," + String(poll ? 0 : 1) + ",0";
        at.action = {};
        ok = at.command(command) && (at.action.method >= 0 || at.wait("ACTION", 135000));
        ok = ok && at.action.method == (poll ? 0 : 1);
        result.status = at.action.status;
        LOG_INF("MODEM", "HTTPS result status=%d bytes=%d", result.status, at.action.bytes);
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
        ok = ok && result.body.reserve(length);
        const uint32_t start = millis();
        while (ok && result.body.length() < size_t(length) && millis() - start < RESPONSE_TIMEOUT_MS &&
               !cancel.load()) {
          if (at.uart.available())
            result.body += char(at.uart.read());
          else
            delay(at.baudRate >= 460800 ? 1 : 5);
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
  LOG_INF("MODEM", "HTTPS finished ok=%u cancelled=%u command_mode=%u", unsigned(ok), unsigned(cancel.load()),
          unsigned(!commandModeLost));
  if (!commandModeLost) {
    const bool reusable = MODEM_EXTERNAL_POWER && ok && state == State::Stop && !cancel.load() && result.status > 0 &&
                          result.status < 600;
    if (reusable) {
      sessionReady = true;
      if (!reuse) {
        sessionStarted = millis();
        sessionRequests = 0;
      }
      ++sessionRequests;
      sessionBaud = at.baudRate;
      sessionApn = config.apn;
      sessionBaseUrl = config.baseUrl;
      sessionCaFile = config.caFile;
      sessionCaDigest = digest;
    } else if (httpActive)
      at.command("AT+HTTPTERM", "OK", 5000, true);
    at.command("AT+FSCD=\"c:/\"", "OK", 5000, true);
    at.command("AT+FSDEL=\"" + uploadName + "\"", "OK", 5000, true);
  }
  if constexpr (!MODEM_EXTERNAL_POWER && MODEM_PWREN > 0) digitalWrite(MODEM_PWREN, MODEM_OFF_HIGH);
  at.uart.end();
  if (!ok || state != State::Stop || cancel.load()) result = {};
  return result;
}
}  // namespace mindos

#endif
