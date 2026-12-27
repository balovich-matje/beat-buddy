#pragma once
#include "art.h"
#include "footwork.h"

// Hardjump study. Each row is one foot contact, the rebound and the
// weight transfer into the next contact. Never substitute a drop motif.
inline Step hardjump(const Beat &music, bool six) {
  struct StepCycle { int contact, rebound, transfer; };
  constexpr StepCycle four[] = {
      {251, 252, 256}, {253, 254, 257},
      {255, 252, 254}, {257, 258, 256}};
  constexpr StepCycle longer[] = {
      {243, 250, 246}, {245, 252, 258}, {255, 252, 257},
      {248, 254, 252}, {249, 246, 244}, {247, 250, 248}};
  const double b = std::max(0., music.songBeat);
  const int beat = int(b);
  const double phase = b - beat;
  const auto &step = six ? longer[beat % 6] : four[beat % 4];
  const int pose = phase < .3125 ? step.contact
                   : phase < .6875 ? step.rebound : step.transfer;
  // The planted foot stays down briefly before pushing into the hop.
  const double air = std::clamp((phase - .18) / .82, 0., 1.);
  const double lift = (music.motion == Motion::Rest ? .028 : .05) *
                      4 * air * (1 - air);
  return {pose, false, 0., lift};
}

inline Step danceStep(const Skin &skin, const Beat &music, int dance, const JumpIntensity &jump = {}) {
  if ((dance == 11 || dance == 12) && skin.hardjump())
    return hardjump(music, dance == 12);
  if (dance == 2 && skin.spins())
    return jumpCombo(music, jump.turns, jump.fastTrack);
  if (dance == 2 && skin.wheels())
    return jumpWheels(music);
  if (dance == 1 && skin.glide())
    return Glide::shuffle(music);
  if (dance == 10 && skin.metal())
    return metalDance(music);
  if (dance == 0 && skin.industrialFootwork())
    return freestyle(music, skin.frames.size());
  if (dance == 9 && skin.dashWave())
    return dashWave(music);
  if (dance >= 7 && skin.bonusSteps())
    return bonusDance(music, dance);
  if (dance >= 4)
    return armDance(music, dance, skin.industrialFootwork());
  return footwork(music, dance, skin.extendedSteps, skin.shuffleSteps,
                  skin.jumpTurns());
}
