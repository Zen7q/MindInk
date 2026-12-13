#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
class String : public std::string {
 public:
  using std::string::string;
  String() = default;
  String(const std::string& s) : std::string(s) {}
  String(int n) : std::string(std::to_string(n)) {}
  String(unsigned n) : std::string(std::to_string(n)) {}
  String(unsigned long n) : std::string(std::to_string(n)) {}
  bool startsWith(const char* s) const { return rfind(s, 0) == 0; }
  bool isEmpty() const { return empty(); }
  int indexOf(char c, int start = 0) const {
    auto p = find(c, start);
    return p == npos ? -1 : int(p);
  }
  String substring(int a) const { return substr(a); }
  String substring(int a, int b) const { return substr(a, b - a); }
  bool reserve(size_t n) {
    std::string::reserve(n);
    return true;
  }
};
inline uint32_t clockMs = 0;
inline uint32_t millis() { return clockMs; }
inline void delay(unsigned n) { clockMs += n; }
inline constexpr int SERIAL_8N1 = 0, OUTPUT = 1;
inline void pinMode(int, int) { assert(false); }
inline void digitalWrite(int, int) { assert(false); }
inline std::map<std::string, std::string> files;
struct HalFile {
  std::string path;
  size_t pos = 0;
  bool valid = false;
  HalFile() = default;
  HalFile(std::string p, bool v) : path(std::move(p)), valid(v) {}
  explicit operator bool() const { return valid; }
  size_t size() { return valid ? files[path].size() : 0; }
  bool seek(size_t offset) {
    if (!valid || offset > size()) return false;
    pos = offset;
    return true;
  }
  int available() const { return valid && pos < files[path].size(); }
  int read(void* b, size_t n) {
    if (!valid) return -1;
    n = std::min(n, size() - pos);
    memcpy(b, files[path].data() + pos, n);
    pos += n;
    return int(n);
  }
  size_t write(const void* b, size_t n) {
    if (!valid) return 0;
    files[path].append((const char*)b, n);
    return n;
  }
  size_t print(const String& s) { return write(s.data(), s.size()); }
  void flush() { assert(!path.empty()); }
  void close() {
    assert(!path.empty());
    valid = false;
  }
};
constexpr int O_WRONLY = 1, O_CREAT = 2, O_TRUNC = 4;
struct FakeStorage {
  HalFile open(const char* p, int flags = 0) {
    if (flags) {
      files[p].clear();
      return {p, true};
    }
    return {p, files.count(p) > 0};
  }
  void remove(const char* p) { files.erase(p); }
};
inline FakeStorage Storage;
inline std::atomic<bool>* cancellation = nullptr;
inline bool cancelDuringData = false, cancelDuringRequest = false, omitPrompt = false;
inline unsigned failedActions = 0;
inline unsigned modemBaud = 115200;
inline bool rejectFastBaud = false, failFastHandshake = false;
inline bool simReady = true;
inline size_t remaining = 0;
inline std::string incoming, command, payload;
inline std::vector<std::string> commands, requests;
inline void respond(const std::string& s) { incoming += s; }
struct HardwareSerial {
  explicit HardwareSerial(int) {}
  unsigned hostBaud = 115200;
  void begin(unsigned baud, int, int, int) { hostBaud = baud; }
  void end() {}
  int available() { return !incoming.empty(); }
  int read() {
    assert(!incoming.empty());
    int c = (unsigned char)incoming.front();
    incoming.erase(0, 1);
    return c;
  }
  void print(const String& s) {
    command += s;
    if (command.size() < 2 || command.substr(command.size() - 2) != "\r\n") return;
    std::string c = command.substr(0, command.size() - 2);
    command.clear();
    commands.push_back(c);
    if (hostBaud != modemBaud) return;
    if (c == "AT" && hostBaud == 921600 && failFastHandshake) return;
    if (c == "AT+IPR=921600" && rejectFastBaud) {
      respond("\r\nERROR\r\n");
      return;
    }
    if (c.rfind("AT+IPR=", 0) == 0) {
      respond("\r\nOK\r\n");
      modemBaud = std::stoul(c.substr(7));
      return;
    }
    if (c == "AT+CPIN?")
      respond(simReady ? "\r\n+CPIN: READY\r\nOK\r\n" : "\r\n+CPIN: SIM PIN\r\nOK\r\n");
    else if (c == "AT+CEREG?")
      respond("\r\n+CEREG: 0,5\r\nOK\r\n");
    else if (c.rfind("AT+CCERTDOWN=", 0) == 0 || c.rfind("AT+CFTRANRX=", 0) == 0) {
      remaining = std::stoul(c.substr(c.rfind(',') + 1));
      payload.clear();
      if (!omitPrompt) respond("\r\n>");
    } else if (c.rfind("AT+HTTPPOSTFILE=", 0) == 0 && failedActions) {
      --failedActions;
      respond("\r\nERROR\r\n");
    } else if (c.rfind("AT+HTTPPOSTFILE=", 0) == 0)
      respond("\r\nOK\r\n+HTTPPOSTFILE: " +
              std::string(c.find(",1,0,0") != std::string::npos ? "0,200,14" : "1,202,14") + "\r\n");
    else if (c.rfind("AT+HTTPREAD=", 0) == 0)
      respond("\r\nOK\r\n+HTTPREAD: 14\r\n{\"status\":\"x\"}\r\n+HTTPREAD: 0\r\n");
    else
      respond("\r\nOK\r\n");
  }
  size_t write(const uint8_t* b, size_t n) {
    assert(remaining >= n);
    payload.append((const char*)b, n);
    remaining -= n;
    if (cancelDuringData || (cancelDuringRequest && commands.back().rfind("AT+CFTRANRX=", 0) == 0)) {
      cancellation->store(true);
      cancelDuringData = false;
      cancelDuringRequest = false;
    }
    if (!remaining) {
      if (payload.rfind("POST ", 0) == 0 || payload.rfind("GET ", 0) == 0) requests.push_back(payload);
      respond("\r\nOK\r\n");
    }
    return n;
  }
};
namespace mindos {
inline constexpr bool MODEM_UART_READY = true, MODEM_EXTERNAL_POWER = true, MODEM_OFF_HIGH = false;
inline constexpr int MODEM_RX = 43, MODEM_TX = 44, MODEM_PWREN = -1;
inline constexpr unsigned RESPONSE_TIMEOUT_MS = 15000, MAX_RESULT_BYTES = 16384;
struct VoiceConfig {
  String baseUrl = "https://example.test", apiKey = "test-key", apn = "internet", caFile = "/mindink/ca.pem";
  uint32_t uploadOffset = 0, uploadBytes = 0;
};
struct NetReply {
  int status = 0;
  String body;
};
class ModemTransport {
  uint32_t lastSignalCheck = 0;
  bool signalChecked = false;
  bool sessionReady = false;
  uint32_t sessionStarted = 0;
  unsigned sessionBaud = 115200, sessionRequests = 0;
  String sessionApn, sessionBaseUrl, sessionCaFile;
  std::array<unsigned char, 32> sessionCaDigest{};
  NetReply requestOnce(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&);

 public:
  void close(std::atomic<bool>&);
  bool signalCheckDue(uint32_t) const;
  void checkSignal(std::atomic<bool>&);
  NetReply request(const VoiceConfig&, const String&, const String&, const String&, bool, std::atomic<bool>&);
};
}  // namespace mindos
