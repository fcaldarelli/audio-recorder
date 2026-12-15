// Icona nell'area di notifica di Windows (Shell_NotifyIcon).
#include "tray_icon.h"

#include <windows.h>
#include <shellapi.h>

#include <cstring>
#include <string>

namespace {

constexpr UINT kCallbackMsg = WM_APP + 1;
constexpr UINT kIconId = 1;
enum MenuId : UINT { kMenuShow = 100, kMenuToggle, kMenuQuit };
const wchar_t* kClassName = L"AudioRecorderTrayWindow";

HICON createIcon(bool recording) {
  const int size = GetSystemMetrics(SM_CXSMICON) > 0 ? GetSystemMetrics(SM_CXSMICON) : 16;
  std::vector<unsigned char> rgba = makeTrayIconRGBA(size, recording);

  BITMAPV5HEADER bi{};
  bi.bV5Size = sizeof(bi);
  bi.bV5Width = size;
  bi.bV5Height = -size;  // top-down
  bi.bV5Planes = 1;
  bi.bV5BitCount = 32;
  bi.bV5Compression = BI_BITFIELDS;
  bi.bV5RedMask = 0x00FF0000;
  bi.bV5GreenMask = 0x0000FF00;
  bi.bV5BlueMask = 0x000000FF;
  bi.bV5AlphaMask = 0xFF000000;

  void* bits = nullptr;
  HDC dc = GetDC(nullptr);
  HBITMAP color = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits,
                                   nullptr, 0);
  ReleaseDC(nullptr, dc);
  if (!color) return nullptr;
  auto* out = static_cast<unsigned char*>(bits);
  for (int i = 0; i < size * size; ++i) {  // RGBA -> BGRA
    out[i * 4 + 0] = rgba[i * 4 + 2];
    out[i * 4 + 1] = rgba[i * 4 + 1];
    out[i * 4 + 2] = rgba[i * 4 + 0];
    out[i * 4 + 3] = rgba[i * 4 + 3];
  }
  HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);

  ICONINFO ii{};
  ii.fIcon = TRUE;
  ii.hbmColor = color;
  ii.hbmMask = mask;
  HICON icon = CreateIconIndirect(&ii);
  DeleteObject(color);
  DeleteObject(mask);
  return icon;
}

}  // namespace

struct TrayIcon::Impl {
  TrayIcon::Actions actions;
  HWND hwnd = nullptr;
  HICON iconIdle = nullptr;
  HICON iconRec = nullptr;
  bool recording = false;
  bool added = false;
  std::wstring title = L"AudioRecorder";
  UINT taskbarCreatedMsg = 0;

  void fill(NOTIFYICONDATAW& nid, UINT flags) {
    std::memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = kIconId;
    nid.uFlags = flags;
    nid.uCallbackMessage = kCallbackMsg;
    nid.hIcon = recording ? iconRec : iconIdle;
    // szTip ha spazio per 127 caratteri: un titolo più lungo viene troncato.
    const std::wstring tip = title + (recording ? L" - registrazione in corso" : L" - pronto");
    wcsncpy(nid.szTip, tip.c_str(), sizeof(nid.szTip) / sizeof(wchar_t) - 1);
  }

  bool add() {
    NOTIFYICONDATAW nid;
    fill(nid, NIF_ICON | NIF_MESSAGE | NIF_TIP);
    added = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    return added;
  }

  void update() {
    if (!added) return;
    NOTIFYICONDATAW nid;
    fill(nid, NIF_ICON | NIF_TIP);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
  }

  void remove() {
    if (!added) return;
    NOTIFYICONDATAW nid;
    fill(nid, 0);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    added = false;
  }

  void showMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuShow, L"Mostra finestra");
    AppendMenuW(menu, MF_STRING, kMenuToggle,
                recording ? L"Ferma registrazione" : L"Avvia registrazione");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuQuit, L"Esci");
    SetMenuDefaultItem(menu, kMenuShow, FALSE);

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);  // necessario perché il menu si chiuda cliccando altrove
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0,
                              hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
    run(cmd);
  }

  void run(UINT cmd) {
    switch (cmd) {
      case kMenuShow:   if (actions.showWindow) actions.showWindow(); break;
      case kMenuToggle: if (actions.toggleRecording) actions.toggleRecording(); break;
      case kMenuQuit:   if (actions.quit) actions.quit(); break;
      default: break;
    }
  }

  static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) {
      if (msg == kCallbackMsg) {
        switch (LOWORD(lp)) {
          case WM_LBUTTONUP:
          case WM_LBUTTONDBLCLK: self->run(kMenuShow); return 0;
          case WM_RBUTTONUP:
          case WM_CONTEXTMENU:   self->showMenu(); return 0;
          default: break;
        }
        return 0;
      }
      if (msg == self->taskbarCreatedMsg) {  // Explorer riavviato: l'icona va ricreata
        self->added = false;
        self->add();
        return 0;
      }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
  }
};

TrayIcon::TrayIcon() = default;
TrayIcon::~TrayIcon() { destroy(); }

bool TrayIcon::create(const Actions& actions) {
  destroy();
  impl_.reset(new Impl);
  impl_->actions = actions;
  impl_->taskbarCreatedMsg = RegisterWindowMessageW(L"TaskbarCreated");

  HINSTANCE inst = GetModuleHandleW(nullptr);
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = &Impl::wndProc;
  wc.hInstance = inst;
  wc.lpszClassName = kClassName;
  RegisterClassExW(&wc);  // fallisce senza danni se già registrata

  // Finestra nascosta (non message-only: deve ricevere il broadcast TaskbarCreated).
  impl_->hwnd = CreateWindowExW(0, kClassName, L"AudioRecorder tray", 0, 0, 0, 0, 0, nullptr,
                                nullptr, inst, nullptr);
  if (!impl_->hwnd) {
    impl_.reset();
    return false;
  }
  SetWindowLongPtrW(impl_->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl_.get()));
  impl_->iconIdle = createIcon(false);
  impl_->iconRec = createIcon(true);
  // Se Explorer non è ancora pronto (avvio con il sistema) l'icona arriverà con TaskbarCreated.
  impl_->add();
  return true;
}

void TrayIcon::destroy() {
  if (!impl_) return;
  impl_->remove();
  if (impl_->hwnd) DestroyWindow(impl_->hwnd);
  if (impl_->iconIdle) DestroyIcon(impl_->iconIdle);
  if (impl_->iconRec) DestroyIcon(impl_->iconRec);
  impl_.reset();
}

bool TrayIcon::available() const { return impl_ && impl_->hwnd; }

void TrayIcon::setRecording(bool recording) {
  if (!impl_ || impl_->recording == recording) return;
  impl_->recording = recording;
  impl_->update();
}

void TrayIcon::setTitle(const std::string& title) {
  if (!impl_) return;
  int len = MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, nullptr, 0);
  std::wstring w(len > 0 ? len - 1 : 0, L'\0');
  if (len > 1) MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, &w[0], len);
  if (w == impl_->title) return;
  impl_->title = w;
  impl_->update();
}
