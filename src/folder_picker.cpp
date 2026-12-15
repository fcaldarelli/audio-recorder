#include "folder_picker.h"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>

#ifdef _WIN32

// Su Windows non usiamo Fl_Native_File_Chooser: in modalità cartella si appoggia a
// SHBrowseForFolder() che, aperto da una finestra FLTK modale, su Windows 7 entra in un
// ciclo infinito di cambi di focus. Usiamo invece IFileOpenDialog (Vista e successivi),
// disabilitando le finestre FLTK mentre il dialogo è aperto.

#include <FL/platform.H>
#include <windows.h>
#include <shobjidl.h>

#include <vector>

namespace {

std::wstring widen(const std::string& s) {
  int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring out(len > 0 ? len - 1 : 0, L'\0');
  if (len > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], len);
  return out;
}

std::string narrow(const wchar_t* s) {
  int len = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
  std::string out(len > 0 ? len - 1 : 0, '\0');
  if (len > 1) WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], len, nullptr, nullptr);
  return out;
}

// Disabilita tutte le finestre FLTK visibili finché l'oggetto esiste: nessuna di esse può
// prendere il focus (e innescare la gestione della finestra modale di FLTK) durante il dialogo.
class DisableFltkWindows {
 public:
  DisableFltkWindows() {
    for (Fl_Window* w = Fl::first_window(); w; w = Fl::next_window(w)) {
      HWND h = fl_xid(w);
      if (h && IsWindowEnabled(h)) {
        EnableWindow(h, FALSE);
        disabled_.push_back(h);
      }
    }
  }
  ~DisableFltkWindows() {
    for (HWND h : disabled_) EnableWindow(h, TRUE);
  }

 private:
  std::vector<HWND> disabled_;
};

}  // namespace

bool pickFolder(Fl_Window* owner, const std::string& title, const std::string& initialDir,
                std::string& result) {
  HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  bool picked = false;

  IFileOpenDialog* dlg = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(&dlg)))) {
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST |
                    FOS_NOCHANGEDIR);
    if (!title.empty()) dlg->SetTitle(widen(title).c_str());

    if (!initialDir.empty()) {
      std::wstring dir = widen(initialDir);
      for (auto& c : dir)
        if (c == L'/') c = L'\\';
      IShellItem* folder = nullptr;
      if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
        dlg->SetFolder(folder);
        folder->Release();
      }
    }

    HWND ownerHwnd = (owner && owner->shown()) ? fl_xid(owner) : nullptr;
    HRESULT hr;
    {
      DisableFltkWindows guard;
      hr = dlg->Show(ownerHwnd);
    }
    if (ownerHwnd) SetForegroundWindow(ownerHwnd);

    if (SUCCEEDED(hr)) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dlg->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
          result = narrow(path);
          picked = !result.empty();
          CoTaskMemFree(path);
        }
        item->Release();
      }
    }
    dlg->Release();
  }

  if (SUCCEEDED(initHr)) CoUninitialize();  // anche per S_FALSE (COM già inizializzato)
  return picked;
}

#else  // macOS / Linux

#include <FL/Fl_Native_File_Chooser.H>

bool pickFolder(Fl_Window*, const std::string& title, const std::string& initialDir,
                std::string& result) {
  Fl_Native_File_Chooser chooser;
  chooser.title(title.c_str());
  chooser.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
  chooser.options(Fl_Native_File_Chooser::NEW_FOLDER);
  if (!initialDir.empty()) chooser.directory(initialDir.c_str());
  if (chooser.show() == 0 && chooser.filename() && *chooser.filename()) {
    result = chooser.filename();
    return true;
  }
  return false;
}

#endif
