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

#include "../modem/CellularSignal.h"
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
  std::array<std::pair<VoiceNoteOrder, String>, MAX_LOCAL_NOTES> entries;
  JsonDocument metadata;
  size_t count = 0;
  for (unsigned i = 0; i < MAX_LOCAL_NOTES * 8; ++i) {
    auto file = folder.openNextFile();
    if (!file) break;
    char name[80] = {};
    file.getName(name, sizeof(name));
    String n = name;
    if (n.endsWith(".json") && n.length() == 37 && validId(n.substring(0, 32))) {
      const String id = n.substring(0, 32);
      const uint32_t modified = file.modificationTime();
      if (!readJson(pathFor(id, ".json"), metadata)) metadata.clear();
      const uint32_t sequence = metadata["record_order"] | 0u;
      uint64_t recordedTime = 0;
      if (!sequence) {
        JsonDocument saved;
        if (readJson(pathFor(id, ".result"), saved)) recordedTime = voiceNoteTimeKey(saved["recorded_at"] | "");
        if (!recordedTime) recordedTime = voiceNoteTimeKey(metadata["timestamp"] | "");
      }
      entries[count++] = {VoiceNoteOrder{sequence, modified, recordedTime}, id};
    }
    file.close();
    if (count == MAX_LOCAL_NOTES) break;
  }
  folder.close();
  std::sort(entries.begin(), entries.begin() + count,
            [](const auto& a, const auto& b) { return a.first.newerThan(b.first); });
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
  uint32_t recordOrder = 0;
  {
    const auto existing = notes();
    if (existing.size() >= MAX_LOCAL_NOTES) {
      LOG_ERR("VOICE", "Local note capacity reached");
      return false;
    }
    JsonDocument metadata;
    for (const auto& id : existing) {
      if (readJson(pathFor(id, ".json"), metadata))
        recordOrder = std::max<uint32_t>(recordOrder, metadata["record_order"] | 0u);
    }
  }
  if (recordOrder == UINT32_MAX) return false;
  const auto battery = ws397::readBattery();
  LOG_INF("VOICE", "Power: battery=%u mV USB=%d threshold=%u", battery.millivolts, battery.externalPower,
          config.minimumMv);
  if (!battery.externalPower && battery.millivolts < config.minimumMv) {
    startError = text::LOW_BATTERY;
    return false;
  }
  VoiceBook reading;
  {
    RenderLock lock;
    reading = activityManager.voiceBookSnapshot();
  }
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
  meta["record_order"] = recordOrder + 1;
  if (!reading.path.empty()) {
    auto book = meta["reading_context"].to<JsonObject>();
    book["title"] = String(reading.title.c_str()).substring(0, utf8PrefixBytes(reading.title.c_str(), 200));
    book["author"] = String(reading.author.c_str()).substring(0, utf8PrefixBytes(reading.author.c_str(), 160));
    book["chapter"] = String(reading.position.spineIndex + 1);
    book["page"] = reading.page;
    auto local = meta["local_book"].to<JsonObject>();
    local["path"] = reading.path;
    local["cover"] = reading.cover;
    local["spine"] = reading.position.spineIndex;
    local["page"] = reading.position.pageNumber;
    if (reading.position.hasVisibleTextOffset) local["offset"] = reading.position.visibleTextOffset;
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
  // RIFF/FAT32 size, not elapsed time, bounds an untimed recording.
  const uint32_t maximumBytes = seconds ? seconds * SAMPLE_RATE * 2 : 0xffffffc0u;
  while (ok && bytes < maximumBytes && !stopCapture.load() && !stopping.load() &&
         (!seconds || millis() - start < seconds * 1000)) {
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
  if (file) {
    ok = ok && file.seek(0) && file.write(header, sizeof(header)) == sizeof(header);
    file.flush();
    file.close();
  } else
    ok = false;
  if (bytes < SAMPLE_RATE * 2 * MIN_RECORD_MS / 1000) {
    Storage.remove(pathFor(id, ".wav").c_str());
    Storage.remove(pathFor(id, ".json").c_str());
    state = VoiceState::Discarded;
  } else {
    state = ok ? VoiceState::Queued : VoiceState::Failed;
    if (!ok) publish(pathFor(id, ".failed"), "Audio/SD error; retained for inspection");
  }
  nextRetry = 0;
  LOG_INF("VOICE", "Capture bytes=%u ok=%d mic_gain=%u adc_volume=%u stack_free=%u", bytes, ok, config.gain,
          config.adcVolume, uxTaskGetStackHighWaterMark(nullptr));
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
  const auto checkModemIfIdle = [&]() {
    if (!modem.signalCheckDue(millis()) || stopping.load() || state.load() == VoiceState::Recording ||
        state.load() == VoiceState::Finalizing)
      return;
    cancelNetwork = false;
    if (!radio.acquireBackground()) return;
    if (!stopping.load() && state.load() != VoiceState::Recording && state.load() != VoiceState::Finalizing)
      modem.checkSignal(cancelNetwork);
    radio.releaseBackground();
  };
  const auto closeModemIfOwned = [&]() {
    if (!radio.acquireBackground()) return;
    modem.close(cancelNetwork);
    radio.releaseBackground();
  };
  while (!stopping.load()) {
    if (configRead != configVersion.load()) {
      closeModemIfOwned();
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
        for (const char* ext :
             {".wav", ".accepted", ".result", ".failed", ".json", ".body", ".body.part", ".result.new"})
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
      checkModemIfIdle();
      delay(100);
      continue;
    }
    cancelNetwork = false;
    auto entries = notes();
    bool attempted = false;
    size_t start = nextVoiceQueueStart(entries, lastAttempt);
    // A live recording waits for its own reply before background cache upgrades.
    const String foreground = activeId();
    if (!foreground.isEmpty() && !Storage.exists(pathFor(foreground, ".result").c_str()) &&
        !Storage.exists(pathFor(foreground, ".failed").c_str())) {
      for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i] == foreground) {
          start = i;
          break;
        }
    }
    for (size_t offset = 0; offset < entries.size(); ++offset) {
      const auto& id = entries[(start + offset) % entries.size()];
      if (cancelNetwork.load() || stopping.load()) break;
      if (Storage.exists(pathFor(id, ".failed").c_str())) continue;
      JsonDocument cached;
      const bool completed = Storage.exists(pathFor(id, ".result").c_str());
      if (completed) {
        if (!readJson(pathFor(id, ".result"), cached)) continue;
        auto text = Storage.open(pathFor(id, ".body").c_str());
        if ((cached["display_version"] | 0) >= 3 && cached["recorded_at"].is<const char*>() && text &&
            text.size() == (cached["body_bytes"] | 0u))
          continue;
      }
      std::string metadataBytes;
      if (!Storage.readFileToString("VOICE", pathFor(id, ".json").c_str(), 4096, metadataBytes)) continue;
      JsonDocument wireMetadata;
      if (deserializeJson(wireMetadata, metadataBytes)) continue;
      wireMetadata.remove("record_order");
      wireMetadata.remove("local_book");  // Device paths never leave the card.
      String metadata;
      serializeJson(wireMetadata, metadata);
      JsonDocument accepted;
      bool polling = completed || readJson(pathFor(id, ".accepted"), accepted);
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
      const String job = completed ? String(cached["job_id"] | "") : String(accepted["job_id"] | "");
      if (polling && !validId(job)) continue;
      const String path =
          polling ? "/api/v1/jobs/" + job + "?display=1&inline=1" : "/api/v1/voice-note?display=1&inline=1";
      if (!radio.acquireBackground()) break;
      attempted = true;
      snprintf(lastAttempt, sizeof(lastAttempt), "%s", id.c_str());
      networkBusy = true;
      BackendTransport* primary =
          config.transport == TransportKind::Modem ? static_cast<BackendTransport*>(&modem) : &wifi;
      BackendTransport* alternate =
          config.transport == TransportKind::Modem ? static_cast<BackendTransport*>(&wifi) : &modem;
      BackendTransport* used = primary;
      const auto request = [&](const String& target, bool get) {
        auto reply = used->request(config, target, id, metadata, get, cancelNetwork);
        if (config.transport == TransportKind::Auto && reply.status <= 0 && !cancelNetwork.load()) {
          used = used == primary ? alternate : primary;
          reply = used->request(config, target, id, metadata, get, cancelNetwork);
        }
        return reply;
      };
      NetReply result;
      uint32_t recordingBytes = 0;
      if (!polling) {
        auto audio = Storage.open(pathFor(id, ".wav").c_str());
        if (audio && audio.size() > 44) recordingBytes = audio.size() - 44;
      }
      constexpr uint32_t PART_BYTES = 60 * SAMPLE_RATE * 2;
      if (!polling && recordingBytes > PART_BYTES) {
        const uint32_t count = 1 + (recordingBytes - 1) / PART_BYTES;
        for (uint32_t part = 0; part < count && !cancelNetwork.load();) {
          config.uploadOffset = part * PART_BYTES;
          config.uploadBytes = std::min(PART_BYTES, recordingBytes - config.uploadOffset);
          result = request("/api/v1/recordings/" + id + "/parts/" + String(part) + "?bytes=" + String(recordingBytes) +
                               "&display=1&inline=1",
                           false);
          if (part == count - 1) break;
          JsonDocument ack;
          if (result.status != 200 || deserializeJson(ack, result.body) || String(ack["status"] | "") != "part") break;
          const uint32_t next = ack["next_part"] | 0u;
          if (next <= part || next >= count) {
            result = {};
            break;
          }
          part = next;
        }
        config.uploadOffset = config.uploadBytes = 0;
      } else
        result = request(path, polling);
      if (cancelNetwork.load()) {
        networkBusy = false;
        radio.releaseBackground();
        break;
      }
      JsonDocument response;
      bool parsed = !deserializeJson(response, result.body);
      const String status = response["status"] | "";
      if (result.status == 202 && parsed && validId(response["job_id"] | "")) {
        if (publish(pathFor(id, ".accepted"), result.body)) update(id, VoiceState::Accepted);
        failures = 0;
        nextRetry = millis() + 5000;
      } else if (result.status == 200 && parsed && (status == "done" || status == "saved" || status == "answered")) {
        JsonObject detail = status == "done" ? response["result"].as<JsonObject>() : response.as<JsonObject>();
        bool bodyReady = (detail["display_version"] | 0) >= 3 && detail["body_chars"].is<unsigned>() &&
                         detail["body_bytes"].is<unsigned>();
        const unsigned characters = detail["body_chars"] | 0u;
        const unsigned expectedBytes = detail["body_bytes"] | 0u;
        const String remoteJob = detail["job_id"] | "";
        bodyReady = bodyReady && validId(remoteJob) && characters <= MAX_NOTE_BODY_CHARS &&
                    expectedBytes <= MAX_NOTE_BODY_BYTES && expectedBytes >= characters &&
                    expectedBytes <= characters * 4;
        auto text =
            bodyReady ? Storage.open(pathFor(id, ".body.part").c_str(), O_WRONLY | O_CREAT | O_TRUNC) : HalFile{};
        bodyReady = bodyReady && bool(text);
        unsigned position = 0, written = 0;
        const uint32_t started = millis();
        if (bodyReady && detail["body_inline"].is<const char*>()) {
          const char* value = detail["body_inline"].as<const char*>();
          const size_t count = strlen(value);
          bodyReady = count == expectedBytes && text.write(reinterpret_cast<const uint8_t*>(value), count) == count;
          if (bodyReady) {
            position = characters;
            written = count;
          }
        }
        detail.remove("body_inline");  // Full text belongs in .body, not the result metadata cache.
        JsonDocument part;
        for (unsigned chunk = 0;
             bodyReady && position < characters && chunk < 32 && !cancelNetwork.load() && millis() - started < 600000;
             ++chunk) {
          const String target = "/api/v1/jobs/" + remoteJob + "/body?offset=" + String(position);
          auto piece = request(target, true);
          if (piece.status == 429) {
            // The backend advertises a 60-second rate-limit window.
            const uint32_t waitStart = millis();
            while (millis() - waitStart < 60000 && !cancelNetwork.load()) delay(25);
            if (!cancelNetwork.load()) piece = request(target, true);
          }
          bodyReady = piece.status == 200 && !deserializeJson(part, piece.body);
          const char* value = part["text"] | "";
          const unsigned next = part["next_offset"] | 0u;
          const size_t count = strlen(value);
          bodyReady = bodyReady && part["text"].is<const char*>() && part["next_offset"].is<unsigned>() &&
                      next > position && next - position <= 2048 && next <= characters && count > 0 &&
                      written + count <= expectedBytes;
          if (bodyReady) {
            bodyReady = text.write(reinterpret_cast<const uint8_t*>(value), count) == count;
            written += count;
            position = next;
          }
        }
        bodyReady = bodyReady && !cancelNetwork.load() && position == characters && written == expectedBytes;
        if (text) {
          text.flush();
          text.close();
        }
        if (bodyReady) bodyReady = Storage.replaceFile(pathFor(id, ".body.part").c_str(), pathFor(id, ".body").c_str());
        String body;
        serializeJson(detail, body);
        bool committed = false;
        if (bodyReady && completed) {
          const String temp = pathFor(id, ".result.new");
          auto file = Storage.open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
          if (file) {
            const bool written = file.print(body) == body.length();
            file.flush();
            file.close();
            committed = written && Storage.replaceFile(temp.c_str(), pathFor(id, ".result").c_str());
          }
        } else if (bodyReady)
          committed = publish(pathFor(id, ".result"), body);
        if (committed) {
          Storage.remove(pathFor(id, ".wav").c_str());
          update(id, VoiceState::Done);
          LOG_INF("VOICE", "Backend result saved on SD");
        }
        failures = 0;
        nextRetry = cancelNetwork.load() ? 0 : millis() + (committed ? 1000 : 15000);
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
      networkBusy = false;
      radio.releaseBackground();
      if (cancelNetwork.load()) break;
      break;
    }
    if (!attempted) {
      closeModemIfOwned();
      nextRetry = millis() + 30000;
      checkModemIfIdle();
    }
    delay(100);
  }
  closeModemIfOwned();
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
  // The network task publishes one atomic snapshot, never draws the screen.
  static auto displayedSignal = CellularSignal::Unavailable;
  const auto signal = cellularSignal();
  const bool refreshSignal = displayedSignal != signal && activityManager.isForegroundHomeShown();
  displayedSignal = signal;
  if (revision != changed.load() || refreshSignal) {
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
VoiceState VoiceService::noteState(const String& id) {
  if (id.isEmpty()) return VoiceState::Failed;
  if (id == activeId()) {
    const auto current = state.load();
    if (current == VoiceState::Recording || current == VoiceState::Finalizing || current == VoiceState::Discarded)
      return current;
  }
  if (Storage.exists(pathFor(id, ".result").c_str())) return VoiceState::Done;
  if (Storage.exists(pathFor(id, ".failed").c_str())) return VoiceState::Failed;
  if (Storage.exists(pathFor(id, ".accepted").c_str())) return VoiceState::Accepted;
  if (Storage.exists(pathFor(id, ".wav").c_str())) return VoiceState::Queued;
  return VoiceState::Idle;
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
    const String rich =
        String(doc["type"] | "note") == "question" ? String(doc["answer"] | "") : String(doc["note_body"] | "");
    if (rich.length()) return rich;
    const String preview = doc["body_preview"] | "";
    return preview.length() ? preview : String(doc["transcript"] | "");
  }
  if (Storage.exists(pathFor(id, ".failed").c_str())) return text::FAILED_ACTIONS;
  if (Storage.exists(pathFor(id, ".accepted").c_str())) return text::ACCEPTED;
  return text::OFFLINE;
}
NoteCard VoiceService::noteCard(const String& id, bool preview) {
  NoteCard card;
  card.state = noteState(id);
  if (id.isEmpty()) return card;
  JsonDocument metadata, result;
  readJson(pathFor(id, ".json"), metadata);
  card.timestamp = metadata["timestamp"] | "";
  const auto context = metadata["reading_context"].as<JsonObject>();
  card.book.title = context["title"] | "";
  card.book.author = context["author"] | "";
  card.book.page = context["page"] | 0;
  const auto local = metadata["local_book"].as<JsonObject>();
  card.book.path = local["path"] | "";
  card.book.cover = local["cover"] | "";
  if (!validVoiceBookPath(card.book.path)) card.book.path.clear();
  if (!validVoiceBookPath(card.book.cover)) card.book.cover.clear();
  card.book.position.spineIndex = local["spine"] | -1;
  card.book.position.pageNumber = local["page"] | 0;
  card.book.position.hasVisibleTextOffset = !local["offset"].isNull();
  card.book.position.visibleTextOffset = local["offset"] | 0u;
  if (readJson(pathFor(id, ".result"), result)) {
    if (card.timestamp.isEmpty()) card.timestamp = result["recorded_at"] | "";
    card.category = result["category"] | "";
    card.title = result["title"] | "";
    if (card.category.isEmpty()) card.category = text::NOTES;
    card.body = String(result["type"] | "note") == "question" ? String(result["answer"] | "")
                                                              : String(result["note_body"] | "");
    if (card.body.isEmpty()) card.body = result["body_preview"] | "";
    if (card.body.isEmpty()) card.body = result["transcript"] | "";
  } else {
    card.category = card.state == VoiceState::Failed ? text::FAILED : text::PROCESSING;
    card.title = text::NOTES;
    card.body = content(id);
  }
  if (card.timestamp.length() >= 16) {
    card.timestamp = card.timestamp.substring(0, 16);
    card.timestamp.replace("T", "  ");
  }
  if (preview && card.body.length() > 512) card.body = card.body.substring(0, utf8PrefixBytes(card.body.c_str(), 200));
  return card;
}
bool VoiceService::remove(const String& id) {
  if (!validId(id) || requestedAction.load() || captureTask) return false;
  portENTER_CRITICAL(&guard);
  memcpy(actionId, id.c_str(), 33);
  portEXIT_CRITICAL(&guard);
  requestedAction = 1;
  cancelNetwork = true;
  return true;
}
bool VoiceService::retry(const String& id) {
  if (!validId(id) || requestedAction.load() || captureTask || Storage.exists(pathFor(id, ".result").c_str()))
    return false;
  portENTER_CRITICAL(&guard);
  memcpy(actionId, id.c_str(), 33);
  portEXIT_CRITICAL(&guard);
  requestedAction = 2;
  cancelNetwork = true;
  return true;
}
}  // namespace mindos

#endif
