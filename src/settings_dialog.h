// Finestra di configurazione (modale).
#pragma once

#include "app_config.h"

#include <string>
#include <vector>

// Mostra la finestra; se l'utente salva, aggiorna config e restituisce true.
bool showSettingsDialog(AppConfig& config, const std::vector<std::string>& devices,
                        bool recording);

// Aggiunge una voce a un menu FLTK senza interpretare '/', '&', '_' nel nome.
class Fl_Menu_;
int addMenuItemLiteral(Fl_Menu_* menu, const std::string& text);
