// Utilità per percorsi, cartelle e formati dei nomi file.
// Tutte le stringhe sono UTF-8 (anche su Windows).
#pragma once

#include <ctime>
#include <string>

namespace paths {

// Percorso completo dell'eseguibile in esecuzione.
std::string executablePath();

// Cartella "del programma": quella che contiene l'eseguibile.
// Su macOS, se l'eseguibile è dentro un bundle .app, è la cartella che contiene il bundle.
std::string programDir();

// Percorso del file di configurazione (nella cartella del programma).
std::string configFilePath();

// Identificativo stabile di una cartella: 16 cifre esadecimali ricavate dal percorso
// normalizzato (su Windows senza distinzione tra maiuscole e minuscole). Distingue le copie
// del programma in cartelle diverse (istanza unica, voci di avvio automatico).
std::string folderKey(const std::string& dir);

// Cartella home dell'utente.
std::string homeDir();

std::string join(const std::string& a, const std::string& b);

// Crea la cartella e tutte quelle intermedie. Restituisce true se esiste al termine.
bool makeDirs(const std::string& path);

bool exists(const std::string& path);

// Ora locale thread-safe.
std::tm localTime(std::time_t t);

// Espande i segnaposto del formato:
//   %Y anno (4 cifre)   %y anno (2 cifre)   %M mese   %D giorno
//   %h ora (00-23)      %m minuti            %s secondi
//   %% carattere '%'
std::string expandFormat(const std::string& format, const std::tm& t);

// Cartella giornaliera relativa (il formato può contenere '/' per sottocartelle).
std::string expandFolderFormat(const std::string& format, const std::tm& t);

// Nome del file (senza separatori di cartella) con estensione .mp3 garantita.
std::string expandFileFormat(const std::string& format, const std::tm& t);

// Se il file esiste già, aggiunge _1, _2, ... prima dell'estensione.
std::string uniquePath(const std::string& path);

}  // namespace paths
