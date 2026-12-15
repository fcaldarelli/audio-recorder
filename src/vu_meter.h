// VU meter stereo orizzontale (picco in dBFS) con indicatore di picco e di saturazione.
#pragma once

#include <FL/Fl_Widget.H>

class VuMeter : public Fl_Widget {
 public:
  VuMeter(int x, int y, int w, int h);

  // Livelli di picco lineari (0..1) misurati nell'ultimo intervallo; dt in secondi.
  void update(float peakLeft, float peakRight, double dt);
  void reset();

 protected:
  void draw() override;

 private:
  struct Channel {
    double levelDb = -100.0;  // livello mostrato (con decadimento)
    double holdDb = -100.0;   // indicatore di picco
    double holdTime = 0.0;
    double clipTime = 0.0;    // secondi residui di accensione del led di saturazione
  };

  void updateChannel(Channel& c, float peak, double dt);
  void drawBar(int x, int y, int w, int h, const Channel& c);
  int dbToX(double db, int x, int w) const;

  Channel left_, right_;
};
