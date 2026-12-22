#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Live beat grid. Onsets provide evidence for a repeating pulse, never
// permission to jump directly to the next animation key.
class Pulse {
  static constexpr int hz = 50;
  static constexpr int capacity = 6 * hz;
  static constexpr int minBpm = 90, maxBpm = 180;
  static constexpr int longestLag = 4 * 60 * hz / minBpm + 2;
  std::array<double, capacity> onset{}, weight{};
  double target = 0;
  bool aligned = false;
  int count = 0, sinceUpdate = 0;
  double tempo = 125, position = 0, correction = 0;
  bool locked = false;
  int silence = hz, settling = 0;
  int recovery = 0;
  int candidate = 0, votes = 0;
  std::array<double, maxBpm - minBpm + 1> support{};

  void estimate() {
    // Autocorrelation of attack strength. Reward intervals that also
    // explain the next few repetitions, even when a kick is missing.
    double mean = 0;
    for (int i = 0; i < count; i++)
      mean += onset[i];
    mean /= count;
    if (mean < .0001) {
      // Let the clock coast through silence. Forget stale confidence so
      // the next track can establish its own grid at startup speed.
      support.fill(0);
      locked = aligned = false;
      votes = 0;
      return;
    }
    std::array<double, longestLag> corr{};
    for (int lag = 60 * hz / maxBpm; lag < std::min(count - 25, longestLag);
         lag++) {
      double sum = 0, a = 0, b = 0;
      for (int i = lag; i < count; i++) {
        double x = onset[i] - mean, y = onset[i - lag] - mean;
        sum += x * y;
        a += x * x;
        b += y * y;
      }
      corr[lag] = sum / std::max(.000001, std::sqrt(a * b));
    }
    auto score = [&](double bpm) {
      double total = 0;
      for (int n = 1; n <= 4; n++) {
        double delay = n * 60 * hz / bpm;
        int j = int(delay);
        double frac = delay - j;
        total += (corr[j] * (1 - frac) + corr[j + 1] * frac) * (1 - .14 * n);
      }
      return total;
    };
    double bestScore = 0;
    int best = minBpm;
    for (int bpm = minBpm; bpm <= maxBpm; bpm++) {
      auto &value = support[bpm - minBpm];
      value += (locked ? .12 : .4) * (score(bpm) - value);
      if (value > bestScore) {
        bestScore = value;
        best = bpm;
      }
    }
    if (bestScore < .22) {
      votes = 0;
      return;
    }
    // Recheck every 200 ms. A clear challenger needs six votes,
    // a near tie must hold up for several bars (e.g. triplet rhythms).
    if (!locked || std::abs(best - tempo) > 5) {
      const double lead = bestScore - support[int(std::round(tempo)) - minBpm];
      if (locked && lead < .12 && (bestScore < 1.05 || lead < .025)) {
        votes = 0;
        return;
      }
      votes = std::abs(best - candidate) <= 3 ? votes + 1 : 1;
      candidate = best;
      const int required = !locked ? 4 : (lead > .12 ? 6 : 48);
      if (votes < required)
        return;
      tempo = best;
      aligned = false;
      locked = true;
    } else if (std::abs(best - tempo) > .2)
      tempo += .22 * (best - tempo);
    votes = 0;

    double period = 60 * hz / tempo;
    // After a bass entrance, look for two matching recent attacks.
    // The six-second vote can still be dominated by the buildup.
    if (recovery > 0 && aligned) {
      double peak = 0, sum = 0, offset = 0;
      for (int k = 0; k < period; ++k) {
        int i = count - 1 - k, j = i - int(std::round(period));
        const double previous =
            std::max({weight[j - 1], weight[j], weight[j + 1]});
        const double pair = std::min(weight[i], previous);
        sum += pair;
        if (pair > peak) {
          peak = pair;
          offset = k;
        }
      }
      if (peak > 3 * sum / period) {
        target = std::remainder((offset + 1) / period - position, 1.);
        correction = std::clamp(target * 3., -tempo / 240., tempo / 240.);
        return;
      }
    }
    // Outside recovery, limit phase correction to 0.2 beats per second.
    double strongest = 0, error = 0;
    for (int offset = 0; offset < period; offset++) {
      double strength = 0;
      double delta = std::remainder((offset + 1) / period - position, 1.);
      if (aligned)
        delta = target + std::remainder(delta - target, 1.);
      for (double k = offset; k < count - 2; k += period) {
        int i = count - 1 - int(std::round(k));
        strength += weight[i] +
                    .5 * (weight[i - 1] + (i + 1 < count ? weight[i + 1] : 0));
      }
      if (aligned && std::abs(delta - target) > .18)
        strength *= .65;
      if (strength > strongest) {
        strongest = strength;
        error = delta;
      }
    }
    if (strongest > 0) {
      target = aligned ? target + .35 * (error - target) : error;
      aligned = true;
      correction = std::clamp(target * 1.8, -.20, .20);
    }
  }

public:
  void bassEntrance() { recovery = 3 * hz; }
  void advance(double attack, double accent, double elapsed = 1. / hz) {
    if (count == capacity)
      std::move(onset.begin() + 1, onset.end(), onset.begin());
    if (count == capacity)
      std::move(weight.begin() + 1, weight.end(), weight.begin());
    weight[std::min(count, capacity - 1)] = accent;
    // The first level jump after silence can dominate several seconds of
    // correlation. Keep it for phase, but let repeated sounds set the tempo.
    if (attack > .001) {
      if (!locked && silence >= hz && attack > .25)
        settling = 7; // 140 ms, shorter than half a beat at 180 BPM.
      silence = 0;
    } else if (silence < hz)
      ++silence;
    onset[std::min(count, capacity - 1)] = settling ? 0 : attack;
    if (settling)
      --settling;
    count = std::min(capacity, count + 1);
    if (recovery)
      --recovery;
    position += (tempo / 60 + correction) * elapsed;
    target -= correction * elapsed;
    correction *= .96;
    if (++sinceUpdate >= 10 && count >= 75) {
      sinceUpdate = 0;
      estimate();
    }
  }
  double bpm() const { return tempo; }
  double beat() const { return position; }
};

// Audio callbacks may deliver several windows together. Interpolate at
// display cadence and never step over an entire Dab release (0.22 beats).
struct LiveBeatDisplay {
  double previousTime = -1, position = 0, previousInput = 0;
  double advance(double input, double bpm, double now) {
    const double dt = now - previousTime;
    if (previousTime < 0 || dt > .3 || input < previousInput) {
      position = input;
    } else if (dt > 0) {
      const double expected = dt * bpm / 60.;
      const double predicted = position + expected;
      const double correction =
          std::clamp((input - predicted) * .25, -expected * .3, expected * .3);
      double budget = std::clamp(input + .10 * bpm / 60. - position, 0., .18);
      position += std::clamp(expected + correction, 0., budget);
    }
    previousTime = now;
    previousInput = input;
    return position;
  }
};
