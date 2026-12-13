#define FREEINK_DEVICE_WS397 1
#include "TransportUnderTest.cpp"
int main() {
  using namespace mindos;
  const String id = "0123456789abcdef0123456789abcdef";
  files["/mindink/ca.pem"] = "TEST CERTIFICATE";
  files["/mindink/notes/" + id + ".wav"] = std::string(8000, 'a');
  {
    std::string original(44, 'h');
    original += "aabbccdd";
    files["/slice.wav"] = original;
    RecordingSlice slice("/slice.wav", 2, 4);
    uint8_t expected[44], got[48];
    wavHeader(expected, 4);
    assert(slice && slice.size() == 48);
    assert(slice.read(got, 1) == 1);
    assert(slice.read(got + 1, 47) == 47 && !slice.available());
    assert(memcmp(got, expected, 44) == 0 && memcmp(got + 44, "bbcc", 4) == 0);
    RecordingSlice invalid("/slice.wav", 7, 4);
    assert(!invalid);
  }
  ModemTransport transport;
  VoiceConfig cfg;
  std::atomic<bool> cancel{false};
  cancellation = &cancel;
  // Recover an independently powered modem already using a different baud.
  for (unsigned rate : {460800u, 921600u, 230400u, 115200u}) {
    modemBaud = rate;
    AtSession at(cancel);
    assert(at.findBaud() && at.baudRate == rate);
  }
  modemBaud = 3686400;
  {
    ModemTransport discoveryOnly;
    auto reply = discoveryOnly.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
    assert(!reply.status && requests.empty());
  }
  modemBaud = 460800;
  auto r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(modemBaud == 460800);
  for (const auto& c : commands) assert(c.rfind("AT+IPR", 0) != 0);
  assert(requests.back().find("Prefer: respond-async") == std::string::npos);
  assert(r.status == 202 && r.body == "{\"status\":\"x\"}");
  assert(requests.size() == 1);
  const auto& request = requests.back();
  assert(request.find("\r\nX-API-Key: test-key\r\n") != std::string::npos);
  assert(request.find("\\r\\n") == std::string::npos);
  auto split = request.find("\r\n\r\n");
  auto sizeAt = request.find("Content-Length: ");
  assert(sizeAt != std::string::npos && std::stoul(request.substr(sizeAt + 16)) == request.size() - split - 4);
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && requests.size() == 2 &&
         requests.back().rfind("GET /api/v1/jobs/test HTTP/1.1\r\n", 0) == 0);
  const auto countCommand = [](const char* prefix) {
    return std::count_if(commands.begin(), commands.end(),
                         [prefix](const auto& cmd) { return cmd.rfind(prefix, 0) == 0; });
  };
  assert(countCommand("AT+HTTPINIT") == 1 && countCommand("AT+CCERTDOWN=") == 1);
  // Rewriting the CA at the same path must invalidate cached trust setup.
  files["/mindink/ca.pem"] = "REPLACED CERTIFICATE";
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && countCommand("AT+CCERTDOWN=") == 2);
  cfg.apn = "other";
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && countCommand("AT+HTTPINIT") == 3);
  cfg.baseUrl = "https://other.test";
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && countCommand("AT+HTTPINIT") == 4);
  clockMs += 600001;
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && countCommand("AT+HTTPINIT") == 5);
  failedActions = 1;
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200 && failedActions == 0 && countCommand("AT+HTTPINIT") == 6);
  failedActions = 3;
  const auto beforeFailure = requests.size();
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 0 && failedActions == 1 && requests.size() == beforeFailure + 2);
  failedActions = 0;
  r = transport.request(cfg, "/api/v1/jobs/test", id, "{}", true, cancel);
  assert(r.status == 200);
  simReady = false;
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(r.status == 0 && !commandModeLost);
  simReady = true;
  transport.close(cancel);
  const auto cancellationBaseline = requests.size();
  cancelDuringData = true;
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(r.status == 0 && remaining == 0 && !commandModeLost && requests.size() == cancellationBaseline);
  assert(commands.back().rfind("AT+FSDEL=", 0) == 0);
  cancel = false;
  cancelDuringRequest = true;
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(r.status == 0 && remaining == 0 && !commandModeLost && requests.size() == cancellationBaseline + 1);
  assert(commands.back().rfind("AT+FSDEL=", 0) == 0);
  cancel = false;
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(r.status == 202 && requests.size() == cancellationBaseline + 2);
  // At 9600 baud this size cannot finish within the staging deadline.
  AtSession slow(cancel);
  slow.baudRate = 9600;
  files["slow.wav"] = std::string(500000, 'b');
  auto slowFile = Storage.open("slow.wav");
  const auto beforeSlow = commands.size();
  assert(!slow.uploadFile("AT+CFTRANRX=\"c:/slow.req\",500000", slowFile));
  assert(commands.size() == beforeSlow && !commandModeLost && !slow.dataMode);
  lastSignal.store(CellularSignal::Four);
  omitPrompt = true;
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  assert(!r.status && commandModeLost && cellularSignal() == CellularSignal::Unavailable);
  auto count = commands.size();
  r = transport.request(cfg, "/api/v1/voice-note", id, "{}", false, cancel);
  transport.checkSignal(cancel);
  assert(!r.status && commands.size() == count);
  puts(
      "PASS: roaming POST, GET poll, literal headers, content length, cancellation drain, repeat upload, baud budget, "
      "lost-prompt "
      "quarantine");
}
