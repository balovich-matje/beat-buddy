#pragma once
#include "audio.h"

struct Step {
  int frame;
  bool reverse;
  double slide, lift; // Fractions of the overlay height.
};

// Sheet rows: running man, heel/toe, jumpstyle, turn. Negative cues mirror
// a pose using -(index + 1), so even pose zero can face either way.
inline Step footwork(const Beat &music, int dance) {
  const double b = music.songBeat;
  const int beat = int(b);
  const double phase = b - beat;
  const int tick = int(b * 4);
  const bool quiet = music.motion == Motion::Rest && !music.drop;
  const bool strong = music.motion == Motion::Dance || music.drop;
  const double pulse = std::sin(phase * 3.14159265);
  // Travel reverses every four beats. Keep its position
  // continuous even when energy or the current step changes.
  double slide =
      (dance == 0 || dance == 1) ? -.125 * std::sin(b * .7853981634) : 0;
  double lift = 0;
  int cue;
  static constexpr int taps[] = {5, 4, -6, 4};
  static constexpr int cross[] = {7, 5, 4, 6, -8, -6, 4, -7};
  static constexpr int run[] = {0, 1, 2, 3, 0, 1, 9, 3};
  static constexpr int turn[] = {12, 13, 14, 24, 25, 26, -28, -14};
  static constexpr int kicks[] = {8,  10, 9, 28, 29, 30, 31, 2,
                                  10, 0,  3, 28, 11, 30, 31, 9};
  static constexpr int groove[] = {17, 16, 18,  19, -19, 19, 17, 20,
                                   21, 20, -22, 20, 22,  23, 19, 16};
  const bool freestyleKick = dance == 0 && (beat / 4) % 4 == 2;
  if (dance == 3 || (dance == 0 && (beat / 4) % 4 == 3)) {
    cue = quiet ? 16 + beat % 2 : groove[int(b * 2) % (strong ? 16 : 8)];
    lift = .01 * pulse;
  } else if (quiet) {
    cue = taps[beat % 4];
  } else if (dance == 2 || freestyleKick) {
    cue = strong ? kicks[tick % 16] : (phase < .5 ? 10 : 3);
    if ((beat / 4) % 2)
      cue = -cue - 1;
    lift = (music.drop ? .075 : strong ? .045 : .018) * pulse;
  } else if (!strong) {
    cue = cross[int(b * 2) % 8];
    lift = .012 * pulse;
  } else if (beat % 8 >= 6 || (music.drop && beat % 4 >= 2)) {
    cue = turn[tick % 8];
  } else if ((beat / 2) % 4 == 1) {
    cue = cross[tick % 8];
  } else {
    cue = run[tick % 8];
    if ((beat / 4) % 2)
      cue = -cue - 1;
    lift = .024 * pulse;
  }
  return {31 + (cue < 0 ? -cue - 1 : cue), cue < 0, slide, lift};
}
