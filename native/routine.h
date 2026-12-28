#pragma once
#include "art.h"
#include "footwork.h"

inline Step danceStep(const Skin &skin, const Beat &music, int dance, const JumpIntensity &jump = {}) {
  if (dance == 11 && skin.hardjump()) {
    // One four-count phrase. Contacts land at 0, 6, 12 and 18.
    const double beat = std::max(0., music.songBeat);
    const int cell = int(std::fmod(beat, 4.) * 6);
    const double hop = std::sin(std::fmod(beat, 1.) * 3.141592653589793);
    return {243 + cell, false, 0., .018 * hop * hop};
  }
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
