#include "main_window.h"

#include "autostart.h"
#include "boot_task.h"
#include "paths.h"
#include "settings_dialog.h"
#include "vu_meter.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Hor_Nice_Slider.H>
#include <FL/fl_ask.H>
#ifdef _WIN32
#include <FL/platform.H>
#endif

#include <cmath>
#include <cstdio>

namespace {

constexpr double kTimerInterval = 1.0 / 30.0;
const Fl_Color kRecordRed = fl_rgb_color(200, 40, 40);

std::string formatElapsed(long seconds) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02ld:%02ld:%02ld", seconds / 3600, (seconds / 60) % 60,
                seconds % 60);
  return buf;
}

}  // namespace

MainWindow::MainWindow(AudioEngine& engine, AppConfig& config)
    : Fl_Double_Window(580, 290, "AudioRecorder"), engine_(engine), config_(config) {
  const int W = 580;

  deviceChoice_ = new Fl_Choice(90, 12, W - 140, 28, "Ingresso:");
  deviceChoice_->tooltip("Scheda audio di ingresso");
  deviceChoice_->callback([](Fl_Widget* w, void* d) {
    auto* self = static_cast<MainWindow*>(d);
    int idx = static_cast<Fl_Choice*>(w)->value();
    self->selectDevice(idx <= 0 ? std::string() : self->devices_[static_cast<size_t>(idx - 1)]);
  }, this);

  refreshButton_ = new Fl_Button(W - 44, 12, 32, 28, "@reload");
  refreshButton_->tooltip("Aggiorna l'elenco delle schede audio");
  refreshButton_->callback([](Fl_Widget*, void* d) {
    auto* self = static_cast<MainWindow*>(d);
    self->populateDevices(self->engine_.requestedDevice());
  }, this);

  meter_ = new VuMeter(12, 52, W - 24, 86);

  gainSlider_ = new Fl_Hor_Nice_Slider(90, 152, W - 190, 26, "Livello:");
  gainSlider_->align(FL_ALIGN_LEFT);
  gainSlider_->bounds(-40.0, 20.0);
  gainSlider_->step(0.5);
  gainSlider_->value(config_.inputGainDb);
  gainSlider_->tooltip("Guadagno software dell'ingresso (0 dB = invariato)");
  gainSlider_->callback([](Fl_Widget* w, void* d) {
    auto* self = static_cast<MainWindow*>(d);
    double db = static_cast<Fl_Slider*>(w)->value();
    self->config_.inputGainDb = db;
    self->engine_.setGainDb(db);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+.1f dB", db);
    self->gainLabel_->copy_label(buf);
    self->scheduleSave();
  }, this);

  gainLabel_ = new Fl_Box(W - 95, 152, 83, 26);
  gainLabel_->box(FL_THIN_DOWN_BOX);
  gainLabel_->labelfont(FL_COURIER);
  gainLabel_->labelsize(13);

  recordButton_ = new Fl_Button(12, 192, 330, 50);
  recordButton_->labelsize(17);
  recordButton_->labelfont(FL_HELVETICA_BOLD);
  recordButton_->callback([](Fl_Widget*, void* d) {
    auto* self = static_cast<MainWindow*>(d);
    if (self->uiRecording_) self->stopRecording();
    else self->startRecording();
  }, this);

  settingsButton_ = new Fl_Button(W - 182, 192, 170, 50, "Impostazioni...");
  settingsButton_->labelsize(14);
  settingsButton_->callback([](Fl_Widget*, void* d) {
    static_cast<MainWindow*>(d)->openSettings();
  }, this);

  statusBox_ = new Fl_Box(12, 252, W - 24, 30);
  statusBox_->box(FL_THIN_DOWN_BOX);
  statusBox_->labelsize(12);
  statusBox_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

  end();
  size_range(W, h(), W, h());

  callback([](Fl_Widget*, void* d) {
    // Esc non chiude la finestra: evita interruzioni accidentali della registrazione.
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
    static_cast<MainWindow*>(d)->requestClose();
  }, this);

  gainSlider_->do_callback();
  updateRecordButton();
}

MainWindow::~MainWindow() {
  Fl::remove_timeout(onTimer, this);
  Fl::remove_timeout(onDeferredSave, this);
}

void MainWindow::startup(bool startRecordingNow, bool startMinimized) {
  TrayIcon::Actions actions;
  actions.showWindow = [this] { showWindow(); };
  actions.toggleRecording = [this] {
    if (uiRecording_) stopRecording();
    else startRecording();
  };
  actions.quit = [this] { quit(); };
  tray_.create(actions);
  updateTitle();

  populateDevices(config_.defaultDevice);
  std::string error;
  if (!engine_.openDevice(config_.defaultDevice, config_.mp3.sampleRate, error))
    setStatus(error, true);
  else
    setStatus("Pronto.");

  lastTick_ = std::chrono::steady_clock::now();
  lastReopenAttempt_ = lastTick_;
  Fl::add_timeout(kTimerInterval, onTimer, this);

  if (!startMinimized) {
    show();
  } else if (!tray_.available()) {
    // Nessuna barra di sistema disponibile: riduce a icona nella barra delle applicazioni.
    show();
    iconize();
  }

  if (startRecordingNow) startRecording();
}

void MainWindow::populateDevices(const std::string& select) {
  devices_ = engine_.inputDevices();
  deviceChoice_->clear();
  std::string def = engine_.systemDefaultDeviceName();
  addMenuItemLiteral(deviceChoice_,
                     def.empty() ? "Predefinita di sistema" : "Predefinita di sistema (" + def + ")");
  int sel = 0;
  for (size_t i = 0; i < devices_.size(); ++i) {
    addMenuItemLiteral(deviceChoice_, devices_[i]);
    if (!select.empty() && devices_[i] == select) sel = static_cast<int>(i) + 1;
  }
  if (sel == 0 && !select.empty()) {  // scheda richiesta non presente al momento
    devices_.push_back(select);
    sel = addMenuItemLiteral(deviceChoice_, select + " (non disponibile)");
  }
  deviceChoice_->value(sel);
  deviceChoice_->redraw();
}

void MainWindow::selectDevice(const std::string& name) {
  if (uiRecording_) return;
  std::string error;
  meter_->reset();
  if (engine_.openDevice(name, config_.mp3.sampleRate, error))
    setStatus("Ingresso: " + (name.empty() ? std::string("predefinito di sistema") : name));
  else
    setStatus(error, true);
}

void MainWindow::startRecording() {
  if (uiRecording_) return;
  RecordingSettings s;
  s.mp3 = config_.mp3;
  s.outputDir = config_.outputDir;
  s.folderFormat = config_.folderFormat;
  s.fileFormat = config_.fileFormat;
  std::string error;
  if (!engine_.startRecording(s, error)) {
    setStatus("Impossibile avviare la registrazione: " + error, true);
    return;
  }
  uiRecording_ = true;
  lastShownSecond_ = -1;
  updateRecordButton();
}

void MainWindow::stopRecording() {
  if (!uiRecording_) return;
  engine_.stopRecording();
  uiRecording_ = false;
  updateRecordButton();
  setStatus("Registrazione interrotta.");
}

void MainWindow::updateRecordButton() {
  if (uiRecording_) {
    recordButton_->label("@square   Ferma registrazione");
    recordButton_->color(kRecordRed);
    recordButton_->labelcolor(FL_WHITE);
    deviceChoice_->deactivate();
    refreshButton_->deactivate();
    tray_.setRecording(true);
  } else {
    recordButton_->label("@circle   Avvia registrazione");
    recordButton_->color(FL_BACKGROUND_COLOR);
    recordButton_->labelcolor(kRecordRed);
    deviceChoice_->activate();
    refreshButton_->activate();
    tray_.setRecording(false);
  }
  updateTitle();
  recordButton_->redraw();
}

void MainWindow::updateTitle() {
  const std::string title = config_.displayTitle();
  // Durante la registrazione il titolo è preceduto da "● REC - ".
  const std::string text = uiRecording_ ? "\xE2\x97\x8F REC - " + title : title;
  if (!label() || text != label()) copy_label(text.c_str());
  tray_.setTitle(title);
  fl_message_title_default(title.c_str());
}

void MainWindow::setStatus(const std::string& text, bool error) {
  statusText_ = " " + text;
  statusBox_->label(statusText_.c_str());
  statusBox_->labelcolor(error ? kRecordRed : FL_FOREGROUND_COLOR);
  statusBox_->redraw();
}

void MainWindow::tick() {
  auto now = std::chrono::steady_clock::now();
  double dt = std::chrono::duration<double>(now - lastTick_).count();
  lastTick_ = now;

  float l = 0.0f, r = 0.0f;
  engine_.takePeaks(l, r);
  meter_->update(l, r, dt);

  // Scheda scollegata: nuovo tentativo ogni 2 secondi (anche durante la registrazione).
  if (engine_.deviceLost() && now - lastReopenAttempt_ > std::chrono::seconds(2)) {
    lastReopenAttempt_ = now;
    std::string error;
    if (engine_.reopenDevice(error))
      setStatus(uiRecording_ ? "Scheda audio ricollegata." : "Scheda audio ricollegata. Pronto.");
    else
      setStatus("Scheda audio non disponibile, nuovo tentativo in corso...", true);
  }

  if (uiRecording_) {
    if (engine_.hasFailed()) {
      std::string error = engine_.takeError();
      engine_.stopRecording();
      uiRecording_ = false;
      updateRecordButton();
      setStatus("Registrazione interrotta: " + error, true);
    } else if (!engine_.deviceLost()) {
      long secs = static_cast<long>(std::chrono::duration_cast<std::chrono::seconds>(
                                        now - engine_.recordingStart())
                                        .count());
      if (secs != lastShownSecond_) {
        lastShownSecond_ = secs;
        std::string text = formatElapsed(secs) + "   " + engine_.currentFile();
        if (engine_.droppedFrames() > 0)
          text += "   (campioni persi: " + std::to_string(engine_.droppedFrames()) + ")";
        setStatus(text);
      }
    }
  }
}

void MainWindow::onTimer(void* data) {
  auto* self = static_cast<MainWindow*>(data);
  self->tick();
  Fl::repeat_timeout(kTimerInterval, onTimer, data);
}

void MainWindow::saveConfig() {
  if (!config_.save(paths::configFilePath()))
    setStatus("Impossibile salvare la configurazione in " + paths::configFilePath(), true);
}

void MainWindow::scheduleSave() {
  Fl::remove_timeout(onDeferredSave, this);
  Fl::add_timeout(1.0, onDeferredSave, this);
}

void MainWindow::onDeferredSave(void* data) { static_cast<MainWindow*>(data)->saveConfig(); }

void MainWindow::openSettings() {
  AppConfig edited = config_;
  if (!showSettingsDialog(edited, engine_.inputDevices(), uiRecording_)) return;

  const bool bootChanged = edited.startAtBoot != config_.startAtBoot;
  const bool deviceChanged = edited.defaultDevice != config_.defaultDevice;
  const bool rateChanged = edited.mp3.sampleRate != config_.mp3.sampleRate;
  edited.inputGainDb = config_.inputGainDb;
  config_ = edited;
  saveConfig();
  updateTitle();

  std::string error;
  if (!autostart::setEnabled(config_.startWithSystem, error)) {
    fl_alert("Avvio automatico: %s", error.c_str());
  }
#ifdef _WIN32
  if (bootChanged) {
    error.clear();
    if (!bootTask::setEnabled(config_.startAtBoot, shown() ? fl_xid(this) : nullptr, error)) {
      config_.startAtBoot = !config_.startAtBoot;  // l'attività non è cambiata
      saveConfig();
      fl_alert("Registrazione all'accensione del PC: %s", error.c_str());
    }
  }
#else
  (void)bootChanged;
#endif

  if (!uiRecording_) {
    if (deviceChanged) {
      populateDevices(config_.defaultDevice);
      selectDevice(config_.defaultDevice);
    } else if (rateChanged) {
      selectDevice(engine_.requestedDevice());
    } else {
      setStatus("Impostazioni salvate.");
    }
  } else {
    setStatus("Impostazioni salvate (applicate alla prossima registrazione).");
  }
}

void MainWindow::requestClose() {
  // Con l'icona nella barra di sistema la chiusura nasconde solo la finestra:
  // la registrazione continua e si esce dal menu dell'icona.
  if (config_.closeToTray && tray_.available()) {
    hide();
    return;
  }
  quit();
}

void MainWindow::showWindow() {
  show();  // mostra la finestra nascosta o la ripristina se ridotta a icona
}

void MainWindow::quit() {
  if (uiRecording_) {
    int choice = fl_choice("La registrazione è in corso.\nVuoi interromperla e uscire?",
                           "Annulla", "Interrompi ed esci", nullptr);
    if (choice != 1) return;
    stopRecording();
  }
  Fl::remove_timeout(onDeferredSave, this);
  saveConfig();
  quitRequested_ = true;
  tray_.destroy();
  hide();
}
