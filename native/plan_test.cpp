#include "plan.h"
#include <cstdio>

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  // A steady dance section with a busier 4:3 rhythm layered over it,
  // followed by a quieter section with a genuine tempo change.
  Plan track;
  track.energy.fill(0., 18000);
  auto pulse = [&](int from, int until, double bpm, double gain) {
    for (double t = from; t < until - 3; t += 6000. / bpm) {
      track.energy[qRound(t)] += gain;
      track.energy[qRound(t) + 1] += gain * .8;
    }
  };
  pulse(0, 9600, 120, 1.);
  pulse(2800, 7200, 160, .55);
  pulse(9600, 18000, 140, .7);
  track.analyze();
  if (track.tempo.empty()) return 1;
  auto late = track.at(146000, {});
  double prev = 0;
  for (int ms = 0; ms < 180000; ms += 16) {
    auto sample = track.at(ms, {});
    if (!std::isfinite(sample.songBeat) || sample.songBeat < prev ||
        sample.songBeat - prev > .05) return 2;
    if (ms < 88000 && std::abs(sample.bpm - 120) > 2) return 3;
    if (ms > 102000 && std::abs(sample.bpm - 140) > 2) return 4;
    prev = sample.songBeat;
  }
  if (track.at(146000, {}).songBeat != late.songBeat) return 5;
  for (int i = 70; i < 180; ++i) {
    auto sample = track.at(96000 + qRound(i * 60000. / 140), {});
    if (std::abs(std::remainder(sample.songBeat, 1.)) > .08) return 6;
  }
  // A small but sustained tempo difference accumulates many beats of
  // error on a long file. Do not round both halves to the opening BPM.
  track.energy.fill(0., 22000);
  pulse(0, 10000, 132, 1.);
  pulse(10000, 22000, 133, .65);
  track.tempo.build(track.energy.constData(), int(track.energy.size()), 132, 0);
  if (track.tempo.empty()) return 7;
  double bpm;
  auto beats = track.tempo.beatAt(20000, bpm) - track.tempo.beatAt(14000, bpm);
  if (std::abs(beats - 133) > .1) return 8;
  track.energy.fill(0.);
  pulse(0, 22000, 132, 1.);
  track.tempo.build(track.energy.constData(), int(track.energy.size()), 132, 0);
  if (!track.tempo.empty()) return 9;
  std::puts("File tempo changes, subdivision stability and seek continuity passed");
}
