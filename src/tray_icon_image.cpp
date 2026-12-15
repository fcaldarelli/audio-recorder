#include "tray_icon.h"

#include <algorithm>
#include <cmath>

namespace {

// Copertura antialiasing (0..1) di un bordo a distanza 'edge' dal centro.
float coverage(float dist, float edge) { return std::clamp(edge - dist + 0.5f, 0.0f, 1.0f); }

}  // namespace

std::vector<unsigned char> makeTrayIconRGBA(int size, bool recording, bool monochrome) {
  std::vector<unsigned char> px(static_cast<size_t>(size) * size * 4, 0);
  const float c = size / 2.0f;
  const float outer = size * 0.46f;              // bordo esterno dell'anello
  const float ring = std::max(1.0f, size * 0.10f);  // spessore dell'anello
  const float dot = size * (recording ? 0.30f : 0.24f);

  // Colori (RGB) di anello e pallino.
  unsigned char ringRgb[3], dotRgb[3];
  if (monochrome) {
    ringRgb[0] = ringRgb[1] = ringRgb[2] = 0;
    dotRgb[0] = dotRgb[1] = dotRgb[2] = 0;
  } else if (recording) {
    const unsigned char r[3] = {255, 255, 255}, d[3] = {226, 38, 38};
    std::copy(r, r + 3, ringRgb);
    std::copy(d, d + 3, dotRgb);
  } else {
    const unsigned char r[3] = {150, 150, 155}, d[3] = {150, 150, 155};
    std::copy(r, r + 3, ringRgb);
    std::copy(d, d + 3, dotRgb);
  }

  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      float dist = std::hypot(x + 0.5f - c, y + 0.5f - c);
      float ringA = coverage(dist, outer) * (1.0f - coverage(dist, outer - ring));
      float dotA = coverage(dist, dot);
      if (recording && !monochrome) {
        // Pallino rosso pieno con contorno bianco sottile (visibile su barre chiare e scure).
        dotA = coverage(dist, outer - ring * 0.6f);
        ringA = coverage(dist, outer) * (1.0f - dotA);
      }
      float a = std::min(1.0f, ringA + dotA);
      unsigned char* p = &px[(static_cast<size_t>(y) * size + x) * 4];
      if (a <= 0.0f) continue;
      for (int k = 0; k < 3; ++k)
        p[k] = static_cast<unsigned char>((ringRgb[k] * ringA + dotRgb[k] * dotA) / (ringA + dotA));
      p[3] = static_cast<unsigned char>(std::lround(a * 255.0f));
    }
  }
  return px;
}
