// Icona nella barra dei menu di macOS (NSStatusItem). Compilato senza ARC.
#include "tray_icon.h"

#include <FL/platform.H>

#import <Cocoa/Cocoa.h>

#include <cstring>
#include <string>


@interface ARTrayTarget : NSObject {
 @public
  TrayIcon::Impl* impl;
}
- (void)showWindow:(id)sender;
- (void)toggleRecording:(id)sender;
- (void)quit:(id)sender;
@end

struct TrayIcon::Impl {
  TrayIcon::Actions actions;
  NSStatusItem* item = nil;
  NSMenu* menu = nil;
  NSMenuItem* toggleItem = nil;
  ARTrayTarget* target = nil;
  NSImage* iconIdle = nil;
  NSImage* iconRec = nil;
  bool recording = false;
  std::string title = "AudioRecorder";

  void updateToolTip() {
    std::string tip = title + (recording ? " - registrazione in corso" : " - pronto");
    [item button].toolTip = [NSString stringWithUTF8String:tip.c_str()];
  }
};

@implementation ARTrayTarget
- (void)showWindow:(id)sender {
  [NSApp activateIgnoringOtherApps:YES];
  if (impl->actions.showWindow) impl->actions.showWindow();
}
- (void)toggleRecording:(id)sender {
  if (impl->actions.toggleRecording) impl->actions.toggleRecording();
}
- (void)quit:(id)sender {
  [NSApp activateIgnoringOtherApps:YES];  // l'eventuale conferma deve comparire in primo piano
  if (impl->actions.quit) impl->actions.quit();
}
@end

namespace {

NSImage* makeImage(bool recording) {
  const int px = 36;  // 18 punti @2x
  std::vector<unsigned char> rgba = makeTrayIconRGBA(px, recording, /*monochrome=*/!recording);
  NSBitmapImageRep* rep = [[NSBitmapImageRep alloc]
      initWithBitmapDataPlanes:nullptr
                    pixelsWide:px
                    pixelsHigh:px
                 bitsPerSample:8
               samplesPerPixel:4
                      hasAlpha:YES
                      isPlanar:NO
                colorSpaceName:NSDeviceRGBColorSpace
                  bitmapFormat:NSBitmapFormatAlphaNonpremultiplied
                   bytesPerRow:px * 4
                  bitsPerPixel:32];
  std::memcpy([rep bitmapData], rgba.data(), rgba.size());
  NSImage* image = [[NSImage alloc] initWithSize:NSMakeSize(18, 18)];
  [image addRepresentation:rep];
  [rep release];
  // A riposo: immagine "template", si adatta automaticamente al tema chiaro/scuro.
  [image setTemplate:recording ? NO : YES];
  return image;
}

NSMenuItem* addItem(NSMenu* menu, NSString* title, SEL action, id target) {
  NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""];
  [item setTarget:target];
  [menu addItem:item];
  [item release];
  return item;
}

}  // namespace

TrayIcon::TrayIcon() = default;
TrayIcon::~TrayIcon() { destroy(); }

bool TrayIcon::create(const Actions& actions) {
  destroy();
  fl_open_display();  // garantisce che NSApp sia inizializzata da FLTK
  impl_.reset(new Impl);
  Impl* d = impl_.get();
  d->actions = actions;

  d->target = [[ARTrayTarget alloc] init];
  d->target->impl = d;
  d->iconIdle = makeImage(false);
  d->iconRec = makeImage(true);

  d->menu = [[NSMenu alloc] initWithTitle:@"AudioRecorder"];
  [d->menu setAutoenablesItems:NO];
  addItem(d->menu, @"Mostra finestra", @selector(showWindow:), d->target);
  d->toggleItem = addItem(d->menu, @"Avvia registrazione", @selector(toggleRecording:), d->target);
  [d->menu addItem:[NSMenuItem separatorItem]];
  addItem(d->menu, @"Esci", @selector(quit:), d->target);

  d->item = [[[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength] retain];
  if (!d->item) {
    destroy();
    return false;
  }
  [d->item button].image = d->iconIdle;
  d->updateToolTip();
  [d->item setMenu:d->menu];
  return true;
}

void TrayIcon::destroy() {
  if (!impl_) return;
  Impl* d = impl_.get();
  if (d->item) {
    [[NSStatusBar systemStatusBar] removeStatusItem:d->item];
    [d->item release];
  }
  [d->menu release];
  [d->target release];
  [d->iconIdle release];
  [d->iconRec release];
  impl_.reset();
}

bool TrayIcon::available() const { return impl_ && impl_->item; }

void TrayIcon::setRecording(bool recording) {
  if (!impl_ || !impl_->item || impl_->recording == recording) return;
  Impl* d = impl_.get();
  d->recording = recording;
  [d->item button].image = recording ? d->iconRec : d->iconIdle;
  d->updateToolTip();
  [d->toggleItem setTitle:recording ? @"Ferma registrazione" : @"Avvia registrazione"];
}

void TrayIcon::setTitle(const std::string& title) {
  if (!impl_ || impl_->title == title) return;
  impl_->title = title;
  if (impl_->item) impl_->updateToolTip();
}
