// Avvio all'accensione del PC senza accesso utente (Windows): attività pianificata, helper
// elevato che la crea/elimina, ciclo di registrazione dell'istanza in background.
#include "boot_task.h"

#include "app_config.h"
#include "audio_engine.h"
#include "paths.h"
#include "single_instance.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <string>

namespace bootTask {

namespace {

std::wstring widen(const std::string& s) {
  int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring out(len > 0 ? len - 1 : 0, L'\0');
  if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], len);
  return out;
}

// Nome dell'attività: uno per cartella del programma.
std::wstring taskName() { return L"AudioRecorder-" + widen(paths::folderKey(paths::programDir())); }

std::wstring xmlEscape(const std::wstring& s) {
  std::wstring out;
  for (wchar_t c : s) {
    switch (c) {
      case L'&': out += L"&amp;"; break;
      case L'<': out += L"&lt;"; break;
      case L'>': out += L"&gt;"; break;
      case L'"': out += L"&quot;"; break;
      default:   out += c;
    }
  }
  return out;
}

// Definizione dell'attività (schema 1.2: Windows 7 e successivi).
//  - all'avvio del sistema, con 30 s di ritardo (servizi audio pronti), account SYSTEM;
//  - nessun limite di durata (il valore predefinito di schtasks è 3 giorni);
//  - nessuna sospensione a batteria o in idle, riavvio automatico se il processo termina.
std::wstring taskXml() {
  const std::wstring exe = xmlEscape(widen(paths::executablePath()));
  const std::wstring dir = xmlEscape(widen(paths::programDir()));
  return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
         L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
         L"  <RegistrationInfo>\r\n"
         L"    <Description>AudioRecorder: registrazione all'accensione del PC, anche senza "
         L"accesso utente (" + dir + L")</Description>\r\n"
         L"  </RegistrationInfo>\r\n"
         L"  <Triggers>\r\n"
         L"    <BootTrigger>\r\n"
         L"      <Enabled>true</Enabled>\r\n"
         L"      <Delay>PT30S</Delay>\r\n"
         L"    </BootTrigger>\r\n"
         L"  </Triggers>\r\n"
         L"  <Principals>\r\n"
         L"    <Principal id=\"Author\">\r\n"
         L"      <UserId>S-1-5-18</UserId>\r\n"
         L"      <RunLevel>HighestAvailable</RunLevel>\r\n"
         L"    </Principal>\r\n"
         L"  </Principals>\r\n"
         L"  <Settings>\r\n"
         L"    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\r\n"
         L"    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\r\n"
         L"    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\r\n"
         L"    <AllowHardTerminate>true</AllowHardTerminate>\r\n"
         L"    <StartWhenAvailable>false</StartWhenAvailable>\r\n"
         L"    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>\r\n"
         L"    <IdleSettings>\r\n"
         L"      <StopOnIdleEnd>false</StopOnIdleEnd>\r\n"
         L"      <RestartOnIdle>false</RestartOnIdle>\r\n"
         L"    </IdleSettings>\r\n"
         L"    <AllowStartOnDemand>true</AllowStartOnDemand>\r\n"
         L"    <Enabled>true</Enabled>\r\n"
         L"    <Hidden>false</Hidden>\r\n"
         L"    <RunOnlyIfIdle>false</RunOnlyIfIdle>\r\n"
         L"    <WakeToRun>false</WakeToRun>\r\n"
         L"    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>\r\n"
         L"    <Priority>4</Priority>\r\n"
         L"    <RestartOnFailure>\r\n"
         L"      <Interval>PT1M</Interval>\r\n"
         L"      <Count>999</Count>\r\n"
         L"    </RestartOnFailure>\r\n"
         L"  </Settings>\r\n"
         L"  <Actions Context=\"Author\">\r\n"
         L"    <Exec>\r\n"
         L"      <Command>" + exe + L"</Command>\r\n"
         L"      <Arguments>" + widen(kBackgroundArgument) + L"</Arguments>\r\n"
         L"      <WorkingDirectory>" + dir + L"</WorkingDirectory>\r\n"
         L"    </Exec>\r\n"
         L"  </Actions>\r\n"
         L"</Task>\r\n";
}

// Esegue un comando senza finestra e ne restituisce il codice di uscita (-1 se non avviato).
int runHidden(std::wstring cmdline) {
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, &cmdline[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                      nullptr, &si, &pi))
    return -1;
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return static_cast<int>(code);
}

int installTask() {
  wchar_t tmp[MAX_PATH + 1];
  DWORD n = GetTempPathW(MAX_PATH, tmp);
  if (n == 0 || n > MAX_PATH) return 2;
  const std::wstring xmlPath = std::wstring(tmp) + taskName() + L".xml";
  // schtasks richiede l'XML in UTF-16 con BOM.
  FILE* f = _wfopen(xmlPath.c_str(), L"wb");
  if (!f) return 3;
  const std::wstring xml = L"\xFEFF" + taskXml();
  bool ok = std::fwrite(xml.data(), sizeof(wchar_t), xml.size(), f) == xml.size();
  ok = (std::fclose(f) == 0) && ok;
  if (!ok) return 3;

  const std::wstring name = taskName();
  int rc = runHidden(L"schtasks.exe /Create /TN \"" + name + L"\" /XML \"" + xmlPath + L"\" /F");
  DeleteFileW(xmlPath.c_str());
  if (rc != 0) return 4;
  // Avvio immediato: senza utenti collegati registra subito, altrimenti resta in attesa.
  runHidden(L"schtasks.exe /Run /TN \"" + name + L"\"");
  return 0;
}

int removeTask() {
  const std::wstring name = taskName();
  if (runHidden(L"schtasks.exe /Query /TN \"" + name + L"\"") != 0) return 0;  // non presente
  runHidden(L"schtasks.exe /End /TN \"" + name + L"\"");  // arresta l'istanza in background
  return runHidden(L"schtasks.exe /Delete /TN \"" + name + L"\" /F") == 0 ? 0 : 5;
}

// ---------------------------------------------------------------------------------------------
// Registro dell'istanza in background (non ha interfaccia): AudioRecorder-background.log nella
// cartella del programma, ruotato oltre 1 MB.

void logLine(const char* fmt, ...) {
  const std::string path = paths::join(paths::programDir(), "AudioRecorder-background.log");
  const std::wstring wpath = widen(path);
  WIN32_FILE_ATTRIBUTE_DATA info;
  if (GetFileAttributesExW(wpath.c_str(), GetFileExInfoStandard, &info) &&
      info.nFileSizeLow > 1024 * 1024) {
    const std::wstring old = wpath + L".old";
    DeleteFileW(old.c_str());
    MoveFileW(wpath.c_str(), old.c_str());
  }
  FILE* f = _wfopen(wpath.c_str(), L"ab");
  if (!f) return;
  std::tm t = paths::localTime(std::time(nullptr));
  std::fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  ", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
               t.tm_hour, t.tm_min, t.tm_sec);
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(f, fmt, ap);
  va_end(ap);
  std::fputs("\r\n", f);
  std::fclose(f);
}

// Registra finché un'istanza interattiva non chiede di subentrare. Riprova da sola se la
// scheda audio non è ancora pronta (avvio del PC), si scollega o la registrazione fallisce.
void recordUntilYield(BackgroundLock& lock) {
  AppConfig cfg;
  if (!cfg.load(paths::configFilePath()))
    logLine("Configurazione non trovata, uso i valori predefiniti");

  AudioEngine engine;
  bool inited = false, recording = false;
  std::string lastMessage;
  auto report = [&](const std::string& msg) {
    if (msg != lastMessage) logLine("%s", msg.c_str());
    lastMessage = msg;
  };

  for (;;) {
    std::string error;
    if (!inited) {
      inited = engine.init(error);
      if (inited)
        engine.setGainDb(cfg.inputGainDb);
      else
        report("Sottosistema audio non disponibile: " + error);
    }
    if (inited) {
      if (!engine.isDeviceOpen()) {
        if (!engine.openDevice(cfg.defaultDevice, cfg.mp3.sampleRate, error))
          report("Scheda audio non disponibile: " + error);
      } else if (engine.deviceLost()) {
        if (engine.reopenDevice(error))
          report("Scheda audio ricollegata");
        else
          report("Scheda audio scollegata, nuovo tentativo in corso: " + error);
      }
      if (recording && engine.hasFailed()) {
        report("Registrazione interrotta: " + engine.takeError());
        engine.stopRecording();
        recording = false;
      }
      if (!recording && engine.isDeviceOpen() && !engine.deviceLost()) {
        RecordingSettings s;
        s.mp3 = cfg.mp3;
        s.outputDir = cfg.outputDir;
        s.folderFormat = cfg.folderFormat;
        s.fileFormat = cfg.fileFormat;
        recording = engine.startRecording(s, error);
        report(recording ? "Registrazione avviata: " + engine.currentFile()
                         : "Impossibile avviare la registrazione: " + error);
      }
    }
    if (lock.yieldRequested(2000)) break;
  }
  engine.stopRecording();
  engine.closeDevice();
}

}  // namespace

bool setEnabled(bool enabled, void* owner, std::string& error) {
  const std::wstring exe = widen(paths::executablePath());
  const std::wstring params =
      widen(kHelperArgument) + (enabled ? L" install" : L" remove");
  SHELLEXECUTEINFOW sei{};
  sei.cbSize = sizeof(sei);
  sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
  sei.hwnd = static_cast<HWND>(owner);
  sei.lpVerb = L"runas";  // richiesta UAC
  sei.lpFile = exe.c_str();
  sei.lpParameters = params.c_str();
  sei.nShow = SW_HIDE;
  if (!ShellExecuteExW(&sei)) {
    error = GetLastError() == ERROR_CANCELLED
                ? "operazione annullata: servono i permessi di amministratore."
                : "impossibile avviare la configurazione dell'attività pianificata.";
    return false;
  }
  DWORD code = 1;
  if (sei.hProcess) {
    WaitForSingleObject(sei.hProcess, INFINITE);
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
  }
  if (code != 0) {
    error = (enabled ? "impossibile creare l'attività pianificata (codice "
                     : "impossibile eliminare l'attività pianificata (codice ") +
            std::to_string(code) + ").";
    return false;
  }
  return true;
}

int runHelper(const std::string& action) {
  if (action == "install") return installTask();
  if (action == "remove") return removeTask();
  return 1;
}

int runBackground() {
  logLine("Avvio in background (cartella %s)", paths::programDir().c_str());
  BackgroundLock lock;
  std::string error;
  if (!lock.init(paths::programDir(), error)) {
    logLine("%s", error.c_str());
    return 1;
  }
  for (;;) {
    lock.waitForTurn();
    logLine("Nessuna istanza interattiva: registrazione in background");
    recordUntilYield(lock);
    lock.yield();
    logLine("Registrazione ceduta all'istanza interattiva, in attesa");
    Sleep(1000);
  }
}

}  // namespace bootTask
