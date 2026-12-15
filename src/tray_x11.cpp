// Icona nella barra di sistema su Linux/X11 tramite la specifica freedesktop "System Tray"
// (XEmbed). L'icona è una piccola finestra FLTK che il pannello incorpora: così il menu a
// comparsa usa gli stessi widget FLTK del resto del programma, senza GTK né D-Bus.
#include "tray_icon.h"

#include <FL/Fl.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Window.H>
#include <FL/platform.H>

#include <X11/Xatom.h>
#include <X11/Xlib.h>

#include <algorithm>
#include <string>

namespace {

constexpr long kSystemTrayRequestDock = 0;
constexpr long kXembedMapped = 1 << 0;
constexpr double kPollSeconds = 2.0;

class TrayWindow;

}  // namespace

struct TrayIcon::Impl {
  TrayIcon::Actions actions;
  TrayWindow* window = nullptr;
  Window dockedTo = 0;  // finestra del pannello che ci ospita (0 = non agganciata)
  bool recording = false;
  std::string title = "AudioRecorder";
  Atom selectionAtom = 0;
  Atom opcodeAtom = 0;
  Atom xembedInfoAtom = 0;

  void poll();
  void updateToolTip();
  void dock(Window owner);
  void undock();
  static void onPoll(void* data) {
    static_cast<Impl*>(data)->poll();
    Fl::repeat_timeout(kPollSeconds, onPoll, data);
  }
};

namespace {

class TrayWindow : public Fl_Window {
 public:
  explicit TrayWindow(TrayIcon::Impl* d) : Fl_Window(-100, -100, 24, 24, "AudioRecorder"), d_(d) {
    box(FL_NO_BOX);
    border(0);
    set_override();  // nessuna decorazione del window manager prima dell'aggancio
    end();
  }

  void resetBackground() { backgroundSet_ = false; }

 protected:
  void draw() override {
    Window xid = fl_xid(this);
    if (!backgroundSet_) setupBackground(xid);
    XClearWindow(fl_display, xid);
    int s = std::max(8, std::min(w(), h()) - 4);
    std::vector<unsigned char> rgba = makeTrayIconRGBA(s, d_->recording);
    Fl_RGB_Image img(rgba.data(), s, s, 4);
    img.draw((w() - s) / 2, (h() - s) / 2);
  }

  int handle(int event) override {
    switch (event) {
      case FL_PUSH:
        if (Fl::event_button() == FL_LEFT_MOUSE) {
          if (d_->actions.showWindow) d_->actions.showWindow();
        } else {
          showMenu();
        }
        return 1;
      case FL_RELEASE:
      case FL_ENTER:
      case FL_LEAVE:
      case FL_MOVE:
        return 1;
      default:
        return Fl_Window::handle(event);
    }
  }

 private:
  // Sfondo trasparente rispetto al pannello quando possibile (stessa profondità di colore).
  void setupBackground(Window xid) {
    Window root = 0, parent = 0, *children = nullptr;
    unsigned int n = 0;
    if (!XQueryTree(fl_display, xid, &root, &parent, &children, &n)) return;
    if (children) XFree(children);
    if (parent == root) return;  // non ancora incorporata nel pannello
    XWindowAttributes self{}, host{};
    XGetWindowAttributes(fl_display, xid, &self);
    XGetWindowAttributes(fl_display, parent, &host);
    if (self.depth == host.depth)
      XSetWindowBackgroundPixmap(fl_display, xid, ParentRelative);
    else
      XSetWindowBackground(fl_display, xid, BlackPixel(fl_display, fl_screen));
    backgroundSet_ = true;
  }

  void showMenu() {
    Fl_Menu_Item items[] = {
        {"Mostra finestra", 0, nullptr, nullptr, 0, 0, 0, 0, 0},
        {d_->recording ? "Ferma registrazione" : "Avvia registrazione", 0, nullptr, nullptr,
         FL_MENU_DIVIDER, 0, 0, 0, 0},
        {"Esci", 0, nullptr, nullptr, 0, 0, 0, 0, 0},
        {nullptr, 0, nullptr, nullptr, 0, 0, 0, 0, 0}};
    const Fl_Menu_Item* picked = items->popup(Fl::event_x(), Fl::event_y());
    if (!picked) return;
    if (picked == &items[0] && d_->actions.showWindow) d_->actions.showWindow();
    else if (picked == &items[1] && d_->actions.toggleRecording) d_->actions.toggleRecording();
    else if (picked == &items[2] && d_->actions.quit) d_->actions.quit();
  }

  TrayIcon::Impl* d_;
  bool backgroundSet_ = false;
};

}  // namespace

void TrayIcon::Impl::dock(Window owner) {
  if (!window->shown()) window->show();
  Window xid = fl_xid(window);

  long info[2] = {0, kXembedMapped};  // versione XEmbed, flag
  XChangeProperty(fl_display, xid, xembedInfoAtom, xembedInfoAtom, 32, PropModeReplace,
                  reinterpret_cast<unsigned char*>(info), 2);

  XEvent ev{};
  ev.xclient.type = ClientMessage;
  ev.xclient.window = owner;
  ev.xclient.message_type = opcodeAtom;
  ev.xclient.format = 32;
  ev.xclient.data.l[0] = CurrentTime;
  ev.xclient.data.l[1] = kSystemTrayRequestDock;
  ev.xclient.data.l[2] = static_cast<long>(xid);
  XSendEvent(fl_display, owner, False, NoEventMask, &ev);
  XSync(fl_display, False);
  window->resetBackground();
  window->redraw();
  dockedTo = owner;
}

void TrayIcon::Impl::undock() {
  if (window->shown()) window->hide();
  dockedTo = 0;
}

// Il pannello può avviarsi dopo il programma (avvio con il sistema) o essere riavviato:
// controlla periodicamente chi possiede la selezione _NET_SYSTEM_TRAY_Sn.
void TrayIcon::Impl::poll() {
  Window owner = XGetSelectionOwner(fl_display, selectionAtom);
  if (owner == dockedTo) return;
  if (dockedTo) undock();
  if (owner != None) dock(owner);
}

void TrayIcon::Impl::updateToolTip() {
  if (!window) return;
  std::string tip = title + (recording ? " - registrazione in corso" : " - pronto");
  window->copy_tooltip(tip.c_str());
}

TrayIcon::TrayIcon() = default;
TrayIcon::~TrayIcon() { destroy(); }

bool TrayIcon::create(const Actions& actions) {
  destroy();
  fl_open_display();
  if (!fl_display) return false;
  impl_.reset(new Impl);
  Impl* d = impl_.get();
  d->actions = actions;
  std::string sel = "_NET_SYSTEM_TRAY_S" + std::to_string(fl_screen);
  d->selectionAtom = XInternAtom(fl_display, sel.c_str(), False);
  d->opcodeAtom = XInternAtom(fl_display, "_NET_SYSTEM_TRAY_OPCODE", False);
  d->xembedInfoAtom = XInternAtom(fl_display, "_XEMBED_INFO", False);
  d->window = new TrayWindow(d);
  d->updateToolTip();
  d->poll();
  Fl::add_timeout(kPollSeconds, Impl::onPoll, d);
  return true;
}

void TrayIcon::destroy() {
  if (!impl_) return;
  Fl::remove_timeout(Impl::onPoll, impl_.get());
  if (impl_->window) {
    impl_->window->hide();
    delete impl_->window;
  }
  impl_.reset();
}

bool TrayIcon::available() const { return impl_ && impl_->dockedTo != 0; }

void TrayIcon::setRecording(bool recording) {
  if (!impl_ || impl_->recording == recording) return;
  impl_->recording = recording;
  impl_->updateToolTip();
  impl_->window->redraw();
}

void TrayIcon::setTitle(const std::string& title) {
  if (!impl_ || impl_->title == title) return;
  impl_->title = title;
  impl_->updateToolTip();
}
