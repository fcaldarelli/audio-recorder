#pragma once

#include <string>

// Impedisce di avviare due istanze del programma dalla stessa cartella.
// Istanze avviate da cartelle diverse sono indipendenti (ognuna ha la propria configurazione).
// Il blocco resta attivo finché l'oggetto esiste e viene rilasciato dal sistema anche se il
// processo termina in modo anomalo.
//
// Su Windows il blocco può essere tenuto da un'istanza in background (avviata all'accensione
// del PC, vedi boot_task.h): in quel caso acquire() le chiede di cedere il blocco e lo prende.
class SingleInstance {
 public:
  SingleInstance() = default;
  ~SingleInstance();
  SingleInstance(const SingleInstance&) = delete;
  SingleInstance& operator=(const SingleInstance&) = delete;

  // Restituisce false se un'altra istanza è già in esecuzione dalla cartella indicata.
  // In caso di errori imprevisti restituisce true (meglio avviarsi che bloccare il programma).
  bool acquire(const std::string& dir);

  // True se acquire() ha preso il blocco da un'istanza in background che stava registrando.
  bool tookOverFromBackground() const { return tookOver_; }

 private:
  bool tookOver_ = false;
#ifdef _WIN32
  void* mutex_ = nullptr;
#else
  int fd_ = -1;
#endif
};

#ifdef _WIN32
// Lato istanza in background: attende il proprio turno, registra finché un'istanza
// interattiva non chiede il blocco, poi lo cede e torna in attesa.
class BackgroundLock {
 public:
  BackgroundLock() = default;
  ~BackgroundLock();
  BackgroundLock(const BackgroundLock&) = delete;
  BackgroundLock& operator=(const BackgroundLock&) = delete;

  bool init(const std::string& dir, std::string& error);
  // Blocca finché il blocco della cartella è libero, poi lo prende.
  void waitForTurn();
  // Attende fino a timeoutMs: true se un'istanza interattiva chiede di subentrare.
  bool yieldRequested(unsigned timeoutMs);
  // Cede il blocco all'istanza interattiva.
  void yield();

 private:
  void* mutex_ = nullptr;
  void* active_ = nullptr;    // evento: istanza in background attiva (tiene il blocco)
  void* yieldReq_ = nullptr;  // evento: richiesta di cedere il blocco
  bool owned_ = false;
};
#endif
