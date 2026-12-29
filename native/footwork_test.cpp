#include "footwork.h"
#include <set>

int main() {
  // A live shuffle must keep pace across the old 129 BPM ceiling. Inject
  // one late onset and ensure we ease back without reversing or jumping.
  for (int bpm : {95, 129, 132, 133, 150, 175, 180, 195}) {
    ShuffleClock clock;
    Beat beat;
    beat.bpm = bpm;
    const double stride = bpm * .016 / 60.;
    for (int tick = 0; tick < 4000; ++tick) {
      const double target = tick * stride;
      beat.songBeat = target + (tick == 180 ? .37 : 0.);
      const double prior = clock.phase;
      const double position = clock.advance(beat, tick * .016).songBeat;
      if (tick && std::abs(position - prior - stride) > .15 * stride)
        return 1;
      if (tick > 300 && std::abs(position - target) > .01)
        return 2;
    }
  }

  // Measure the same support at mid-hold on both glides, in both directions.
  for (double start : {2., 4., 26., 28.}) {
    Beat beat;
    beat.motion = Motion::Dance;
    double first = 0.;
    for (int i = 0; i < 6; ++i) {
      beat.songBeat = start + (i + .5) / 3.;
      auto step = Glide::shuffle(beat);
      constexpr int toe[] = {48, 28, 9, -46, 0, 0, 0, 0, 0, -25, 42, -9};
      if (step.frame < 207 || step.frame > 218 || !toe[step.frame - 207])
        return 3;
      const double contact = step.slide + (step.reverse ? -.9 : .9) *
                                                 toe[step.frame - 207] / 512;
      if (!i) first = contact;
      if (std::abs(contact - first) > .003)
        return 4;
    }
  }

  // A full turn flows through the last front key to the knee drive.
  for (int bpm : {95, 133, 175}) {
    for (int laps : {1, 2}) {
      if (laps == 2 && bpm > 160) continue;
      JumpIntensity jump;
      jump.turns = laps;
      jump.fastTrack = bpm > 160;
      Beat beat;
      beat.bpm = bpm;
      int prior = -1, turns = 0;
      bool drive = false;
      for (int tick = 0; tick < 400; ++tick) {
        beat.songBeat = tick / 100.;
        auto step = jumpTricks(beat, jump);
        if (step.frame == prior) continue;
        prior = step.frame;
        if (prior >= 227 && prior <= 234) {
          if (prior != 227 + turns % 8) return 5;
          ++turns;
        } else if (turns == laps * 8 + 1 && !drive) {
          if (prior != 268 && prior != 269) return 6;
          drive = true;
        }
      }
      if (!drive || turns != laps * 8 + 1) return 7;
    }
  }

  // Newer packs can combine chest pops with the full planted upper-body set.
  std::set<int> vocabulary;
  Beat groove;
  groove.motion = Motion::Dance;
  for (int half = 0; half < 64; ++half) {
    groove.songBeat = half * .5;
    const auto step = plantedGroove(groove);
    vocabulary.insert(step.frame);
    groove.songBeat += 32;
    const auto mirror = plantedGroove(groove);
    if (step.frame != mirror.frame || step.reverse == mirror.reverse ||
        step.slide != 0 || (step.frame < 175 && (step.frame < 47 || step.frame > 54)) ||
        step.frame > 198) return 10;
  }
  if (vocabulary.size() != 32) return 11;
  groove.motion = Motion::Sway;
  vocabulary.clear();
  for (int half = 0; half < 32; ++half) {
    groove.songBeat = half * .5;
    vocabulary.insert(plantedGroove(groove).frame);
  }
  if (vocabulary.size() < 20 || vocabulary.count(53)) return 12;

  // Distinct four-beat combinations, repeated on the opposite lead.
  Beat beat;
  beat.motion = Motion::Dance;
  std::set<std::array<int,8>> phrases;
  int locks = 0;
  for (int bar = 0; bar < 8; ++bar) {
    std::array<int,8> phrase{};
    for (int i = 0; i < 8; ++i) {
      beat.songBeat = 4 * bar + .5 * i;
      const auto step = armDance(beat, 5);
      phrase[i] = step.frame;
      locks += step.frame == 109;
      beat.songBeat += 32;
      const auto mirror = armDance(beat, 5);
      if (step.frame != mirror.frame || step.reverse == mirror.reverse)
        return 8;
    }
    phrases.insert(phrase);
  }
  if (phrases.size() != 8 || locks != 2) return 9;
}
