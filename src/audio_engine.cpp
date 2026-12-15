#include "audio_engine.h"

#include "paths.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// Capacità del ring buffer: 10 secondi alla frequenza massima supportata.
constexpr ma_uint32 kRingFrames = 48000 * 10;
constexpr ma_uint32 kEncodeChunk = 4096;

void updatePeak(std::atomic<float>& peak, float value) {
  float current = peak.load(std::memory_order_relaxed);
  while (value > current &&
         !peak.compare_exchange_weak(current, value, std::memory_order_relaxed)) {
  }
}

// Chiave che cambia a ogni ora piena (ora locale).
long hourKey(const std::tm& t) {
  return (static_cast<long>(t.tm_year) * 400 + t.tm_yday) * 24 + t.tm_hour;
}

}  // namespace

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
  stopRecording();
  closeDevice();
  if (ringReady_) ma_pcm_rb_uninit(&ring_);
  if (contextReady_) ma_context_uninit(&context_);
}

bool AudioEngine::init(std::string& error) {
  if (ma_context_init(nullptr, 0, nullptr, &context_) != MA_SUCCESS) {
    error = "Impossibile inizializzare il sottosistema audio.";
    return false;
  }
  contextReady_ = true;
  if (ma_pcm_rb_init(ma_format_f32, 2, kRingFrames, nullptr, nullptr, &ring_) != MA_SUCCESS) {
    error = "Memoria insufficiente per il buffer audio.";
    return false;
  }
  ringReady_ = true;
  return true;
}

std::vector<std::string> AudioEngine::inputDevices() {
  std::vector<std::string> names;
  if (!contextReady_) return names;
  ma_device_info* captureInfos = nullptr;
  ma_uint32 captureCount = 0;
  if (ma_context_get_devices(&context_, nullptr, nullptr, &captureInfos, &captureCount) !=
      MA_SUCCESS)
    return names;
  deviceInfos_.assign(captureInfos, captureInfos + captureCount);
  for (const auto& info : deviceInfos_) names.emplace_back(info.name);
  return names;
}

std::string AudioEngine::systemDefaultDeviceName() const {
  for (const auto& info : deviceInfos_)
    if (info.isDefault) return info.name;
  return std::string();
}

bool AudioEngine::openDevice(const std::string& name, int sampleRate, std::string& error) {
  if (!contextReady_) {
    error = "Sottosistema audio non inizializzato.";
    return false;
  }
  closeDevice();
  if (deviceInfos_.empty()) inputDevices();

  const ma_device_id* id = nullptr;
  for (const auto& info : deviceInfos_) {
    if (!name.empty() && name == info.name) {
      id = &info.id;
      break;
    }
  }
  // Nessuna scheda predefinita di sistema (capita con soli dispositivi virtuali): usa la prima.
  if (!id && !deviceInfos_.empty() &&
      std::none_of(deviceInfos_.begin(), deviceInfos_.end(),
                   [](const ma_device_info& i) { return i.isDefault; }))
    id = &deviceInfos_.front().id;

  ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
  cfg.capture.pDeviceID = id;
  cfg.capture.format = ma_format_f32;
  cfg.capture.channels = 2;  // gli ingressi mono vengono duplicati su L e R
  cfg.sampleRate = static_cast<ma_uint32>(sampleRate);
  cfg.dataCallback = &AudioEngine::dataCallback;
  cfg.notificationCallback = &AudioEngine::notificationCallback;
  cfg.pUserData = this;

  requestedDevice_ = name;
  deviceSampleRate_ = sampleRate;
  stopping_ = false;
  deviceLost_ = false;

  if (ma_device_init(&context_, &cfg, &device_) != MA_SUCCESS) {
    error = "Impossibile aprire la scheda audio \"" + (name.empty() ? "predefinita" : name) + "\".";
    deviceLost_ = true;  // verrà ritentata periodicamente
    return false;
  }
  deviceOpen_ = true;
  if (ma_device_start(&device_) != MA_SUCCESS) {
    error = "Impossibile avviare la cattura dalla scheda audio.";
    closeDevice();
    deviceLost_ = true;
    return false;
  }
  return true;
}

void AudioEngine::closeDevice() {
  if (!deviceOpen_) return;
  stopping_ = true;
  ma_device_uninit(&device_);  // al ritorno il callback non è più in esecuzione
  deviceOpen_ = false;
  peakL_ = 0.0f;
  peakR_ = 0.0f;
}

bool AudioEngine::reopenDevice(std::string& error) {
  inputDevices();
  return openDevice(requestedDevice_, deviceSampleRate_, error);
}

void AudioEngine::setGainDb(double db) {
  gain_.store(static_cast<float>(std::pow(10.0, db / 20.0)), std::memory_order_relaxed);
}

void AudioEngine::takePeaks(float& left, float& right) {
  left = peakL_.exchange(0.0f, std::memory_order_relaxed);
  right = peakR_.exchange(0.0f, std::memory_order_relaxed);
}

void AudioEngine::dataCallback(ma_device* device, void*, const void* input, ma_uint32 frames) {
  auto* self = static_cast<AudioEngine*>(device->pUserData);
  if (self && input) self->process(static_cast<const float*>(input), frames);
}

void AudioEngine::notificationCallback(const ma_device_notification* n) {
  auto* self = static_cast<AudioEngine*>(n->pDevice->pUserData);
  if (!self) return;
  if (n->type == ma_device_notification_type_stopped && !self->stopping_.load())
    self->deviceLost_ = true;
}

void AudioEngine::process(const float* in, ma_uint32 frames) {
  const float g = gain_.load(std::memory_order_relaxed);
  float pl = 0.0f, pr = 0.0f;
  ma_uint32 done = 0;

  auto sample = [g](float v) { return std::clamp(v * g, -1.0f, 1.0f); };

  if (capturing_.load(std::memory_order_acquire)) {
    while (done < frames) {
      ma_uint32 count = frames - done;
      void* dst = nullptr;
      if (ma_pcm_rb_acquire_write(&ring_, &count, &dst) != MA_SUCCESS || count == 0) break;
      float* out = static_cast<float*>(dst);
      const float* src = in + done * 2;
      for (ma_uint32 i = 0; i < count; ++i) {
        float l = sample(src[i * 2]), r = sample(src[i * 2 + 1]);
        out[i * 2] = l;
        out[i * 2 + 1] = r;
        pl = std::max(pl, std::fabs(l));
        pr = std::max(pr, std::fabs(r));
      }
      ma_pcm_rb_commit_write(&ring_, count);
      done += count;
    }
    if (done < frames) dropped_ += frames - done;  // encoder troppo lento: buffer pieno
  }
  for (ma_uint32 i = done; i < frames; ++i) {
    pl = std::max(pl, std::fabs(sample(in[i * 2])));
    pr = std::max(pr, std::fabs(sample(in[i * 2 + 1])));
  }
  updatePeak(peakL_, pl);
  updatePeak(peakR_, pr);
}

bool AudioEngine::openFile(std::time_t when, std::string& error) {
  std::tm t = paths::localTime(when);
  std::string base = settings_.outputDir.empty() ? paths::join(paths::programDir(), "recordings")
                                                 : settings_.outputDir;
  std::string dir = paths::join(base, paths::expandFolderFormat(settings_.folderFormat, t));
  if (!paths::makeDirs(dir)) {
    error = "Impossibile creare la cartella " + dir;
    return false;
  }
  std::string file =
      paths::uniquePath(paths::join(dir, paths::expandFileFormat(settings_.fileFormat, t)));
  if (!writer_.open(file, settings_.mp3, deviceSampleRate_, error)) return false;
  currentHourKey_ = hourKey(t);
  std::lock_guard<std::mutex> lock(mutex_);
  currentFile_ = file;
  return true;
}

bool AudioEngine::startRecording(const RecordingSettings& settings, std::string& error) {
  if (recording_) return true;
  // La frequenza di cattura deve coincidere con quella di codifica.
  if (!deviceOpen_ || deviceSampleRate_ != settings.mp3.sampleRate) {
    if (!openDevice(requestedDevice_, settings.mp3.sampleRate, error)) return false;
  }

  settings_ = settings;
  failed_ = false;
  dropped_ = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    error_.clear();
  }

  // Scarta eventuali campioni residui di una registrazione precedente.
  ma_uint32 stale = ma_pcm_rb_available_read(&ring_);
  while (stale > 0) {
    void* p = nullptr;
    ma_uint32 n = stale;
    ma_pcm_rb_acquire_read(&ring_, &n, &p);
    ma_pcm_rb_commit_read(&ring_, n);
    if (n == 0) break;
    stale -= n;
  }

  // Il primo file prende la data/ora di avvio della registrazione.
  if (!openFile(std::time(nullptr), error)) return false;

  recording_ = true;
  recordingStart_ = std::chrono::steady_clock::now();
  encoderRun_ = true;
  capturing_.store(true, std::memory_order_release);
  encoderThread_ = std::thread(&AudioEngine::encoderLoop, this);
  return true;
}

void AudioEngine::stopRecording() {
  if (!recording_) return;
  capturing_.store(false, std::memory_order_release);
  encoderRun_ = false;
  if (encoderThread_.joinable()) encoderThread_.join();
  recording_ = false;
  std::lock_guard<std::mutex> lock(mutex_);
  currentFile_.clear();
}

void AudioEngine::fail(const std::string& error) {
  capturing_.store(false, std::memory_order_release);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    error_ = error;
  }
  failed_ = true;
}

std::string AudioEngine::takeError() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::string e;
  e.swap(error_);
  return e;
}

std::string AudioEngine::currentFile() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return currentFile_;
}

void AudioEngine::encoderLoop() {
  std::string error;
  for (;;) {
    const bool running = encoderRun_.load();
    ma_uint32 available = ma_pcm_rb_available_read(&ring_);
    if (available == 0) {
      if (!running) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      continue;
    }

    // Rotazione all'ora piena: chiude il file corrente e ne apre uno nuovo
    // (anche nella nuova cartella giornaliera, se è cambiato il giorno).
    std::time_t now = std::time(nullptr);
    std::tm t = paths::localTime(now);
    if (hourKey(t) != currentHourKey_) {
      writer_.close();
      std::time_t topOfHour = now - t.tm_min * 60 - t.tm_sec;
      // Nome con l'ora piena (es. 140000); se il sistema era sospeso usa l'ora effettiva.
      if (!openFile(now - topOfHour <= 60 ? topOfHour : now, error)) {
        fail(error);
        break;
      }
    }

    ma_uint32 frames = std::min(available, kEncodeChunk);
    void* data = nullptr;
    if (ma_pcm_rb_acquire_read(&ring_, &frames, &data) != MA_SUCCESS || frames == 0) continue;
    bool ok = writer_.write(static_cast<const float*>(data), static_cast<int>(frames), error);
    ma_pcm_rb_commit_read(&ring_, frames);
    if (!ok) {
      fail(error);
      break;
    }
  }
  writer_.close();
}
