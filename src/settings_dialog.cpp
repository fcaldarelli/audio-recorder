#include "settings_dialog.h"

#include "folder_picker.h"
#include "paths.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <ctime>
#include <memory>

int addMenuItemLiteral(Fl_Menu_* menu, const std::string& text) {
  // replace() non interpreta i caratteri speciali di add(); '&' va raddoppiato per il disegno.
  std::string label;
  for (char c : text) {
    if (c == '&') label += '&';
    label += c;
  }
  int idx = menu->add("x");
  menu->replace(idx, label.c_str());
  return idx;
}

namespace {

const int kBitrates[] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
const int kSampleRates[] = {22050, 32000, 44100, 48000};

class SettingsDialog {
 public:
  SettingsDialog(AppConfig& cfg, const std::vector<std::string>& devices, bool recording)
      : cfg_(cfg), devices_(devices) {
    const int W = 600, LX = 210, FW = 370;
    win_.reset(new Fl_Double_Window(W, 640, "Impostazioni"));
    win_->set_modal();

    int y = 12;
    section(y, "Generale");
    title_ = new Fl_Input(LX, y, FW, 25, "Titolo finestra e icona:");
    title_->value(cfg_.windowTitle.c_str());
    title_->tooltip(
        "Titolo della finestra e del tooltip dell'icona nella barra di sistema.\n"
        "Utile per distinguere più copie del programma. Vuoto = AudioRecorder.");
    y += 38;

    section(y, "Ingresso audio");
    device_ = new Fl_Choice(LX, y, FW, 25, "Scheda audio predefinita:");
    addMenuItemLiteral(device_, "Predefinita di sistema");
    int sel = 0;
    for (size_t i = 0; i < devices_.size(); ++i) {
      addMenuItemLiteral(device_, devices_[i]);
      if (devices_[i] == cfg_.defaultDevice) sel = static_cast<int>(i) + 1;
    }
    if (sel == 0 && !cfg_.defaultDevice.empty()) {  // scheda salvata ma ora non collegata
      devices_.push_back(cfg_.defaultDevice);
      sel = addMenuItemLiteral(device_, cfg_.defaultDevice + " (non disponibile)");
    }
    device_->value(sel);
    y += 38;

    section(y, "Codifica MP3");
    mode_ = new Fl_Choice(LX, y, FW, 25, "Modalità bitrate:");
    mode_->add("CBR - bitrate costante|ABR - bitrate medio|VBR - bitrate variabile");
    mode_->value(cfg_.mp3.mode == EncodeMode::CBR ? 0 : cfg_.mp3.mode == EncodeMode::ABR ? 1 : 2);
    mode_->callback(onModeChanged, this);
    y += 32;

    bitrate_ = new Fl_Choice(LX, y, 140, 25, "Bitrate (kbps):");
    int bsel = 10;
    for (size_t i = 0; i < sizeof(kBitrates) / sizeof(kBitrates[0]); ++i) {
      bitrate_->add(std::to_string(kBitrates[i]).c_str());
      if (kBitrates[i] == cfg_.mp3.bitrateKbps) bsel = static_cast<int>(i);
    }
    bitrate_->value(bsel);
    y += 32;

    vbrQuality_ = new Fl_Choice(LX, y, 140, 25, "Qualità VBR:");
    for (int q = 0; q <= 9; ++q) {
      std::string l = std::to_string(q);
      if (q == 0) l += " (massima)";
      if (q == 2) l += " (~190 kbps)";
      if (q == 4) l += " (~165 kbps)";
      if (q == 9) l += " (minima)";
      addMenuItemLiteral(vbrQuality_, l);
    }
    vbrQuality_->value(cfg_.mp3.vbrQuality);
    y += 32;

    sampleRate_ = new Fl_Choice(LX, y, 140, 25, "Frequenza (Hz):");
    int ssel = 2;
    for (size_t i = 0; i < sizeof(kSampleRates) / sizeof(kSampleRates[0]); ++i) {
      sampleRate_->add(std::to_string(kSampleRates[i]).c_str());
      if (kSampleRates[i] == cfg_.mp3.sampleRate) ssel = static_cast<int>(i);
    }
    sampleRate_->value(ssel);
    y += 32;

    channels_ = new Fl_Choice(LX, y, 140, 25, "Canali:");
    channels_->add("Stereo|Joint stereo|Mono");
    channels_->value(cfg_.mp3.channels == ChannelMode::Stereo        ? 0
                     : cfg_.mp3.channels == ChannelMode::JointStereo ? 1
                                                                      : 2);
    y += 32;

    algorithm_ = new Fl_Choice(LX, y, 220, 25, "Qualità algoritmo:");
    for (int q = 0; q <= 9; ++q) {
      std::string l = std::to_string(q);
      if (q == 0) l += " (migliore, lento)";
      if (q == 2) l += " (consigliato)";
      if (q == 5) l += " (normale)";
      if (q == 7) l += " (veloce)";
      if (q == 9) l += " (più veloce)";
      addMenuItemLiteral(algorithm_, l);
    }
    algorithm_->value(cfg_.mp3.algorithmQuality);
    y += 38;

    section(y, "Destinazione");
    outputDir_ = new Fl_Input(LX, y, FW - 90, 25, "Cartella registrazioni:");
    outputDir_->value(cfg_.outputDir.c_str());
    outputDir_->when(FL_WHEN_CHANGED);
    outputDir_->callback(onFormatChanged, this);
    auto* browse = new Fl_Button(LX + FW - 85, y, 85, 25, "Sfoglia...");
    browse->callback(onBrowse, this);
    y += 32;

    folderFormat_ = new Fl_Input(LX, y, FW, 25, "Formato cartella giornaliera:");
    folderFormat_->value(cfg_.folderFormat.c_str());
    folderFormat_->when(FL_WHEN_CHANGED);
    folderFormat_->callback(onFormatChanged, this);
    y += 32;

    fileFormat_ = new Fl_Input(LX, y, FW, 25, "Formato nome file:");
    fileFormat_->value(cfg_.fileFormat.c_str());
    fileFormat_->when(FL_WHEN_CHANGED);
    fileFormat_->callback(onFormatChanged, this);
    y += 30;

    auto* legend = new Fl_Box(LX, y, FW, 34,
                              "%Y anno  %y anno (2 cifre)  %M mese  %D giorno\n"
                              "%h ora  %m minuti  %s secondi  %% simbolo %   ( / = sottocartella)");
    legend->labelsize(11);
    legend->labelcolor(fl_rgb_color(90, 90, 90));
    legend->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_TOP);
    y += 38;

    preview_ = new Fl_Box(LX, y, FW, 28);
    preview_->label("Esempio:");
    preview_->labelsize(12);
    preview_->align(FL_ALIGN_LEFT);
    preview_->box(FL_THIN_DOWN_BOX);
    preview_->color(fl_rgb_color(245, 245, 245));
    previewText_ = new Fl_Box(LX + 4, y + 2, FW - 8, 24);
    previewText_->labelsize(11);
    previewText_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    y += 40;

    section(y, "Avvio");
    autoRecord_ = new Fl_Check_Button(LX - 4, y, FW, 25,
                                      "Avvia la registrazione all'apertura del programma");
    autoRecord_->value(cfg_.autoRecord ? 1 : 0);
    y += 28;
    startWithSystem_ =
        new Fl_Check_Button(LX - 4, y, FW, 25, "Avvia con il sistema e inizia a registrare");
    startWithSystem_->value(cfg_.startWithSystem ? 1 : 0);
    y += 28;
#ifdef _WIN32
    startAtBoot_ = new Fl_Check_Button(LX - 4, y, FW, 25,
                                       "Registra all'accensione del PC anche senza accesso");
    startAtBoot_->value(cfg_.startAtBoot ? 1 : 0);
    startAtBoot_->tooltip(
        "Un'attività pianificata avvia il programma in background all'accensione del PC\n"
        "(senza finestra né icona) e registra finché un utente non apre il programma.\n"
        "Richiede i permessi di amministratore.");
    y += 28;
#endif
    startMinimized_ =
        new Fl_Check_Button(LX - 4, y, FW, 25, "Avvia ridotto a icona nella barra di sistema");
    startMinimized_->value(cfg_.startMinimized ? 1 : 0);
    y += 28;
    closeToTray_ = new Fl_Check_Button(LX - 4, y, FW, 25,
                                       "Chiudendo la finestra resta nella barra di sistema");
    closeToTray_->value(cfg_.closeToTray ? 1 : 0);
    y += 38;

    if (recording) {
      auto* note = new Fl_Box(10, y, W - 20, 20,
                              "Registrazione in corso: le modifiche alla codifica e alla "
                              "destinazione saranno applicate alla prossima registrazione.");
      note->labelsize(11);
      note->labelcolor(fl_rgb_color(160, 60, 0));
      note->align(FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
      y += 26;
    }

    auto* cancel = new Fl_Button(W - 210, y, 95, 30, "Annulla");
    cancel->callback(onCancel, this);
    auto* save = new Fl_Return_Button(W - 105, y, 95, 30, "Salva");
    save->callback(onSave, this);
    y += 42;

    win_->size(W, y);
    win_->end();
    // Centrata nell'area utile dello schermo (esclusa la barra delle applicazioni).
    int sx, sy, sw, sh;
    Fl::screen_work_area(sx, sy, sw, sh);
    win_->position(sx + (sw - W) / 2, sy + std::max(0, (sh - y) / 2 - 15));
    updateModeWidgets();
    updatePreview();
  }

  bool run() {
    win_->show();
    while (win_->shown()) Fl::wait();
    return saved_;
  }

 private:
  void section(int& y, const char* title) {
    auto* b = new Fl_Box(10, y, 300, 20, title);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelsize(13);
    b->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    y += 24;
  }

  void updateModeWidgets() {
    if (mode_->value() == 2) {
      bitrate_->deactivate();
      vbrQuality_->activate();
    } else {
      bitrate_->activate();
      vbrQuality_->deactivate();
    }
  }

  void updatePreview() {
    std::tm t = paths::localTime(std::time(nullptr));
    std::string base = outputDir_->value();
    if (base.empty()) base = paths::join(paths::programDir(), "recordings");
    std::string path = paths::join(paths::join(base, paths::expandFolderFormat(
                                                         folderFormat_->value(), t)),
                                   paths::expandFileFormat(fileFormat_->value(), t));
    previewText_->copy_tooltip(path.c_str());
    // Se il percorso è troppo lungo lo accorcia dall'inizio: il nome del file resta visibile.
    fl_font(previewText_->labelfont(), previewText_->labelsize());
    const double maxW = previewText_->w() - 6;
    std::string shown = path;
    if (fl_width(shown.c_str()) > maxW) {
      const std::string ell = "\xE2\x80\xA6";  // "…"
      size_t cut = 0;
      while (cut < path.size()) {
        do { ++cut; } while (cut < path.size() && (path[cut] & 0xC0) == 0x80);  // UTF-8
        shown = ell + path.substr(cut);
        if (fl_width(shown.c_str()) <= maxW) break;
      }
    }
    previewText_->copy_label(shown.c_str());
    preview_->redraw();
  }

  void save() {
    std::string title = title_->value();
    // Niente spazi iniziali/finali (il file di configurazione li rimuove comunque).
    title.erase(0, title.find_first_not_of(" \t"));
    title.erase(title.find_last_not_of(" \t") + 1);
    cfg_.windowTitle = title;
    int d = device_->value();
    cfg_.defaultDevice = d <= 0 ? std::string() : devices_[static_cast<size_t>(d - 1)];
    int m = mode_->value();
    cfg_.mp3.mode = m == 0 ? EncodeMode::CBR : m == 1 ? EncodeMode::ABR : EncodeMode::VBR;
    cfg_.mp3.bitrateKbps = kBitrates[bitrate_->value()];
    cfg_.mp3.vbrQuality = vbrQuality_->value();
    cfg_.mp3.sampleRate = kSampleRates[sampleRate_->value()];
    int c = channels_->value();
    cfg_.mp3.channels = c == 0 ? ChannelMode::Stereo : c == 1 ? ChannelMode::JointStereo
                                                               : ChannelMode::Mono;
    cfg_.mp3.algorithmQuality = algorithm_->value();
    cfg_.outputDir = outputDir_->value();
    cfg_.folderFormat = folderFormat_->value();
    cfg_.fileFormat = fileFormat_->value();
    if (cfg_.fileFormat.empty()) cfg_.fileFormat = "%Y%M%D_%h%m%s.mp3";
    cfg_.autoRecord = autoRecord_->value() != 0;
    cfg_.startWithSystem = startWithSystem_->value() != 0;
    if (startAtBoot_) cfg_.startAtBoot = startAtBoot_->value() != 0;
    cfg_.startMinimized = startMinimized_->value() != 0;
    cfg_.closeToTray = closeToTray_->value() != 0;
    saved_ = true;
    win_->hide();
  }

  static void onModeChanged(Fl_Widget*, void* d) {
    static_cast<SettingsDialog*>(d)->updateModeWidgets();
  }
  static void onFormatChanged(Fl_Widget*, void* d) {
    static_cast<SettingsDialog*>(d)->updatePreview();
  }
  static void onBrowse(Fl_Widget*, void* d) {
    auto* self = static_cast<SettingsDialog*>(d);
    std::string folder;
    if (pickFolder(self->win_.get(), "Cartella di destinazione delle registrazioni",
                   self->outputDir_->value(), folder)) {
      self->outputDir_->value(folder.c_str());
      self->updatePreview();
    }
  }
  static void onCancel(Fl_Widget*, void* d) { static_cast<SettingsDialog*>(d)->win_->hide(); }
  static void onSave(Fl_Widget*, void* d) { static_cast<SettingsDialog*>(d)->save(); }

  AppConfig& cfg_;
  std::vector<std::string> devices_;
  bool saved_ = false;
  std::unique_ptr<Fl_Double_Window> win_;
  Fl_Choice* device_ = nullptr;
  Fl_Choice* mode_ = nullptr;
  Fl_Choice* bitrate_ = nullptr;
  Fl_Choice* vbrQuality_ = nullptr;
  Fl_Choice* sampleRate_ = nullptr;
  Fl_Choice* channels_ = nullptr;
  Fl_Choice* algorithm_ = nullptr;
  Fl_Input* title_ = nullptr;
  Fl_Input* outputDir_ = nullptr;
  Fl_Input* folderFormat_ = nullptr;
  Fl_Input* fileFormat_ = nullptr;
  Fl_Box* preview_ = nullptr;
  Fl_Box* previewText_ = nullptr;
  Fl_Check_Button* autoRecord_ = nullptr;
  Fl_Check_Button* startWithSystem_ = nullptr;
  Fl_Check_Button* startAtBoot_ = nullptr;  // solo Windows
  Fl_Check_Button* startMinimized_ = nullptr;
  Fl_Check_Button* closeToTray_ = nullptr;
};

}  // namespace

bool showSettingsDialog(AppConfig& config, const std::vector<std::string>& devices,
                        bool recording) {
  SettingsDialog dialog(config, devices, recording);
  return dialog.run();
}
