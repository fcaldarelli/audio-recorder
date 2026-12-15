// Motore audio: cattura dalla scheda di ingresso (miniaudio), misura dei livelli,
// codifica MP3 in un thread dedicato con nuovo file a ogni ora piena.
//
// Flusso dei dati:
//   callback audio (thread di sistema) --[ring buffer lock-free]--> thread encoder --> file .mp3
#pragma once

#include "app_config.h"
#include "mp3_writer.h"

#include <miniaudio.h>

#include <atomic>
#include <chrono>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct RecordingSettings {
  Mp3Settings mp3;
  std::string outputDir;
  std::string folderFormat;
  std::string fileFormat;
};

class AudioEngine {
 public:
  AudioEngine();
  ~AudioEngine();
  AudioEngine(const AudioEngine&) = delete;
  AudioEngine& operator=(const AudioEngine&) = delete;

  bool init(std::string& error);

  // Nomi delle schede audio di ingresso disponibili (aggiorna l'elenco).
  std::vector<std::string> inputDevices();
  std::string systemDefaultDeviceName() const;

  // Apre la scheda indicata per nome (vuoto o non trovata = predefinita di sistema).
  bool openDevice(const std::string& name, int sampleRate, std::string& error);
  void closeDevice();
  bool isDeviceOpen() const { return deviceOpen_; }
  // Nome richiesto con openDevice (vuoto = predefinita di sistema).
  const std::string& requestedDevice() const { return requestedDevice_; }
  int deviceSampleRate() const { return deviceSampleRate_; }

  // True se la scheda si è fermata inaspettatamente (es. scollegata).
  bool deviceLost() const { return deviceLost_.load(); }
  // Tenta di riaprire la scheda dopo una disconnessione.
  bool reopenDevice(std::string& error);

  void setGainDb(double db);

  // Picco (lineare 0..1) per canale dall'ultima chiamata.
  void takePeaks(float& left, float& right);

  bool startRecording(const RecordingSettings& settings, std::string& error);
  void stopRecording();
  // False se la registrazione non è attiva o si è interrotta per un errore.
  bool isRecording() const { return recording_ && !failed_.load(); }
  bool hasFailed() const { return failed_.load(); }
  std::string takeError();

  std::string currentFile() const;
  std::chrono::steady_clock::time_point recordingStart() const { return recordingStart_; }
  unsigned long long droppedFrames() const { return dropped_.load(); }

 private:
  static void dataCallback(ma_device* device, void* output, const void* input, ma_uint32 frames);
  static void notificationCallback(const ma_device_notification* notification);
  void process(const float* input, ma_uint32 frames);

  bool openFile(std::time_t when, std::string& error);
  void encoderLoop();
  void fail(const std::string& error);

  ma_context context_{};
  bool contextReady_ = false;
  ma_device device_{};
  bool deviceOpen_ = false;
  std::string requestedDevice_;
  int deviceSampleRate_ = 0;
  std::vector<ma_device_info> deviceInfos_;
  std::atomic<bool> stopping_{false};
  std::atomic<bool> deviceLost_{false};

  ma_pcm_rb ring_{};
  bool ringReady_ = false;

  std::atomic<float> gain_{1.0f};
  std::atomic<float> peakL_{0.0f};
  std::atomic<float> peakR_{0.0f};
  std::atomic<bool> capturing_{false};
  std::atomic<unsigned long long> dropped_{0};

  // Registrazione
  RecordingSettings settings_;
  bool recording_ = false;
  std::atomic<bool> encoderRun_{false};
  std::atomic<bool> failed_{false};
  std::thread encoderThread_;
  Mp3Writer writer_;
  long currentHourKey_ = -1;
  std::chrono::steady_clock::time_point recordingStart_{};

  mutable std::mutex mutex_;  // protegge currentFile_ e error_
  std::string currentFile_;
  std::string error_;
};
