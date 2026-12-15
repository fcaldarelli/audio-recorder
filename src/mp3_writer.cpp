#include "mp3_writer.h"

#include <FL/fl_utf8.h>
#include <lame.h>

Mp3Writer::~Mp3Writer() { close(); }

bool Mp3Writer::open(const std::string& path, const Mp3Settings& s, int inputSampleRate,
                     std::string& error) {
  close();

  lame_ = lame_init();
  if (!lame_) {
    error = "Impossibile inizializzare il codificatore LAME.";
    return false;
  }
  lame_set_in_samplerate(lame_, inputSampleRate);
  lame_set_num_channels(lame_, 2);
  switch (s.channels) {
    case ChannelMode::Mono:   lame_set_mode(lame_, MONO); break;
    case ChannelMode::Stereo: lame_set_mode(lame_, STEREO); break;
    default:                  lame_set_mode(lame_, JOINT_STEREO); break;
  }
  lame_set_quality(lame_, s.algorithmQuality);
  switch (s.mode) {
    case EncodeMode::CBR:
      lame_set_VBR(lame_, vbr_off);
      lame_set_brate(lame_, s.bitrateKbps);
      break;
    case EncodeMode::ABR:
      lame_set_VBR(lame_, vbr_abr);
      lame_set_VBR_mean_bitrate_kbps(lame_, s.bitrateKbps);
      break;
    case EncodeMode::VBR:
      lame_set_VBR(lame_, vbr_default);
      lame_set_VBR_quality(lame_, static_cast<float>(s.vbrQuality));
      break;
  }
  // Il tag Xing/LAME (durata, seek) viene riscritto in testa al file alla chiusura.
  lame_set_bWriteVbrTag(lame_, 1);

  if (lame_init_params(lame_) < 0) {
    error = "Parametri di codifica MP3 non validi (bitrate/frequenza).";
    lame_close(lame_);
    lame_ = nullptr;
    return false;
  }

  file_ = fl_fopen(path.c_str(), "wb");
  if (!file_) {
    error = "Impossibile creare il file " + path;
    lame_close(lame_);
    lame_ = nullptr;
    return false;
  }
  path_ = path;
  return true;
}

bool Mp3Writer::writeBytes(const unsigned char* data, size_t size) {
  if (size == 0) return true;
  if (std::fwrite(data, 1, size, file_) != size) return false;
  // Flush a ogni blocco: il file su disco è sempre aggiornato e leggibile.
  return std::fflush(file_) == 0;
}

bool Mp3Writer::write(const float* interleaved, int frames, std::string& error) {
  if (!lame_ || !file_ || frames <= 0) return true;
  // Dimensione massima consigliata dalla documentazione LAME: 1.25 * campioni + 7200.
  size_t needed = static_cast<size_t>(frames) * 5 / 4 + 7200;
  if (buffer_.size() < needed) buffer_.resize(needed);
  int n = lame_encode_buffer_interleaved_ieee_float(lame_, interleaved, frames, buffer_.data(),
                                                    static_cast<int>(buffer_.size()));
  if (n < 0) {
    error = "Errore del codificatore MP3 (" + std::to_string(n) + ").";
    return false;
  }
  if (!writeBytes(buffer_.data(), static_cast<size_t>(n))) {
    error = "Errore di scrittura su " + path_ + " (disco pieno?)";
    return false;
  }
  return true;
}

void Mp3Writer::close() {
  if (lame_ && file_) {
    if (buffer_.size() < 7200) buffer_.resize(7200);
    int n = lame_encode_flush(lame_, buffer_.data(), static_cast<int>(buffer_.size()));
    if (n > 0) writeBytes(buffer_.data(), static_cast<size_t>(n));

    size_t tagSize = lame_get_lametag_frame(lame_, buffer_.data(), buffer_.size());
    if (tagSize > 0 && tagSize <= buffer_.size() && std::fseek(file_, 0, SEEK_SET) == 0)
      writeBytes(buffer_.data(), tagSize);
  }
  if (file_) {
    std::fclose(file_);
    file_ = nullptr;
  }
  if (lame_) {
    lame_close(lame_);
    lame_ = nullptr;
  }
  path_.clear();
}
