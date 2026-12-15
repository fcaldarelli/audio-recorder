#pragma once

#include <string>

class Fl_Window;

// Mostra il dialogo nativo di scelta di una cartella.
// owner: finestra proprietaria del dialogo (può essere nullptr).
// initialDir: cartella selezionata all'apertura (UTF-8, può essere vuota).
// Restituisce true e imposta result (UTF-8) se l'utente ha scelto una cartella.
bool pickFolder(Fl_Window* owner, const std::string& title, const std::string& initialDir,
                std::string& result);
