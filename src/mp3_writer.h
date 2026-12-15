// Scrittura di un file MP3 tramite LAME. Il file viene aggiornato su disco in tempo reale.
#pragma once

#include "app_config.h"

#include <cstdio>
#include <string>
#include <vector>

struct lame_global_struct;

class Mp3Writer {
 public:
  Mp3Writer() = default;
  ~Mp3Writer();
  Mp3Writer(const Mp3Writer&) = delete;
  Mp3Writer& operator=(const Mp3Writer&) = delete;

  // inputSampleRate: frequenza dei campioni forniti; l'input è sempre stereo interlacciato float.
  bool open(const std::string& path, const Mp3Settings& settings, int inputSampleRate,
            std::string& error);

  // Codifica e scrive i campioni (float interlacciati L/R, range -1..1).
  bool write(const float* interleaved, int frames, std::string& error);

  // Svuota il codificatore, scrive il tag LAME/Xing e chiude il file.
  void close();

  bool isOpen() const { return file_ != nullptr; }
  const std::string& path() const { return path_; }

 private:
  bool writeBytes(const unsigned char* data, size_t size);

  lame_global_struct* lame_ = nullptr;
  FILE* file_ = nullptr;
  std::string path_;
  std::vector<unsigned char> buffer_;
};
