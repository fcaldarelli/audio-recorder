// Avvio all'accensione del PC anche senza accesso utente (solo Windows).
//
// Un'attività pianificata di Windows (una per cartella del programma, account SYSTEM, trigger
// "all'avvio del sistema") lancia il programma con --background: senza finestra né icona,
// registra con la configurazione della cartella. Quando un utente avvia il programma (anche
// dall'avvio automatico all'accesso) l'istanza interattiva subentra: quella in background
// chiude il file, cede la scheda audio e resta in attesa; quando l'istanza interattiva termina
// (uscita dal programma o disconnessione dell'utente) riprende a registrare.
#pragma once

#include <string>

namespace bootTask {

constexpr const char* kBackgroundArgument = "--background";
// Uso interno: il programma rilancia se stesso con privilegi di amministratore per creare o
// eliminare l'attività pianificata ("--boot-task install" / "--boot-task remove").
constexpr const char* kHelperArgument = "--boot-task";

#ifdef _WIN32
// Crea o elimina l'attività pianificata. Chiede la conferma di amministratore (UAC).
// owner: finestra proprietaria della richiesta UAC (HWND, può essere nullptr).
bool setEnabled(bool enabled, void* owner, std::string& error);

// Esegue l'azione dell'helper elevato. Restituisce il codice di uscita del processo.
int runHelper(const std::string& action);

// Ciclo dell'istanza in background: non termina (l'attività la arresta).
int runBackground();
#endif

}  // namespace bootTask
