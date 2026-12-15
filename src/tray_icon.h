// Icona nella barra di sistema (system tray / area di notifica / barra dei menu).
//   Windows: Shell_NotifyIcon
//   macOS:   NSStatusItem
//   Linux:   protocollo XEmbed "System Tray" (X11): XFCE, KDE, MATE, Cinnamon, LXQt...
//            Su GNOME serve l'estensione "AppIndicator and KStatusNotifierItem Support".
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

class TrayIcon {
 public:
  struct Actions {
    std::function<void()> showWindow;
    std::function<void()> toggleRecording;
    std::function<void()> quit;
  };

  TrayIcon();
  ~TrayIcon();
  TrayIcon(const TrayIcon&) = delete;
  TrayIcon& operator=(const TrayIcon&) = delete;

  // Crea l'icona. Restituisce false se la piattaforma non offre una barra di sistema.
  bool create(const Actions& actions);
  void destroy();

  // True se l'icona è attualmente visibile nella barra di sistema.
  bool available() const;

  // Aggiorna icona, tooltip e voce di menu in base allo stato di registrazione.
  void setRecording(bool recording);

  // Titolo mostrato nel tooltip ("<titolo> - pronto" / "<titolo> - registrazione in corso").
  void setTitle(const std::string& title);

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

// Disegna l'icona (RGBA non premoltiplicato, size x size) in modo procedurale:
// pallino rosso durante la registrazione, grigio a riposo.
// monochrome: solo nero con alfa (immagine "template" della barra dei menu macOS).
std::vector<unsigned char> makeTrayIconRGBA(int size, bool recording, bool monochrome = false);
