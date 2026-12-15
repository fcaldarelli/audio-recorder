// AudioRecorder - registratore audio MP3 multipiattaforma (Windows, macOS, Linux).
//
// Argomenti:
//   --autostart   avviato dal sistema all'accesso: inizia subito a registrare
//                 con la configurazione salvata.

#include "app_config.h"
#include "audio_engine.h"
#include "autostart.h"
#include "boot_task.h"
#include "main_window.h"
#include "paths.h"
#include "single_instance.h"

#include <FL/Fl.H>
#include <FL/fl_ask.H>

#include <cstring>
#include <string>

#ifdef _WIN32
#include <ole2.h>

// Il thread dell'interfaccia deve essere un apartment COM single-threaded (STA): i dialoghi
// della shell (scelta cartella) e il drag & drop di FLTK lo richiedono e, in un thread MTA, si
// bloccano. miniaudio inizializza COM come MTA sul thread che crea il contesto audio, quindi
// va inizializzato STA prima di AudioEngine::init() (miniaudio tollera RPC_E_CHANGED_MODE).
struct ComApartment {
  bool ok = SUCCEEDED(OleInitialize(nullptr));
  ~ComApartment() {
    if (ok) OleUninitialize();
  }
};
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
  // Modalità senza interfaccia (vedi boot_task.h): gestite prima di tutto il resto.
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], bootTask::kHelperArgument) == 0)
      return bootTask::runHelper(i + 1 < argc ? argv[i + 1] : "");
    if (std::strcmp(argv[i], bootTask::kBackgroundArgument) == 0) return bootTask::runBackground();
  }
  ComApartment comApartment;
#endif
  bool launchedAtLogin = false;
  for (int i = 1; i < argc; ++i)
    if (std::strcmp(argv[i], autostart::kArgument) == 0) launchedAtLogin = true;

  // Una sola istanza per cartella: istanze avviate da cartelle diverse sono indipendenti
  // (ognuna con il proprio AudioRecorder.ini).
  SingleInstance instance;
  if (!instance.acquire(paths::programDir())) {
    if (!launchedAtLogin) {
      fl_message_title_default("AudioRecorder");
      fl_alert("AudioRecorder è già in esecuzione da questa cartella:\n%s",
               paths::programDir().c_str());
    }
    return 0;
  }

  AppConfig config;
  const std::string configPath = paths::configFilePath();
  if (!config.load(configPath)) {
    // Primo avvio: crea il file con i valori predefiniti, così è subito modificabile a mano.
    config.save(configPath);
  }

  Fl::scheme("gtk+");
  Fl::visual(FL_DOUBLE | FL_INDEX);
  fl_message_title_default(config.displayTitle().c_str());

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
  // Se un'istanza in background stava registrando, la registrazione prosegue qui.
  window.startup(launchedAtLogin || config.autoRecord || instance.tookOverFromBackground(),
                 config.startMinimized);

  // Non Fl::run(): il programma deve restare attivo anche con la finestra nascosta
  // (solo icona nella barra di sistema), finché l'utente non sceglie "Esci".
  while (!window.quitRequested()) {
    if (Fl::wait(1.0) < 0) break;
  }
  engine.stopRecording();
  engine.closeDevice();
  return 0;
}
