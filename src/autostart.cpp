#include "autostart.h"

#include "paths.h"

#include <FL/fl_utf8.h>

#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace autostart {

#if defined(_WIN32)

namespace {
const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Nome usato dalle versioni precedenti (una sola voce per tutte le copie del programma).
const wchar_t* kLegacyValueName = L"AudioRecorder";

std::wstring widen(const std::string& s) {
  int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring out(len > 0 ? len - 1 : 0, L'\0');
  if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], len);
  return out;
}

// Una voce per cartella: copie del programma in cartelle diverse si avviano tutte.
std::wstring valueName() { return L"AudioRecorder-" + widen(paths::folderKey(paths::programDir())); }

std::wstring lowerW(std::wstring s) {
  if (!s.empty()) CharLowerBuffW(&s[0], static_cast<DWORD>(s.size()));
  return s;
}

// Rimuove la voce delle versioni precedenti se avvia proprio questo eseguibile.
void removeLegacyValue(HKEY key) {
  wchar_t buf[2048];
  DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
  if (RegQueryValueExW(key, kLegacyValueName, nullptr, &type, reinterpret_cast<BYTE*>(buf),
                       &size) != ERROR_SUCCESS ||
      type != REG_SZ)
    return;
  buf[size / sizeof(wchar_t)] = L'\0';
  if (lowerW(buf).find(lowerW(widen(paths::executablePath()))) != std::wstring::npos)
    RegDeleteValueW(key, kLegacyValueName);
}
}  // namespace

bool setEnabled(bool enabled, std::string& error) {
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE,
                      nullptr, &key, nullptr) != ERROR_SUCCESS) {
    error = "Impossibile aprire la chiave di registro Run.";
    return false;
  }
  removeLegacyValue(key);
  const std::wstring name = valueName();
  LONG rc;
  if (enabled) {
    std::wstring cmd = L"\"" + widen(paths::executablePath()) + L"\" " + widen(kArgument);
    rc = RegSetValueExW(key, name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                        static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
  } else {
    rc = RegDeleteValueW(key, name.c_str());
    if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
  }
  RegCloseKey(key);
  if (rc != ERROR_SUCCESS) {
    error = "Impossibile scrivere nel registro di sistema.";
    return false;
  }
  return true;
}

bool isEnabled() {
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
    return false;
  LONG rc = RegQueryValueExW(key, valueName().c_str(), nullptr, nullptr, nullptr, nullptr);
  RegCloseKey(key);
  return rc == ERROR_SUCCESS;
}

#else  // macOS e Linux: file di testo nella home dell'utente

namespace {

#if defined(__APPLE__)
const char* kLegacyId = "com.github.audiorecorder";  // versioni precedenti: una sola voce

// Una voce per cartella: copie del programma in cartelle diverse si avviano tutte.
std::string entryId() { return std::string(kLegacyId) + "." + paths::folderKey(paths::programDir()); }

std::string entryDir() { return paths::join(paths::homeDir(), "Library/LaunchAgents"); }
std::string entryPath() { return paths::join(entryDir(), entryId() + ".plist"); }
std::string legacyEntryPath() { return paths::join(entryDir(), std::string(kLegacyId) + ".plist"); }

std::string xmlEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      default:  out += c;
    }
  }
  return out;
}

std::string exeInEntry() { return xmlEscape(paths::executablePath()); }

std::string entryContent() {
  return std::string(
             "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
             "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
             "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
             "<plist version=\"1.0\">\n<dict>\n"
             "  <key>Label</key>\n  <string>") +
         entryId() +
         "</string>\n"
         "  <key>ProgramArguments</key>\n  <array>\n"
         "    <string>" +
         xmlEscape(paths::executablePath()) +
         "</string>\n"
         "    <string>" +
         kArgument +
         "</string>\n"
         "  </array>\n"
         "  <key>RunAtLoad</key>\n  <true/>\n"
         "  <key>ProcessType</key>\n  <string>Interactive</string>\n"
         "</dict>\n</plist>\n";
}
#else
std::string configHome() {
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  if (xdg && *xdg) return xdg;
  return paths::join(paths::homeDir(), ".config");
}

// Una voce per cartella: copie del programma in cartelle diverse si avviano tutte.
std::string entryDir() { return paths::join(configHome(), "autostart"); }
std::string entryPath() {
  return paths::join(entryDir(), "audiorecorder-" + paths::folderKey(paths::programDir()) + ".desktop");
}
std::string legacyEntryPath() { return paths::join(entryDir(), "audiorecorder.desktop"); }

std::string exeInEntry() { return paths::executablePath(); }

std::string entryContent() {
  // Nella riga Exec gli argomenti con spazi vanno tra virgolette.
  std::string exe = paths::executablePath(), quoted = "\"";
  for (char c : exe) {
    if (c == '"' || c == '`' || c == '$' || c == '\\') quoted += '\\';
    quoted += c;
  }
  quoted += '"';
  return "[Desktop Entry]\n"
         "Type=Application\n"
         "Name=AudioRecorder\n"
         "Comment=Registratore audio MP3\n"
         "Exec=" +
         quoted + " " + kArgument +
         "\n"
         "Terminal=false\n"
         "X-GNOME-Autostart-enabled=true\n";
}
#endif

// Rimuove la voce delle versioni precedenti se avvia proprio questo eseguibile.
void removeLegacyEntry() {
  const std::string path = legacyEntryPath();
  FILE* f = fl_fopen(path.c_str(), "rb");
  if (!f) return;
  std::string content;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) content.append(buf, n);
  std::fclose(f);
  if (content.find(exeInEntry()) != std::string::npos) fl_unlink(path.c_str());
}

}  // namespace

bool setEnabled(bool enabled, std::string& error) {
  removeLegacyEntry();
  const std::string path = entryPath();
  if (!enabled) {
    if (paths::exists(path) && fl_unlink(path.c_str()) != 0) {
      error = "Impossibile rimuovere " + path;
      return false;
    }
    return true;
  }
  if (!paths::makeDirs(entryDir())) {
    error = "Impossibile creare la cartella " + entryDir();
    return false;
  }
  FILE* f = fl_fopen(path.c_str(), "wb");
  if (!f) {
    error = "Impossibile scrivere " + path;
    return false;
  }
  const std::string content = entryContent();
  bool ok = std::fwrite(content.data(), 1, content.size(), f) == content.size();
  ok = (std::fclose(f) == 0) && ok;
  if (!ok) error = "Errore di scrittura su " + path;
  return ok;
}

bool isEnabled() { return paths::exists(entryPath()); }

#endif

}  // namespace autostart
