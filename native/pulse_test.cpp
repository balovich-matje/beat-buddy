#include "pulse.h"
#include "speech.h"
#include <cstdio>

int main() {
  // Silence, steady energy and a regular kick must never trigger notes.
  Conversation c;
  for (int i=0; i<3000; ++i) {
    double rms = i<1000 ? 0. : i<2000 ? .3 : (i%20 < 10 ? .3 : .01);
    if (c.advance(rms)>=0) return 20;
  }
  c = {};
  double age=-1;
  for (int i=0;i<750;++i) {
    int k=i%150;
    bool pause=k<8 || (k>=20 && k<33) || (k>=72 && k<85) ||
               (k>=99 && k<114) || (k>=122 && k<129);
    age=c.advance(pause ? .002 : (k*k*17 % 31 < 18 ? .1 : .2));
    if (i<749 && age>=0) return 21;
  }
  if (notebookPose(age)!=0 || notebookPose(3.4)<2 || notebookPose(9)!=-1)
    return 22;
  for (int i=0;i<100;++i) age=c.advance(0);
  if (age>=0) return 23;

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

  // A busier four-against-three layer does not move the kick. Test
  // both a cold start and a layer entering after six seconds.
  for (int bpm : {123, 132, 133}) {
    for (int intro : {0, 300}) {
      Pulse layered;
      for (int i = 0; i < intro + 900; ++i) {
        auto transient = [i](double rate) {
          double t = std::remainder(i * rate / 3000, 1.) * 3000 / rate;
          return std::exp(-t * t);
        };
        double kick = transient(bpm);
        double hat = i < intro ? 0 : transient(bpm * 4. / 3);
        layered.advance(.1 * (kick + 1.2 * hat), .1 * (kick + .1 * hat));
      }
      if (std::abs(layered.bpm() - bpm) > 2)
        return 11;
    }
  }

  // A 200 BPM upper layer over a 133 1/3 BPM kick can pass the fast
  // tempo checks. The stronger bass phase must still win.
  Pulse triplets;
  for (int i = 0; i < 1400; ++i) {
    auto transient = [i](double bpm) {
      const double offset = std::remainder(i * bpm / 3000, 1.) * 3000 / bpm;
      return std::exp(-offset * offset);
    };
    const double kick = transient(200. / 1.5);
    const double hat = i < 350 ? 0. : transient(200.);
    triplets.advance(.1 * (kick + 1.12 * hat), .1 * (kick + .15 * hat));
    if (i >= 350 && std::abs(triplets.bpm() - 200. / 1.5) > 2)
      return 15;
  }

  // A short fill at 4:3 tempo should not change the clock. A lasting
  // change to the very same faster rhythm must still be accepted.
  for (int bpm : {120, 126, 132}) {
    Pulse fill;
    for (int i = 0; i < 1400; ++i) {
      const bool fast = (i >= 400 && i < 620) || i >= 900;
      const double rate = fast ? bpm * 4. / 3 : bpm;
      const double offset = std::remainder(i * rate / 3000, 1.) * 3000 / rate;
      const double onset = .1 * std::exp(-offset * offset);
      fill.advance(onset, onset);
      if (i >= 300 && i < 900 && std::abs(fill.bpm() - bpm) > 2)
        return 12;
    }
    if (std::abs(fill.bpm() - bpm * 4. / 3) > 2)
      return 13;
  }

  // The drummer returns slightly faster after seven seconds of
  // irregular attacks. Reacquire within 2.5 s while older votes fade.
  Pulse drift;
  double phase = 0;
  for (int i = 0; i <= 775; ++i) {
    phase += (i < 650 ? 140. : 146.) / 3000;
    const double offset = std::remainder(phase, 1.) * 21;
    const double attack = i > 300 && i < 650
                              ? .04 * ((i * 37 + i * i * 43) % 997) / 997.
                              : .1 * std::exp(-offset * offset);
    drift.advance(attack, attack);
  }
  if (std::abs(drift.bpm() - 146) > 2)
    return 14;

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
