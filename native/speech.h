#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// One sample per 20 ms from the existing meter. No audio is retained.
// Require pauses between syllables and reject regularly spaced accents.
class Conversation {
  std::array<double, 150> levels{};
  int n = 0, votes = 0;
  double age = -1;
  int quiet = 0, sustained = 0;
  double peak = 0;
  bool speechLike() const {
    auto sorted = levels;
    std::sort(sorted.begin(), sorted.end());
    double ref = sorted[132];
    if (ref < .001 || sorted[12] > ref*.26 || sorted[69] > ref*.77 ||
        sorted[100] < ref*.19) return false;
    int pauses = 0, gap = 0;
    std::array<double,150> attacks{};
    for (int i = 1; i < 150; ++i) {
      if (levels[i] < .23*ref) ++gap;
      else {
        if (gap >= 2) ++pauses;
        gap = 0;
      }
      attacks[i] = std::max(0., std::min(1.,levels[i]/ref) -
                                  std::min(1.,levels[i-1]/ref));
    }
    if (pauses < 2) return false;
    for (int lag=13; lag<=42; ++lag) {
      double ab=0, aa=0, bb=0;
      for (int i=lag; i<150; ++i) {
        double a=attacks[i], b=attacks[i-lag];
        ab+=a*b; aa+=a*a; bb+=b*b;
      }
      if (ab>.49*std::sqrt(aa*bb)) return false;
    }
    return true;
  }
public:
  double advance(double rms) {
    levels[n++] = rms;
    peak = std::max(peak*.993, rms);
    quiet = rms<.0002 ? quiet+1 : 0;
    sustained = rms > peak*.12 ? sustained+1 : 0;
    if (quiet >= 95 || sustained >= 110) {
      votes=0;
      age=-1;
    }
    if (n==150) {
      n=0;
      if (speechLike()) votes=std::min(6,votes+1);
      else votes=std::max(0,votes-2);
      if (votes>=5 && age<0) age=0;
      if (votes<3) age=-1;
    }
    if (age>=0) age+=.02;
    return age;
  }
};

// Briefly write, pause to think, then put the book away. Leave plenty of
// time between repetitions even during a long uninterrupted conversation.
inline int notebookPose(double seconds) {
  if (seconds < 0) return -1;
  double t = std::fmod(seconds, 36.);
  if (t >= 6.5) return -1;
  if (t < .24 || t > 6.26) return 0;
  if (t < .55 || t > 5.94) return 1;
  if ((t > 2.4 && t < 3.1) || t > 5.2) return 5;
  constexpr int writing[] = {2,3,4,3,2,3,4,4};
  return writing[int(t*7)%8];
}
