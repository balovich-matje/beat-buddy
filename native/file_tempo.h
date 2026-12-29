#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// All times here are in 10 ms bass-energy bins. Keep the short file's
// existing beat grid unless several overlapping windows agree on a change.
class FileTempo {
  static constexpr int hop = 400, radius = 800, stride = 4;
  static constexpr int low = 90, high = 220;
  static constexpr double tau = 6.283185307179586;
  struct Knot {
    double beat, bpm;
  };
  std::vector<Knot> knots;

public:
  void clear() { knots.clear(); }
  bool empty() const { return knots.empty(); }

  void build(const double *energy, int size, double base, double offset) {
    clear();
    if (size < 2 * radius + 8 * hop || base <= 0) return;

    // Reuse the same Fourier basis across windows. Integrate bass attacks
    // at 25 Hz, retaining both the beat and its second harmonic.
    constexpr int bins = 2 * radius / stride;
    struct Basis { float x, y, x2, y2; };
    std::vector<std::array<Basis, bins>> basis(high + 1);
    for (int bpm = low; bpm <= high; ++bpm)
      for (int j = 0; j < bins; ++j) {
        double angle = tau * bpm / 6000 * (j * stride - radius + 1.5);
        double x = std::cos(angle), y = std::sin(angle);
        basis[bpm][j] = {float(x), float(y), float(x*x - y*y), float(2*x*y)};
      }
    struct Window { int bpm; double phase, strength; };
    std::vector<Window> windows;
    for (int center = radius; center + radius <= size; center += hop) {
      std::array<float, bins> onset{};
      double total = 0;
      for (int j = 0; j < 2 * radius; ++j) {
        int i = center - radius + j;
        double rise = i < 2 ? 0 : std::max(0., energy[i] - energy[i - 2]);
        onset[j / stride] += float(rise);
        total += rise;
      }
      Window best{};
      double rank = 0;
      if (total > .01) {
        for (int bpm = low; bpm <= high; ++bpm) {
          double x = 0, y = 0, x2 = 0, y2 = 0;
          for (int j = 0; j < bins; ++j) {
            const auto &b = basis[bpm][j];
            x += onset[j] * b.x;
            y += onset[j] * b.y;
            x2 += onset[j] * b.x2;
            y2 += onset[j] * b.y2;
          }
          const double strength = std::hypot(x, y) / total;
          // A second harmonic alone cannot distinguish half-speed from
          // the main beat. Require evidence on the fundamental too.
          double score = strength + .35 * std::hypot(x2, y2) / total;
          if (strength < .11) continue;
          if (std::abs(base - bpm) <= 3) score *= 1.25;
          if (score > rank) {
            rank = score;
            best = {bpm, -std::atan2(y, x) / tau, strength};
          }
        }
      }
      windows.push_back(best);
    }

    // Require sustained evidence in adjacent windows. Faster hats can
    // dominate the pulse for an entire phrase, so demand a stronger
    // consensus for large changes and avoid following exact subdivisions.
    int bpm = int(std::round(base));
    std::vector<int> local;
    for (int i = 0; i < int(windows.size()); ++i) {
      const int middle = std::clamp(i, 4, int(windows.size()) - 5);
      std::array<int, 9> votes{};
      for (int j = 0; j < 9; ++j)
        votes[j] = windows[middle - 4 + j].bpm;
      std::sort(votes.begin(), votes.end());
      const int next = votes[4];
      int agree = 0, strong = 0;
      for (int j = middle - 4; j <= middle + 4; ++j) {
        if (std::abs(windows[j].bpm - next) <= 1) {
          ++agree;
          if (windows[j].strength > .55) ++strong;
        }
      }
      const bool subdivision = std::abs(next - 2*bpm) <= 2 ||
                               std::abs(2*next - 3*bpm) <= 3 ||
                               std::abs(3*next - 4*bpm) <= 3;
      if (next && agree >= (std::abs(next - bpm) > 5 ? 8 : 7) &&
          (!subdivision || strong >= 6)) {
        // Offline playback can apply a confirmed switch at the first
        // matching window instead of lagging behind by several bars.
        if (std::abs(next - bpm) > 2)
          for (int j = i - 1; j >= 0 && j >= i - 4 &&
               std::abs(windows[j].bpm - next) <= 1; --j)
            local[j] = next;
        bpm = next;
      }
      local.push_back(bpm);
    }
    if (std::all_of(local.begin(), local.end(), [base](int b) {
          return std::abs(b - base) < .9;
        })) return;
    // Integrate first, then gently correct phase. Bound the correction
    // to keep the unwrapped clock monotone even across ambiguous breaks.
    for (int i = 0; i < int(local.size()); ++i) {
      bpm = local[i];
      double beat = knots.empty() ? (radius - offset) * bpm / 6000.
                                  : knots.back().beat + hop * (bpm + knots.back().bpm) / 12000.;
      auto &w = windows[i];
      if (std::abs(w.bpm - bpm) <= 1 && w.strength >= .15) {
        const double error = std::remainder(w.phase - beat, 1.);
        beat += knots.empty() ? error : std::clamp(error * .75, -.12, .12);
      }
      knots.push_back({beat, double(bpm)});
    }

  }

  // Interpolate unwrapped beat numbers. Queries are stateless, so seeking
  // gives exactly the same answer as playing through a tempo transition.
  double beatAt(double t, double &bpm) const {
    const double index = (t - radius) / hop;
    const int i = std::clamp(int(index), 0, int(knots.size()) - 1);
    const auto &k = knots[i];
    bpm = k.bpm;
    if (index >= 0 && i + 1 < int(knots.size()))
      bpm = (knots[i + 1].beat - k.beat) * 6000 / hop;
    return k.beat + (index - i) * hop * bpm / 6000;
  }
};
