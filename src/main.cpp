// AudioRecorder - registratore audio MP3 multipiattaforma (Windows, macOS, Linux).
//
// Argomenti:
//   --autostart   avviato dal sistema all'accesso: inizia subito a registrare
//                 con la configurazione salvata.

#include "app_config.h"
#include "audio_engine.h"
#include "autostart.h"
#include "main_window.h"
#include "paths.h"

#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include <cstring>
#include <string>

int main(int argc, char** argv) {
  bool launchedAtLogin = false;
  for (int i = 1; i < argc; ++i)
    if (std::strcmp(argv[i], autostart::kArgument) == 0) launchedAtLogin = true;

  AppConfig config;
  const std::string configPath = paths::configFilePath();
  if (!config.load(configPath)) {
    // Primo avvio: crea il file con i valori predefiniti, così è subito modificabile a mano.
    config.save(configPath);
  }

  Fl::scheme("gtk+");
  Fl::visual(FL_DOUBLE | FL_INDEX);
  fl_message_title_default("AudioRecorder");

  // Mantiene la voce di avvio automatico allineata al percorso attuale dell'eseguibile.
  std::string error;
  if (config.startWithSystem) autostart::setEnabled(true, error);

  AudioEngine engine;
  if (!engine.init(error)) {
    fl_alert("%s", error.c_str());
    return 1;
  }
  engine.setGainDb(config.inputGainDb);

  MainWindow window(engine, config);
  window.startup(launchedAtLogin || config.autoRecord, config.startMinimized);

  // Non Fl::run(): il programma deve restare attivo anche con la finestra nascosta
  // (solo icona nella barra di sistema), finché l'utente non sceglie "Esci".
  while (!window.quitRequested()) {
    if (Fl::wait(1.0) < 0) break;
  }
  engine.stopRecording();
  engine.closeDevice();
  return 0;
}
