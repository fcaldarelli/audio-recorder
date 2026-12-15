// Finestra principale: scelta ingresso, VU meter, livello di ingresso, avvio/arresto.
#pragma once

#include "app_config.h"
#include "audio_engine.h"
#include "tray_icon.h"

#include <FL/Fl_Double_Window.H>

#include <chrono>
#include <string>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Choice;
class Fl_Slider;
class VuMeter;

class MainWindow : public Fl_Double_Window {
 public:
  MainWindow(AudioEngine& engine, AppConfig& config);
  ~MainWindow() override;

  // Crea l'icona nella barra di sistema, apre la scheda predefinita, mostra la finestra
  // (o solo l'icona se startMinimized) e avvia il timer dell'interfaccia.
  void startup(bool startRecordingNow, bool startMinimized);

  // True quando l'utente ha chiesto di uscire dal programma.
  bool quitRequested() const { return quitRequested_; }

 private:
  void populateDevices(const std::string& select);
  void selectDevice(const std::string& name);
  void startRecording();
  void stopRecording();
  void updateRecordButton();
  void updateTitle();  // titolo della finestra e tooltip dell'icona (da config_.windowTitle)
  void setStatus(const std::string& text, bool error = false);
  void tick();
  void saveConfig();
  void scheduleSave();
  void openSettings();
  void requestClose();
  void showWindow();
  void quit();

  static void onTimer(void* data);
  static void onDeferredSave(void* data);

  AudioEngine& engine_;
  AppConfig& config_;

  Fl_Choice* deviceChoice_ = nullptr;
  Fl_Button* refreshButton_ = nullptr;
  VuMeter* meter_ = nullptr;
  Fl_Slider* gainSlider_ = nullptr;
  Fl_Box* gainLabel_ = nullptr;
  Fl_Button* recordButton_ = nullptr;
  Fl_Button* settingsButton_ = nullptr;
  Fl_Box* statusBox_ = nullptr;

  std::vector<std::string> devices_;  // indice menu-1 -> nome scheda (0 = predefinita)
  bool uiRecording_ = false;
  bool quitRequested_ = false;
  TrayIcon tray_;
  std::string statusText_;
  std::chrono::steady_clock::time_point lastTick_;
  std::chrono::steady_clock::time_point lastReopenAttempt_;
  long lastShownSecond_ = -1;
};
