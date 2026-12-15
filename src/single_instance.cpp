#include "single_instance.h"

#include "paths.h"

#ifdef _WIN32

// Windows: oggetti con nome nel namespace "Global\" (validi tra sessioni diverse, compresa la
// sessione 0 dei processi avviati all'accensione), ricavati dal percorso della cartella:
//   <base>-lock    mutex: chi lo possiede è l'istanza attiva per la cartella
//   <base>-active  evento manuale: attivo mentre il mutex è dell'istanza in background
//   <base>-yield   evento automatico: un'istanza interattiva chiede di subentrare
// L'istanza in background gira come SYSTEM: gli oggetti hanno un descrittore di sicurezza che
// li rende accessibili anche agli utenti autenticati.

#include <windows.h>
#include <sddl.h>

namespace {

constexpr DWORD kTakeOverTimeoutMs = 20000;

std::wstring objectName(const std::string& dir, const wchar_t* suffix) {
  std::string key = paths::folderKey(dir);
  return L"Global\\AudioRecorder-" + std::wstring(key.begin(), key.end()) + suffix;
}

// SYSTEM, amministratori e utenti autenticati: accesso completo.
class OpenSecurity {
 public:
  OpenSecurity() {
    sa_.nLength = sizeof(sa_);
    sa_.bInheritHandle = FALSE;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;AU)", SDDL_REVISION_1, &sd_, nullptr))
      sa_.lpSecurityDescriptor = sd_;
  }
  ~OpenSecurity() {
    if (sd_) LocalFree(sd_);
  }
  SECURITY_ATTRIBUTES* get() { return &sa_; }

 private:
  SECURITY_ATTRIBUTES sa_{};
  PSECURITY_DESCRIPTOR sd_ = nullptr;
};

bool owns(DWORD waitResult) { return waitResult == WAIT_OBJECT_0 || waitResult == WAIT_ABANDONED; }

}  // namespace

bool SingleInstance::acquire(const std::string& dir) {
  OpenSecurity sec;
  HANDLE m = CreateMutexW(sec.get(), FALSE, objectName(dir, L"-lock").c_str());
  if (!m) return GetLastError() != ERROR_ACCESS_DENIED;  // inaccessibile: istanza già attiva
  mutex_ = m;
  if (owns(WaitForSingleObject(m, 0))) return true;

  // Blocco occupato: se è di un'istanza in background, le chiediamo di cedere.
  HANDLE active = OpenEventW(SYNCHRONIZE, FALSE, objectName(dir, L"-active").c_str());
  bool background = active && WaitForSingleObject(active, 0) == WAIT_OBJECT_0;
  if (active) CloseHandle(active);
  if (background) {
    HANDLE yieldReq = OpenEventW(EVENT_MODIFY_STATE, FALSE, objectName(dir, L"-yield").c_str());
    if (yieldReq) {
      SetEvent(yieldReq);
      CloseHandle(yieldReq);
      if (owns(WaitForSingleObject(m, kTakeOverTimeoutMs))) {
        tookOver_ = true;
        return true;
      }
    }
  }
  CloseHandle(m);
  mutex_ = nullptr;
  return false;
}

SingleInstance::~SingleInstance() {
  if (mutex_) {
    ReleaseMutex(static_cast<HANDLE>(mutex_));
    CloseHandle(static_cast<HANDLE>(mutex_));
  }
}

bool BackgroundLock::init(const std::string& dir, std::string& error) {
  OpenSecurity sec;
  mutex_ = CreateMutexW(sec.get(), FALSE, objectName(dir, L"-lock").c_str());
  active_ = CreateEventW(sec.get(), TRUE, FALSE, objectName(dir, L"-active").c_str());
  yieldReq_ = CreateEventW(sec.get(), FALSE, FALSE, objectName(dir, L"-yield").c_str());
  if (!mutex_ || !active_ || !yieldReq_) {
    error = "Impossibile creare gli oggetti di sincronizzazione (errore " +
            std::to_string(GetLastError()) + ")";
    return false;
  }
  return true;
}

void BackgroundLock::waitForTurn() {
  if (owned_) return;
  while (!owns(WaitForSingleObject(static_cast<HANDLE>(mutex_), INFINITE))) Sleep(1000);
  owned_ = true;
  ResetEvent(static_cast<HANDLE>(yieldReq_));  // richieste arrivate mentre eravamo in attesa
  SetEvent(static_cast<HANDLE>(active_));
}

bool BackgroundLock::yieldRequested(unsigned timeoutMs) {
  return WaitForSingleObject(static_cast<HANDLE>(yieldReq_), timeoutMs) == WAIT_OBJECT_0;
}

void BackgroundLock::yield() {
  if (!owned_) return;
  ResetEvent(static_cast<HANDLE>(active_));
  ReleaseMutex(static_cast<HANDLE>(mutex_));
  owned_ = false;
}

BackgroundLock::~BackgroundLock() {
  yield();
  if (mutex_) CloseHandle(static_cast<HANDLE>(mutex_));
  if (active_) CloseHandle(static_cast<HANDLE>(active_));
  if (yieldReq_) CloseHandle(static_cast<HANDLE>(yieldReq_));
}

#else  // macOS / Linux

// flock() sulla cartella stessa: nessun file aggiuntivo, e il blocco è rilasciato dal kernel
// alla chiusura del descrittore o alla terminazione del processo (anche in caso di crash).
// Il percorso è già risolto (realpath / /proc/self/exe), quindi link simbolici e percorsi
// diversi verso la stessa cartella puntano allo stesso blocco.

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

bool SingleInstance::acquire(const std::string& dir) {
  int fd = open(dir.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return true;
  if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
    bool busy = (errno == EWOULDBLOCK);
    close(fd);
    return !busy;
  }
  fd_ = fd;
  return true;
}

SingleInstance::~SingleInstance() {
  if (fd_ >= 0) close(fd_);
}

#endif
