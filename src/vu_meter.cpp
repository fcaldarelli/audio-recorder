#include "vu_meter.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr double kMinDb = -60.0;
constexpr double kMaxDb = 0.0;
constexpr double kDecayDbPerSec = 24.0;
constexpr double kHoldSeconds = 1.5;
constexpr double kClipSeconds = 2.0;
constexpr int kLabelW = 18;   // spazio per "L"/"R"
constexpr int kClipW = 38;    // led "CLIP"
constexpr int kScaleH = 14;   // altezza della scala in dB

const Fl_Color kBackground = fl_rgb_color(24, 24, 28);
const Fl_Color kOff = fl_rgb_color(45, 45, 52);
const Fl_Color kGreen = fl_rgb_color(60, 200, 90);
const Fl_Color kYellow = fl_rgb_color(235, 200, 50);
const Fl_Color kRed = fl_rgb_color(230, 60, 50);

Fl_Color segmentColor(double db, bool lit) {
  if (!lit) return kOff;
  if (db >= -6.0) return kRed;
  if (db >= -18.0) return kYellow;
  return kGreen;
}

}  // namespace

VuMeter::VuMeter(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {
  box(FL_DOWN_BOX);
  color(kBackground);
}

void VuMeter::reset() {
  left_ = Channel();
  right_ = Channel();
  redraw();
}

void VuMeter::updateChannel(Channel& c, float peak, double dt) {
  double db = peak > 1e-6f ? 20.0 * std::log10(peak) : -100.0;
  c.levelDb = std::max(db, c.levelDb - kDecayDbPerSec * dt);
  if (db >= c.holdDb) {
    c.holdDb = db;
    c.holdTime = kHoldSeconds;
  } else {
    c.holdTime -= dt;
    if (c.holdTime <= 0.0) c.holdDb = std::max(c.levelDb, c.holdDb - kDecayDbPerSec * 2 * dt);
  }
  if (peak >= 0.999f) c.clipTime = kClipSeconds;
  else c.clipTime = std::max(0.0, c.clipTime - dt);
}

void VuMeter::update(float peakLeft, float peakRight, double dt) {
  updateChannel(left_, peakLeft, dt);
  updateChannel(right_, peakRight, dt);
  redraw();
}

int VuMeter::dbToX(double db, int x, int w) const {
  double f = (std::clamp(db, kMinDb, kMaxDb) - kMinDb) / (kMaxDb - kMinDb);
  return x + static_cast<int>(std::lround(f * w));
}

void VuMeter::drawBar(int bx, int by, int bw, int bh, const Channel& c) {
  // Segmenti da 1 dB
  const int segments = static_cast<int>(kMaxDb - kMinDb);
  for (int i = 0; i < segments; ++i) {
    double segDb = kMinDb + i;
    int sx0 = dbToX(segDb, bx, bw), sx1 = dbToX(segDb + 1, bx, bw);
    bool lit = c.levelDb > segDb;
    fl_color(segmentColor(segDb, lit));
    fl_rectf(sx0, by, std::max(1, sx1 - sx0 - 1), bh);
  }
  // Indicatore di picco
  if (c.holdDb > kMinDb) {
    int hx = dbToX(c.holdDb, bx, bw);
    fl_color(segmentColor(c.holdDb, true));
    fl_rectf(std::min(hx, bx + bw - 2), by, 2, bh);
  }
}

void VuMeter::draw() {
  draw_box();
  const int pad = 6;
  int ix = x() + Fl::box_dx(box()) + pad, iy = y() + Fl::box_dy(box()) + pad;
  int iw = w() - Fl::box_dw(box()) - 2 * pad, ih = h() - Fl::box_dh(box()) - 2 * pad;

  int barX = ix + kLabelW;
  int barW = iw - kLabelW - kClipW - 6;
  int barH = std::max(4, (ih - kScaleH - 4) / 2);
  int y1 = iy, y2 = iy + barH + 4;

  fl_font(FL_HELVETICA_BOLD, 12);
  const Channel* ch[2] = {&left_, &right_};
  const char* names[2] = {"L", "R"};
  int ys[2] = {y1, y2};
  for (int i = 0; i < 2; ++i) {
    fl_color(FL_WHITE);
    fl_draw(names[i], ix, ys[i], kLabelW - 4, barH, FL_ALIGN_CENTER);
    drawBar(barX, ys[i], barW, barH, *ch[i]);
    // Led di saturazione
    int cx = barX + barW + 6;
    fl_color(ch[i]->clipTime > 0 ? kRed : kOff);
    fl_rectf(cx, ys[i], kClipW, barH);
    fl_color(ch[i]->clipTime > 0 ? FL_WHITE : fl_rgb_color(110, 110, 120));
    fl_font(FL_HELVETICA_BOLD, 10);
    fl_draw("CLIP", cx, ys[i], kClipW, barH, FL_ALIGN_CENTER);
    fl_font(FL_HELVETICA_BOLD, 12);
  }

  // Scala in dB
  fl_font(FL_HELVETICA, 10);
  fl_color(fl_rgb_color(170, 170, 180));
  const int marks[] = {-60, -48, -36, -24, -18, -12, -6, -3, 0};
  int sy = y2 + barH + 2;
  for (int m : marks) {
    int mx = dbToX(m, barX, barW);
    fl_line(mx, sy, mx, sy + 3);
    char label[8];
    std::snprintf(label, sizeof(label), "%d", m);
    int tw = static_cast<int>(fl_width(label));
    int tx = std::clamp(mx - tw / 2, barX - 4, barX + barW - tw + 4);
    fl_draw(label, tx, sy + 3 + fl_height() - fl_descent());
  }
}
