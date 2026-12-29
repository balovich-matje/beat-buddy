#pragma once
#include "art.h"
#include "footwork.h"

inline Step danceStep(const Skin &skin, const Beat &music, int dance, const JumpIntensity &jump = {}) {
  if (dance == 11 && skin.hardjump())
    return skin.frames.size() == 299 ? jumpTricks(music, jump) : jumpSecond(music, jump);
  if (dance == 2 && skin.spins())
    return jumpCombo(music, jump.turns, jump.fastTrack);
  if (dance == 2 && skin.wheels())
    return jumpWheels(music);
  if (dance == 1 && skin.glide())
    return Glide::shuffle(music);
  if (dance == 3 && skin.dashWave())
    return plantedGroove(music);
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
