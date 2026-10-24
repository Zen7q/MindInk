#if FREEINK_DEVICE_WS397
#include "VoiceService.h"

#include <ArduinoJson.h>
#include <BatteryMonitor.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Memory.h>
#include <WiFi.h>
#include <Ws397Board.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <algorithm>
#include <array>

#include "Strings.h"
#include "TextWrap.h"
#include "Transport.h"
#include "VoiceActivities.h"
#include "VoiceQueueOrder.h"
#include "Wav.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
namespace mindos {
namespace {
String pathFor(const String& id, const char* extension) { return "/mindink/notes/" + id + extension; }
bool readJson(const String& path, JsonDocument& doc) {
  std::string data;
  if (!Storage.readFileToString("VOICE", path.c_str(), MAX_RESULT_BYTES, data)) return false;
  return !deserializeJson(doc, data);
}
bool publish(const String& path, const String& data) {
  const String tmp = path + ".tmp";
  auto file = Storage.open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!file) return false;
  bool ok = file.print(data) == data.length();
  file.flush();
  file.close();
  if (Storage.exists(path.c_str())) return false;  // Immutable records never replace a committed result.
  return ok && Storage.rename(tmp.c_str(), path.c_str());
}
bool validId(const String& id) {
  if (id.length() != 32) return false;
  for (char c : id)
    if (!isxdigit(c)) return false;
  return true;
}
}  // namespace
VoiceService& VoiceService::instance() {
  static VoiceService service;
  return service;
}
String VoiceService::activeId() {
  char id[33];
  portENTER_CRITICAL(&guard);
  memcpy(id, active, sizeof(id));
  portEXIT_CRITICAL(&guard);
  return id;
}
void VoiceService::update(const String& id, VoiceState value) {
  portENTER_CRITICAL(&guard);
  if (id == active && state.load() != VoiceState::Recording) state.store(value);
  portEXIT_CRITICAL(&guard);
  ++changed;
}
VoiceConfig VoiceService::configSnapshot() {
  if (configMutex && xSemaphoreTake(configMutex, pdMS_TO_TICKS(1000)) != pdTRUE) return VoiceConfig{};
  VoiceConfig result = config;
  if (configMutex) xSemaphoreGive(configMutex);
  return result;
}
bool VoiceService::applySettings(const VoiceConfig& value) {
  if (!configMutex) return false;
  cancelNetwork = true;
  if (xSemaphoreTake(configMutex, pdMS_TO_TICKS(1000)) != pdTRUE) return false;
  if (!value.savePublic()) {
    xSemaphoreGive(configMutex);
    return false;
  }
  config = value;
  ++configVersion;
  xSemaphoreGive(configMutex);
  return true;
}
std::vector<String> VoiceService::notes() {
  std::vector<String> result;
  auto folder = Storage.open("/mindink/notes");
  if (!folder) return result;
  std::array<std::pair<uint32_t, String>, MAX_LOCAL_NOTES> entries;
  size_t count = 0;
  for (unsigned i = 0; i < MAX_LOCAL_NOTES * 8; ++i) {
    auto file = folder.openNextFile();
    if (!file) break;
    char name[80] = {};
    file.getName(name, sizeof(name));
    String n = name;
    if (n.endsWith(".json") && n.length() == 37 && validId(n.substring(0, 32))) {
      entries[count++] = {file.modificationTime(), n.substring(0, 32)};
    }
    file.close();
    if (count == MAX_LOCAL_NOTES) break;
  }
  folder.close();
  std::sort(entries.begin(), entries.begin() + count, [](const auto& a, const auto& b) { return a.first > b.first; });
  result.reserve(count);
  for (size_t i = 0; i < count; ++i) result.push_back(entries[i].second);
  return result;
}
bool VoiceService::beginRecord() {
  startError = text::AUDIO_ERROR;
  const auto config = configSnapshot();
  if (!ws397::voicePowerSafe()) {
    startError = text::POWER_ERROR;
    return false;
  }
  if (stopping.load() || !Storage.ready() || activityManager.requiresExclusiveStorageLoop()) return false;
  if (notes().size() >= MAX_LOCAL_NOTES) {
    LOG_ERR("VOICE", "Local note capacity reached");
    return false;
  }
  const auto battery = ws397::readBattery();
  LOG_INF("VOICE", "Power: battery=%u mV USB=%d threshold=%u", battery.millivolts, battery.externalPower,
          config.minimumMv);
  if (!battery.externalPower && battery.millivolts < config.minimumMv) {
    startError = text::LOW_BATTERY;
    return false;
  }
  auto info = activityManager.getScreenshotInfo();
  char id[33];
  snprintf(id, sizeof(id), "%08lx%08lx%08lx%08lx", static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random()));
  JsonDocument meta;
  meta["device_id"] = String(ESP.getEfuseMac(), HEX);
  meta["firmware_version"] = VERSION;
  meta["language_hint"] = config.language;
  struct tm time = {};
  char timestamp[40] = {};
  if (halClock.localTime(time)) strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S%z", &time);
  meta["timestamp"] = timestamp;
  if (info.readerType != ScreenshotInfo::ReaderType::None) {
    auto book = meta["reading_context"].to<JsonObject>();
    const auto title = activityManager.voiceBookTitle();
    book["title"] = String(title.c_str()).substring(0, utf8PrefixBytes(title.c_str(), 200));
    const auto author = activityManager.voiceBookAuthor();
    book["author"] = String(author.c_str()).substring(0, utf8PrefixBytes(author.c_str(), 160));
    book["chapter"] = String(info.spineIndex + 1);
    book["page"] = info.currentPage;
    book["progress"] = info.progressPercent;
  }
  String serialized;
  serializeJson(meta, serialized);
  if (!publish(pathFor(id, ".json"), serialized)) return false;
  // I2C codec work cannot interleave a renderer battery/RTC transaction.
  {
    RenderLock lock;
    if (!audio.begin(config.gain, config.adcVolume)) {
      LOG_ERR("VOICE", "Audio initialization failed");
      Storage.remove(pathFor(id, ".json").c_str());
      return false;
    }
  }
  portENTER_CRITICAL(&guard);
  memcpy(active, id, sizeof(active));
  state = VoiceState::Recording;
  portEXIT_CRITICAL(&guard);
  stopCapture = false;
  captureFinished = false;
  cancelNetwork = true;
  if (xTaskCreate(captureEntry, "MindOSCapture", 8192, this, 2, &captureTask) != pdPASS) {
    RenderLock lock;
    audio.end();
    state = VoiceState::Failed;
    Storage.remove(pathFor(id, ".json").c_str());
    return false;
  }
  ++changed;
  return true;
}
void VoiceService::captureEntry(void* self) {
  static_cast<VoiceService*>(self)->capture();
  vTaskDelete(nullptr);
}
void VoiceService::capture() {
  const auto config = configSnapshot();
  const String id = activeId();
  auto file = Storage.open(pathFor(id, ".wav").c_str(), O_WRONLY | O_CREAT | O_EXCL);
  uint8_t header[44], data[4096];
  uint32_t bytes = 0;
  unsigned emptyReads = 0;
  wavHeader(header, 0);
  bool ok = file && file.write(header, sizeof(header)) == sizeof(header);
  const uint32_t start = millis();
  const uint32_t seconds = std::min(config.recordSeconds, MAX_RECORD_SECONDS);
  const uint32_t maximumBytes = seconds * SAMPLE_RATE * 2;
  while (ok && bytes < maximumBytes && !stopCapture.load() && !stopping.load() && millis() - start < seconds * 1000) {
    const int n = audio.read(data, std::min(sizeof(data), size_t(maximumBytes - bytes)));
    if (audio.droppedFrames()) {
      ok = false;
      break;
    }
    if (!n) {
      if (++emptyReads > 10) ok = false;
      continue;
    }
    emptyReads = 0;
    ok = file.write(data, n) == size_t(n);
    bytes += n;
    if (bytes % 8192 < 4096) {
      wavHeader(header, bytes);
      ok = ok && file.seek(0) && file.write(header, sizeof(header)) == sizeof(header);
      ok = ok && file.seek(bytes + 44);
      file.flush();
    }
    delay(1);
  }
  state = VoiceState::Finalizing;
  wavHeader(header, bytes);
  ok = ok && file.seek(0) && file.write(header, sizeof(header)) == sizeof(header);
  file.flush();
  file.close();
  if (bytes < SAMPLE_RATE * 2 * MIN_RECORD_MS / 1000) {
    Storage.remove(pathFor(id, ".wav").c_str());
    Storage.remove(pathFor(id, ".json").c_str());
    state = VoiceState::Discarded;
  } else {
    state = ok ? VoiceState::Queued : VoiceState::Failed;
    if (!ok) publish(pathFor(id, ".failed"), "Audio/SD error; retained for inspection");
  }
  nextRetry = 0;
  LOG_INF("VOICE", "Capture bytes=%u ok=%d stack_free=%u", bytes, ok, uxTaskGetStackHighWaterMark(nullptr));
  captureFinished = true;
  ++changed;
}
void VoiceService::networkEntry(void* self) {
  static_cast<VoiceService*>(self)->network();
  vTaskDelete(nullptr);
}
void VoiceService::network() {
  WifiTransport wifi;
  ModemTransport modem;
  auto config = configSnapshot();
  uint32_t configRead = configVersion.load();
  char lastAttempt[33] = {};
  while (!stopping.load()) {
    if (configRead != configVersion.load()) {
      config = configSnapshot();
      configRead = configVersion.load();
    }
    const unsigned action = requestedAction.exchange(0);
    if (action) {
      char localId[33];
      portENTER_CRITICAL(&guard);
      memcpy(localId, actionId, 33);
      portEXIT_CRITICAL(&guard);
      const String id = localId;
      if (action == 1) {
        for (const char* ext : {".wav", ".accepted", ".result", ".failed", ".json"})
          Storage.remove(pathFor(id, ext).c_str());
      }
      if (action == 2) {
        Storage.remove(pathFor(id, ".failed").c_str());
        Storage.remove(pathFor(id, ".accepted").c_str());
        nextRetry = 0;
      }
      ++changed;
    }
    if (state.load() == VoiceState::Recording || state.load() == VoiceState::Finalizing ||
        int32_t(millis() - nextRetry.load()) < 0 || config.baseUrl.isEmpty() || WiFi.getMode() != WIFI_MODE_NULL) {
      delay(100);
      continue;
    }
    cancelNetwork = false;
    auto entries = notes();
    bool attempted = false;
    const size_t start = nextVoiceQueueStart(entries, lastAttempt);
    for (size_t offset = 0; offset < entries.size(); ++offset) {
      const auto& id = entries[(start + offset) % entries.size()];
      if (cancelNetwork.load() || stopping.load()) break;
      if (Storage.exists(pathFor(id, ".result").c_str()) || Storage.exists(pathFor(id, ".failed").c_str())) continue;
      std::string metadataBytes;
      if (!Storage.readFileToString("VOICE", pathFor(id, ".json").c_str(), 4096, metadataBytes)) continue;
      const String metadata = metadataBytes.c_str();
      JsonDocument accepted;
      bool polling = readJson(pathFor(id, ".accepted"), accepted);
      if (!polling && !Storage.exists(pathFor(id, ".wav").c_str())) continue;
      // Recover an interrupted WAV from its committed file length before uploading it.
      if (!polling) {
        auto file = Storage.open(pathFor(id, ".wav").c_str(), O_RDWR);
        if (!file || file.size() <= 44) continue;
        uint8_t header[44];
        wavHeader(header, (file.size() - 44) & ~1u);
        file.seek(0);
        file.write(header, 44);
        file.flush();
        file.close();
      }
      const String job = accepted["job_id"] | "";
      const String path = polling ? "/api/v1/jobs/" + job : "/api/v1/voice-note";
      if (!radio.acquireBackground()) break;
      attempted = true;
      snprintf(lastAttempt, sizeof(lastAttempt), "%s", id.c_str());
      networkBusy = true;
      BackendTransport* primary =
          config.transport == TransportKind::Modem ? static_cast<BackendTransport*>(&modem) : &wifi;
      BackendTransport* alternate =
          config.transport == TransportKind::Modem ? static_cast<BackendTransport*>(&wifi) : &modem;
      auto result = primary->request(config, path, id, metadata, polling, cancelNetwork);
      if (result.status <= 0 && !cancelNetwork.load())
        result = alternate->request(config, path, id, metadata, polling, cancelNetwork);
      networkBusy = false;
      radio.releaseBackground();
      if (cancelNetwork.load()) break;
      JsonDocument response;
      bool parsed = !deserializeJson(response, result.body);
      const String status = response["status"] | "";
      if (result.status == 202 && parsed && validId(response["job_id"] | "")) {
        if (publish(pathFor(id, ".accepted"), result.body)) update(id, VoiceState::Accepted);
        failures = 0;
        nextRetry = millis() + 5000;
      } else if (result.status == 200 && parsed && (status == "done" || status == "saved" || status == "answered")) {
        String body = result.body;
        if (status == "done") {
          body = "";
          serializeJson(response["result"], body);
        }
        if (publish(pathFor(id, ".result"), body)) {
          Storage.remove(pathFor(id, ".wav").c_str());
          update(id, VoiceState::Done);
          LOG_INF("VOICE", "Backend result saved on SD");
        }
        failures = 0;
        nextRetry = millis() + 1000;
      } else if (result.status == 200 && parsed && status == "pending") {
        nextRetry = millis() + 10000;
        update(id, VoiceState::Accepted);
        if (!response["error"].isNull())
          LOG_ERR("VOICE", "Backend processing deferred; attempt=%u", response["attempts"].as<unsigned>());
      } else if ((result.status == 200 && status == "failed") ||
                 (result.status >= 400 && result.status < 500 && result.status != 408 && result.status != 429)) {
        publish(pathFor(id, ".failed"), "Server rejected; check API key or retry.");
        update(id, VoiceState::Failed);
      } else {
        ++failures;
        nextRetry = millis() + std::min(600u, 5u << std::min(failures, 6u)) * 1000;
        update(id, VoiceState::Queued);
      }
      break;
    }
    if (!attempted) nextRetry = millis() + 30000;
    delay(100);
  }
  networkBusy = false;
  networkStopped = true;
}
void VoiceService::tick(GfxRenderer& renderer, MappedInputManager& input) {
  if (initialized && !stopping.load() && networkStopped.load() && configMutex) {
    networkStopped = false;
    if (xTaskCreate(networkEntry, "MindOSNetwork", 16384, this, 1, &networkTask) != pdPASS) networkStopped = true;
  }
  if (!initialized) {
    if (!Storage.ready()) return;
    initialized = true;
    configMutex = xSemaphoreCreateMutex();
    if (!configMutex) {
      LOG_ERR("VOICE", "Configuration mutex allocation failed");
      return;
    }
    Storage.ensureDirectoryExists("/mindink/notes");
    config.load();
    LOG_INF("VOICE", "SD config: server=%u key=%u wifi=%u transport=%u", unsigned(!config.baseUrl.isEmpty()),
            unsigned(!config.apiKey.isEmpty()), unsigned(!config.ssid.isEmpty()), unsigned(config.transport));
    networkStopped = false;
    if (xTaskCreate(networkEntry, "MindOSNetwork", 16384, this, 1, &networkTask) != pdPASS) {
      networkStopped = true;
      LOG_ERR("VOICE", "Network worker allocation failed");
    }
  }
  const uint8_t edges = ws397::takeVoiceKeyEdges();
  if (edges & 2) held = true;
  if (edges & 1) {
    held = false;
    consumedHold = false;
    stopCapture = true;
  }
  if (captureFinished.exchange(false)) {
    {
      RenderLock lock;
      audio.end();
    }
    captureTask = nullptr;
    consumedHold = held;
  }
  if (held && !consumedHold && !captureTask) {
    consumedHold = true;
    if (beginRecord()) {
      if (!overlayActive) {
        auto screen = makeUniqueNoThrow<VoiceActivity>(renderer, input, activeId(), true);
        if (screen)
          activityManager.pushActivity(std::move(screen));
        else
          stopCapture = true;
      }
    } else {
      portENTER_CRITICAL(&guard);
      active[0] = 0;
      state = VoiceState::Failed;
      portEXIT_CRITICAL(&guard);
      ++changed;
      if (!overlayActive) {
        auto screen = makeUniqueNoThrow<VoiceActivity>(renderer, input, String(), true);
        if (screen) activityManager.pushActivity(std::move(screen));
      }
    }
  }
  if (revision != changed.load()) {
    revision = changed.load();
    activityManager.requestUpdate();
  }
}
bool VoiceService::beforeScreenChange(bool backgroundAllowed, bool exclusiveStorage) {
  if (backgroundAllowed) {
    stopping = false;
    radio.allowBackground();
    return true;
  }
  cancelNetwork = true;
  if (exclusiveStorage) {
    stopping = true;
    stopCapture = true;
    if ((captureTask && !captureFinished.load()) || !networkStopped.load()) return false;
    if (captureTask) {
      RenderLock lock;
      audio.end();
      captureTask = nullptr;
      captureFinished = false;
    }
  }
  return radio.requestForeground();
}
bool VoiceService::prepareForSleep() {
  stopping = true;
  stopCapture = true;
  cancelNetwork = true;
  const uint32_t start = millis();
  while ((captureTask && !captureFinished.load()) || !networkStopped.load()) {
    if (millis() - start > 18000) {
      stopping = false;
      LOG_ERR("VOICE", "Sleep deferred: workers still active");
      return false;
    }
    delay(10);
  }
  if (captureTask) {
    RenderLock lock;
    audio.end();
    captureTask = nullptr;
  }
  return true;
}
String VoiceService::content(const String& id) {
  if (id.isEmpty()) return startError ? startError : text::AUDIO_ERROR;
  if (id == activeId()) {
    switch (state.load()) {
      case VoiceState::Recording:
        return text::RECORDING;
      case VoiceState::Finalizing:
        return text::PROCESSING;
      case VoiceState::Discarded:
        return text::DISCARDED;
      case VoiceState::Idle:
        break;
      case VoiceState::Queued:
        break;
      case VoiceState::Accepted:
        break;
      case VoiceState::Done:
        break;
      case VoiceState::Failed:
        break;
    }
  }
  JsonDocument doc;
  if (readJson(pathFor(id, ".result"), doc)) {
    String out = doc["transcript"] | "";
    out += "\n\n";
    out += doc["saved_path"] | "";
    String answer = doc["answer"] | "";
    if (answer.length()) out += "\n\n" + answer;
    for (JsonObject source : doc["sources"].as<JsonArray>()) {
      out += "\n";
      out += source["path"] | "";
    }
    return out;
  }
  if (Storage.exists(pathFor(id, ".failed").c_str())) return text::FAILED_ACTIONS;
  if (Storage.exists(pathFor(id, ".accepted").c_str())) return text::ACCEPTED;
  return text::OFFLINE;
}
String VoiceService::summary(const String& id) {
  JsonDocument metadata, result;
  String out;
  if (readJson(pathFor(id, ".json"), metadata)) out = metadata["timestamp"] | "";
  if (out.length() > 19) out = out.substring(0, 19);
  out.replace("T", " ");
  out += " · ";
  if (readJson(pathFor(id, ".result"), result)) {
    out += (String(result["type"] | "note") == "question" ? text::ANSWERED : text::SENT);
    out += " · ";
    out += result["transcript"] | "";
  } else if (Storage.exists(pathFor(id, ".failed").c_str()))
    out += text::FAILED;
  else if (Storage.exists(pathFor(id, ".accepted").c_str()))
    out += text::ACCEPTED;
  else
    out += text::OFFLINE;
  return out;
}
bool VoiceService::remove(const String& id) {
  if (!validId(id) || requestedAction.load() || captureTask) return false;
  portENTER_CRITICAL(&guard);
  memcpy(actionId, id.c_str(), 33);
  portEXIT_CRITICAL(&guard);
  requestedAction = 1;
  return true;
}
void VoiceService::retry(const String& id) {
  if (!validId(id) || requestedAction.load() || captureTask) return;
  portENTER_CRITICAL(&guard);
  memcpy(actionId, id.c_str(), 33);
  portEXIT_CRITICAL(&guard);
  requestedAction = 2;
}
}  // namespace mindos

#endif
