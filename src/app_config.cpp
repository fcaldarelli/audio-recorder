#include "app_config.h"

#include <FL/fl_utf8.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace {

std::string trim(const std::string& s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return std::string();
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

bool parseBool(const std::string& v, bool def) {
  std::string l = lower(v);
  if (l == "1" || l == "true" || l == "yes" || l == "si" || l == "on") return true;
  if (l == "0" || l == "false" || l == "no" || l == "off") return false;
  return def;
}

int parseInt(const std::string& v, int def, int lo, int hi) {
  char* end = nullptr;
  long n = std::strtol(v.c_str(), &end, 10);
  if (end == v.c_str()) return def;
  return static_cast<int>(std::clamp<long>(n, lo, hi));
}

double parseDouble(const std::string& v, double def, double lo, double hi) {
  char* end = nullptr;
  double n = std::strtod(v.c_str(), &end);
  if (end == v.c_str()) return def;
  return std::clamp(n, lo, hi);
}

}  // namespace

const char* encodeModeToString(EncodeMode m) {
  switch (m) {
    case EncodeMode::ABR: return "abr";
    case EncodeMode::VBR: return "vbr";
    default:              return "cbr";
  }
}

const char* channelModeToString(ChannelMode m) {
  switch (m) {
    case ChannelMode::Stereo: return "stereo";
    case ChannelMode::Mono:   return "mono";
    default:                  return "joint";
  }
}

bool AppConfig::load(const std::string& path) {
  FILE* f = fl_fopen(path.c_str(), "rb");
  if (!f) return false;

  std::map<std::string, std::string> kv;
  char line[4096];
  while (std::fgets(line, sizeof(line), f)) {
    std::string s = trim(line);
    if (s.empty() || s[0] == '#' || s[0] == ';' || s[0] == '[') continue;
    size_t eq = s.find('=');
    if (eq == std::string::npos) continue;
    kv[lower(trim(s.substr(0, eq)))] = trim(s.substr(eq + 1));
  }
  std::fclose(f);

  auto get = [&](const char* key, std::string& out) {
    auto it = kv.find(key);
    if (it == kv.end()) return false;
    out = it->second;
    return true;
  };

  std::string v;
  if (get("default_device", v)) defaultDevice = v;
  if (get("input_gain_db", v)) inputGainDb = parseDouble(v, 0.0, -40.0, 20.0);

  if (get("window_title", v)) windowTitle = v;
  if (get("mp3_mode", v)) {
    std::string l = lower(v);
    mp3.mode = l == "vbr" ? EncodeMode::VBR : l == "abr" ? EncodeMode::ABR : EncodeMode::CBR;
  }
  if (get("mp3_bitrate_kbps", v)) mp3.bitrateKbps = parseInt(v, 192, 8, 320);
  if (get("mp3_vbr_quality", v)) mp3.vbrQuality = parseInt(v, 2, 0, 9);
  if (get("mp3_sample_rate", v)) mp3.sampleRate = parseInt(v, 44100, 8000, 48000);
  if (get("mp3_channels", v)) {
    std::string l = lower(v);
    mp3.channels = l == "mono"     ? ChannelMode::Mono
                   : l == "stereo" ? ChannelMode::Stereo
                                   : ChannelMode::JointStereo;
  }
  if (get("mp3_algorithm_quality", v)) mp3.algorithmQuality = parseInt(v, 2, 0, 9);

  if (get("output_dir", v)) outputDir = v;
  if (get("folder_format", v)) folderFormat = v;
  if (get("file_format", v) && !v.empty()) fileFormat = v;
  if (get("auto_record", v)) autoRecord = parseBool(v, false);
  if (get("start_with_system", v)) startWithSystem = parseBool(v, false);
  if (get("start_at_boot", v)) startAtBoot = parseBool(v, false);
  if (get("start_minimized", v)) startMinimized = parseBool(v, false);
  if (get("close_to_tray", v)) closeToTray = parseBool(v, true);
  return true;
}

std::string AppConfig::displayTitle() const {
  return windowTitle.empty() ? std::string("AudioRecorder") : windowTitle;
}

bool AppConfig::save(const std::string& path) const {
  FILE* f = fl_fopen(path.c_str(), "wb");
  if (!f) return false;
  std::fprintf(f,
               "# AudioRecorder - file di configurazione\n"
               "# Formato: chiave = valore. Le righe che iniziano con # sono commenti.\n"
               "#\n"
               "# Segnaposto per folder_format e file_format:\n"
               "#   %%Y anno (4 cifre)  %%y anno (2 cifre)  %%M mese  %%D giorno\n"
               "#   %%h ora  %%m minuti  %%s secondi  %%%% carattere %%\n"
               "\n"
               "# Titolo della finestra e del tooltip dell'icona nella barra di sistema\n"
               "# (utile con più copie del programma; vuoto = AudioRecorder)\n"
               "window_title = %s\n"
               "\n"
               "# Scheda audio di ingresso predefinita (vuoto = predefinita di sistema)\n"
               "default_device = %s\n"
               "\n"
               "# Guadagno dell'ingresso in dB (-40 .. +20)\n"
               "input_gain_db = %.1f\n"
               "\n"
               "# Codifica MP3\n"
               "#   mp3_mode: cbr (bitrate costante) | abr (bitrate medio) | vbr (bitrate variabile)\n"
               "#   mp3_bitrate_kbps: usato da cbr e abr (32..320)\n"
               "#   mp3_vbr_quality: usato da vbr, 0 = migliore .. 9 = file più piccoli\n"
               "#   mp3_channels: stereo | joint | mono\n"
               "#   mp3_algorithm_quality: 0 = migliore e più lento .. 9 = più veloce (2 consigliato)\n"
               "mp3_mode = %s\n"
               "mp3_bitrate_kbps = %d\n"
               "mp3_vbr_quality = %d\n"
               "mp3_sample_rate = %d\n"
               "mp3_channels = %s\n"
               "mp3_algorithm_quality = %d\n"
               "\n"
               "# Cartella di destinazione (vuoto = sottocartella 'recordings' del programma)\n"
               "output_dir = %s\n"
               "# Formato della cartella giornaliera (può contenere / per sottocartelle)\n"
               "folder_format = %s\n"
               "# Formato del nome del file\n"
               "file_format = %s\n"
               "\n"
               "# Avvia la registrazione all'apertura del programma (1/0)\n"
               "auto_record = %d\n"
               "# Avvia il programma (e la registrazione) all'accesso al sistema (1/0)\n"
               "start_with_system = %d\n"
               "# Windows: registra all'accensione del PC anche senza accesso utente (1/0).\n"
               "# Si attiva dalle impostazioni (crea un'attività pianificata, servono i\n"
               "# permessi di amministratore): modificarlo qui non basta.\n"
               "start_at_boot = %d\n"
               "# Avvia ridotto a icona nella barra di sistema (1/0)\n"
               "start_minimized = %d\n"
               "# Chiudendo la finestra il programma resta attivo nella barra di sistema (1/0)\n"
               "close_to_tray = %d\n",
               windowTitle.c_str(), defaultDevice.c_str(), inputGainDb, encodeModeToString(mp3.mode),
               mp3.bitrateKbps, mp3.vbrQuality, mp3.sampleRate,
               channelModeToString(mp3.channels), mp3.algorithmQuality, outputDir.c_str(),
               folderFormat.c_str(), fileFormat.c_str(), autoRecord ? 1 : 0,
               startWithSystem ? 1 : 0, startAtBoot ? 1 : 0, startMinimized ? 1 : 0, closeToTray ? 1 : 0);
  bool ok = std::ferror(f) == 0;
  return std::fclose(f) == 0 && ok;
}
