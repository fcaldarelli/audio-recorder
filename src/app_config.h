// Configurazione dell'applicazione, salvata in un file di testo "chiave = valore"
// nella cartella del programma.
#pragma once

#include <string>

enum class EncodeMode { CBR, ABR, VBR };
enum class ChannelMode { Stereo, JointStereo, Mono };

struct Mp3Settings {
  EncodeMode mode = EncodeMode::CBR;
  int bitrateKbps = 192;          // CBR: bitrate fisso; ABR: bitrate medio
  int vbrQuality = 2;             // VBR: 0 = qualità massima ... 9 = file più piccoli
  int sampleRate = 44100;         // Hz
  ChannelMode channels = ChannelMode::JointStereo;
  int algorithmQuality = 2;       // qualità dell'algoritmo LAME: 0 = migliore/lento ... 9 = veloce
};

struct AppConfig {
  // Titolo della finestra e del tooltip dell'icona nella barra di sistema: distingue più copie
  // del programma in esecuzione. Vuoto = "AudioRecorder".
  std::string windowTitle;
  std::string defaultDevice;      // nome della scheda audio; vuoto = predefinita di sistema
  double inputGainDb = 0.0;       // guadagno software dell'ingresso
  Mp3Settings mp3;
  std::string outputDir;          // cartella di destinazione delle registrazioni
  std::string folderFormat = "%Y%M%D";
  std::string fileFormat = "%Y%M%D_%h%m%s.mp3";
  bool autoRecord = false;        // avvia la registrazione all'apertura del programma
  bool startWithSystem = false;   // avvia il programma all'accesso al sistema
  bool startAtBoot = false;       // Windows: registra all'accensione anche senza accesso utente
  bool startMinimized = false;    // all'avvio mostra solo l'icona nella barra di sistema
  bool closeToTray = true;        // chiudendo la finestra il programma resta nella barra di sistema

  // Titolo effettivo: windowTitle o "AudioRecorder" se vuoto.
  std::string displayTitle() const;

  bool load(const std::string& path);
  bool save(const std::string& path) const;
};

const char* encodeModeToString(EncodeMode m);
const char* channelModeToString(ChannelMode m);
