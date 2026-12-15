// Avvio automatico del programma all'accesso dell'utente al sistema.
//   Windows: HKCU\Software\Microsoft\Windows\CurrentVersion\Run
//   macOS:   ~/Library/LaunchAgents/<id>.plist
//   Linux:   ~/.config/autostart/<id>.desktop  (standard XDG)
// La voce è distinta per ogni cartella del programma, così più copie in cartelle diverse
// possono avviarsi tutte con il sistema.
// Il programma viene lanciato con l'argomento --autostart, che avvia subito la registrazione.
#pragma once

#include <string>

namespace autostart {

constexpr const char* kArgument = "--autostart";

// Abilita/disabilita l'avvio automatico. In caso di errore restituisce false e valorizza error.
bool setEnabled(bool enabled, std::string& error);

bool isEnabled();

}  // namespace autostart
