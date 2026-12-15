#include "paths.h"

#include <FL/fl_utf8.h>

#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <pwd.h>
#include <unistd.h>
#else
#include <pwd.h>
#include <unistd.h>
#endif

namespace paths {

namespace {

#if defined(_WIN32)
const char kSep = '\\';
#else
const char kSep = '/';
#endif

bool isSep(char c) { return c == '/' || c == '\\'; }

std::string parentDir(const std::string& p) {
  size_t pos = p.find_last_of("/\\");
  if (pos == std::string::npos) return ".";
  if (pos == 0) return p.substr(0, 1);
  return p.substr(0, pos);
}

// Caratteri non ammessi nei nomi di file/cartella (Windows è il più restrittivo).
std::string sanitizeComponent(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (unsigned char c : in) {
    if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' ||
        c == '*' || c == '/' || c == '\\')
      out += '_';
    else
      out += static_cast<char>(c);
  }
  // Windows non accetta nomi che terminano con spazio o punto.
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  return out;
}

void appendNum(std::string& out, int value, int width) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%0*d", width, value);
  out += buf;
}

}  // namespace

std::string executablePath() {
#if defined(_WIN32)
  std::vector<wchar_t> buf(MAX_PATH);
  for (;;) {
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0) return std::string();
    if (n < buf.size()) {
      int len = WideCharToMultiByte(CP_UTF8, 0, buf.data(), static_cast<int>(n), nullptr, 0,
                                    nullptr, nullptr);
      std::string out(len, '\0');
      WideCharToMultiByte(CP_UTF8, 0, buf.data(), static_cast<int>(n), &out[0], len, nullptr,
                          nullptr);
      return out;
    }
    buf.resize(buf.size() * 2);
  }
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buf(size + 1);
  if (_NSGetExecutablePath(buf.data(), &size) != 0) return std::string();
  char resolved[PATH_MAX];
  if (realpath(buf.data(), resolved)) return resolved;
  return buf.data();
#else
  std::vector<char> buf(4096);
  ssize_t n = readlink("/proc/self/exe", buf.data(), buf.size() - 1);
  if (n <= 0) return std::string();
  buf[n] = '\0';
  return buf.data();
#endif
}

std::string programDir() {
  std::string dir = parentDir(executablePath());
#if defined(__APPLE__)
  // .../AudioRecorder.app/Contents/MacOS -> cartella che contiene AudioRecorder.app
  const std::string marker = ".app/Contents/MacOS";
  if (dir.size() > marker.size() &&
      dir.compare(dir.size() - marker.size(), marker.size(), marker) == 0) {
    dir = parentDir(parentDir(parentDir(dir)));
  }
#endif
  return dir;
}

std::string configFilePath() { return join(programDir(), "AudioRecorder.ini"); }

std::string folderKey(const std::string& dir) {
  uint64_t hash = 1469598103934665603ull;  // FNV-1a a 64 bit
#if defined(_WIN32)
  int len = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
  std::wstring path(len > 0 ? len - 1 : 0, L'\0');
  if (len > 1) MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &path[0], len);
  // Percorso assoluto senza "..", poi forma lunga (niente nomi 8.3 tipo PROGRA~1).
  DWORD n = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
  if (n > 0) {
    std::vector<wchar_t> buf(n);
    if (GetFullPathNameW(path.c_str(), n, buf.data(), nullptr) > 0) path = buf.data();
  }
  n = GetLongPathNameW(path.c_str(), nullptr, 0);
  if (n > 0) {
    std::vector<wchar_t> buf(n);
    if (GetLongPathNameW(path.c_str(), buf.data(), n) > 0) path = buf.data();
  }
  for (auto& c : path)
    if (c == L'/') c = L'\\';
  while (path.size() > 3 && path.back() == L'\\') path.pop_back();
  if (!path.empty()) CharLowerBuffW(&path[0], static_cast<DWORD>(path.size()));
  for (wchar_t c : path) {
    hash ^= static_cast<uint16_t>(c);
    hash *= 1099511628211ull;
  }
#else
  // Il percorso del programma è già risolto (realpath / /proc/self/exe).
  std::string path = dir;
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  for (unsigned char c : path) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
#endif
  char out[17];
  std::snprintf(out, sizeof(out), "%016llx", static_cast<unsigned long long>(hash));
  return out;
}

std::string homeDir() {
#if defined(_WIN32)
  wchar_t* w = _wgetenv(L"USERPROFILE");
  if (w) {
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string out(len > 0 ? len - 1 : 0, '\0');
    if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &out[0], len, nullptr, nullptr);
    return out;
  }
  return std::string();
#else
  const char* h = std::getenv("HOME");
  if (h && *h) return h;
  struct passwd* pw = getpwuid(getuid());
  return pw ? pw->pw_dir : std::string();
#endif
}

std::string join(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  if (isSep(a.back())) return a + b;
  return a + kSep + b;
}

bool exists(const std::string& path) { return fl_access(path.c_str(), 0) == 0; }

bool makeDirs(const std::string& path) {
  if (path.empty()) return false;
  if (exists(path)) return true;
  std::string current;
  size_t i = 0;
#if defined(_WIN32)
  // Percorsi UNC (\\server\share\...) e lettere di unità (C:\...)
  if (path.size() >= 2 && isSep(path[0]) && isSep(path[1])) {
    size_t p = path.find_first_of("/\\", 2);
    p = (p == std::string::npos) ? path.size() : path.find_first_of("/\\", p + 1);
    if (p == std::string::npos) p = path.size();
    current = path.substr(0, p);
    i = p;
  } else if (path.size() >= 2 && path[1] == ':') {
    current = path.substr(0, 2);
    i = 2;
  }
#endif
  while (i < path.size()) {
    while (i < path.size() && isSep(path[i])) {
      current += kSep;
      ++i;
    }
    size_t start = i;
    while (i < path.size() && !isSep(path[i])) ++i;
    if (i > start) {
      current += path.substr(start, i - start);
      if (!exists(current)) {
        if (fl_mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) return false;
      }
    }
  }
  return exists(path);
}

std::tm localTime(std::time_t t) {
  std::tm out{};
#if defined(_WIN32)
  localtime_s(&out, &t);
#else
  localtime_r(&t, &out);
#endif
  return out;
}

std::string expandFormat(const std::string& format, const std::tm& t) {
  std::string out;
  for (size_t i = 0; i < format.size(); ++i) {
    char c = format[i];
    if (c != '%' || i + 1 >= format.size()) {
      out += c;
      continue;
    }
    char k = format[++i];
    switch (k) {
      case 'Y': appendNum(out, t.tm_year + 1900, 4); break;
      case 'y': appendNum(out, (t.tm_year + 1900) % 100, 2); break;
      case 'M': appendNum(out, t.tm_mon + 1, 2); break;
      case 'D': appendNum(out, t.tm_mday, 2); break;
      case 'h': appendNum(out, t.tm_hour, 2); break;
      case 'm': appendNum(out, t.tm_min, 2); break;
      case 's': appendNum(out, t.tm_sec, 2); break;
      case '%': out += '%'; break;
      default:  out += '%'; out += k; break;
    }
  }
  return out;
}

std::string expandFolderFormat(const std::string& format, const std::tm& t) {
  std::string expanded = expandFormat(format, t);
  std::string out;
  size_t i = 0;
  while (i < expanded.size()) {
    size_t start = i;
    while (i < expanded.size() && !isSep(expanded[i])) ++i;
    std::string comp = sanitizeComponent(expanded.substr(start, i - start));
    if (!comp.empty() && comp != "..") out = join(out, comp);
    while (i < expanded.size() && isSep(expanded[i])) ++i;
  }
  return out;
}

std::string expandFileFormat(const std::string& format, const std::tm& t) {
  std::string name = sanitizeComponent(expandFormat(format, t));
  if (name.empty()) name = "registrazione";
  auto endsWithMp3 = [](const std::string& s) {
    if (s.size() < 4) return false;
    std::string ext = s.substr(s.size() - 4);
    for (auto& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return ext == ".mp3";
  };
  if (!endsWithMp3(name)) name += ".mp3";
  return name;
}

std::string uniquePath(const std::string& path) {
  if (!exists(path)) return path;
  size_t dot = path.find_last_of('.');
  size_t sep = path.find_last_of("/\\");
  if (dot == std::string::npos || (sep != std::string::npos && dot < sep)) dot = path.size();
  std::string base = path.substr(0, dot), ext = path.substr(dot);
  for (int n = 1; n < 10000; ++n) {
    std::string candidate = base + "_" + std::to_string(n) + ext;
    if (!exists(candidate)) return candidate;
  }
  return path;
}

}  // namespace paths
