#include "pulse.h"
#include <cstdio>

int main() {
  // A loud start and short echo precede a softer repeating pattern.
  // Neither should keep the clock on the intro's shorter interval.
  Pulse intro;
  for (int i = 0; i < 300; ++i) {
    double onset = i == 35 ? .38 : i == 40 ? .12 : 0.;
    if (i == 55)
      onset = .07;
    if (i >= 100 && (i - 100) % 23 == 0)
      onset = .06;
    intro.advance(onset, onset);
    if (intro.bpm() > 140)
      return 5;
  }
  if (std::abs(intro.bpm() - 130) > 2)
    return 6;

  Pulse pulse;
  // Start at 150 BPM, lose the kick for seven seconds with a few
  // isolated louder sounds, then change to a real 100 BPM pattern.
  for (int i = 0; i < 1800; ++i) {
    double attack = 0;
    if (i < 600 && i % 20 == 0)
      attack = 1;
    if (i == 670 || i == 723 || i == 848)
      attack = 2;
    if (i >= 950 && i % 30 == 0)
      attack = 1;
    double before = pulse.beat();
    pulse.advance(attack, attack);
    double step = pulse.beat() - before;
    if (step <= 0 || step > .065) {
      std::fprintf(stderr, "Unexpected beat step %f at %d\n", step, i);
      return 1;
    }
    if ((i >= 300 && i < 950 && std::abs(pulse.bpm() - 150) > 2) ||
        (i >= 1500 && std::abs(pulse.bpm() - 100) > 2)) {
      std::fprintf(stderr, "Unexpected tempo %f at %d\n", pulse.bpm(), i);
      return 2;
    }
  }

  // A returning bass line is 140 ms behind the previous accents.
  // Reacquire its phase without skipping a recovery or changing tempo.
  Pulse returning;
  for (int i = 0; i <= 607; ++i) {
    const double accent = i < 500 ? i % 20 == 0 : i % 20 == 7;
    if (i == 507)
      returning.bassEntrance();
    const double before = returning.beat();
    returning.advance(accent, accent);
    if (i >= 507 &&
        (returning.beat() <= before || returning.beat() - before > .063))
      return 7;
  }
  if (std::abs(std::remainder(returning.beat() - .05, 1.)) > .05 ||
      std::abs(returning.bpm() - 150) > 2)
    return 8;

  // Avoid half-time locks on rapid, evenly spaced accents while
  // retaining slower pulses with much softer offbeats.
  for (int bpm : {95, 110, 130, 175, 195, 200, 220}) {
    Pulse rapid;
    for (int i = 0; i < 900; ++i) {
      bool kick = i * bpm / 3000 != (i + 1) * bpm / 3000;
      bool hat = i * bpm / 1500 != (i + 1) * bpm / 1500;
      double level = kick ? 1. : (hat && bpm <= 110 ? .15 : 0.);
      rapid.advance(level, level);
    }
    if (std::abs(rapid.bpm() - bpm) > 2)
      return 9;
  }

  // Enter a fast passage mid-pattern. Layer a competing 3:2 rhythm
  // and an accent every other beat over the stronger kick grid.
  for (int offset = 0; offset < 6; ++offset) {
    Pulse midSong;
    for (int i = 0; i < 400; ++i) {
      double beat = (i + offset) * 195. / 3000;
      auto transient = [](double phase) {
        double t = std::remainder(phase, 1.) * 3000 / 195;
        return std::exp(-t * t);
      };
      double level = .1 * (transient(beat) + .9 * transient(beat * 2 / 3) +
                           .4 * transient(beat / 2));
      midSong.advance(level, level);
    }
    if (std::abs(midSong.bpm() - 195) > 3)
      return 10;
  }

  // 96 ms audio batches, a 60-ish Hz display and the fastest supported
  // tempo. Every direction change should follow a release pose.
  LiveBeatDisplay display;
  double previous = 0;
  bool released = false;
  for (int i = 0; i < 600; i++) {
    double now = i * .016;
    double beat = display.advance((i / 6) * .096 * 220 / 60., 220, now);
    if (beat < previous || std::abs(beat - now * 220 / 60.) > .36)
      return 3;
    if (int(beat) != int(previous)) {
      if (!released)
        return 4;
      released = false;
    }
    if (beat - int(beat) >= .78)
      released = true;
    previous = beat;
  }
  return 0;
}
