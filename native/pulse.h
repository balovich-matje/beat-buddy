#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Live beat grid. Onsets provide evidence for a repeating pulse, never
// permission to jump directly to the next animation key.
class Pulse {
  static constexpr int hz = 50;
  static constexpr int capacity = 6 * hz;
  static constexpr int minBpm = 90, maxBpm = 220;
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
    auto correlation = [&](int lag, int window) {
      double sum = 0, a = 0, b = 0;
      for (int i = std::max(lag, count - window); i < count; i++) {
        double x = onset[i] - mean, y = onset[i - lag] - mean;
        sum += x * y;
        a += x * x;
        b += y * y;
      }
      return sum / std::max(.000001, std::sqrt(a * b));
    };
    std::array<double, longestLag> corr{};
    for (int lag = 60 * hz / maxBpm; lag < std::min(count - 25, longestLag);
         ++lag)
      corr[lag] = correlation(lag, count);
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
      if (bpm <= 180 && value > bestScore) {
        bestScore = value;
        best = bpm;
      }
    }
    // A fast four-on-the-floor pulse can also produce peaks at half
    // speed and at two thirds (three fast beats span two slower ones).
    // Require both aliases before overriding a plausible ordinary tempo.
    int fast = 181;
    auto evidence = [&](int bpm) { return support[bpm - minBpm]; };
    for (int bpm = fast + 1; bpm <= maxBpm; ++bpm)
      if (evidence(bpm) > evidence(fast))
        fast = bpm;
    const double strength = evidence(fast);
    const bool triplet = std::abs(best * 1.5 - fast) < 4;
    // Evenly spaced strong accents can also support a direct fast
    // reading. Reject a loud kick alternating with a much weaker hat.
    double even = 0, odd = 0, total = 0;
    if (strength > 1.25) {
      const double period = 60. * hz / fast;
      const int peak =
          int(std::max_element(weight.begin(), weight.begin() + count) -
              weight.begin());
      for (int i = 0; i < count; ++i) {
        total += weight[i];
        const double beat = (i - peak) / period;
        if (std::abs(beat - std::round(beat)) < .15)
          (int(std::round(beat)) % 2 ? odd : even) += weight[i];
      }
    }
    const bool direct = even + odd > .75 * total &&
                        std::min(even, odd) > .82 * std::max(even, odd) &&
                        strength > 1.25 && strength >= .92 * bestScore &&
                        corr[int(std::round(60. * hz / fast))] > .45;
    // Keep an established fast pulse through weaker sections as long
    // as the fast peak stays close and explains the slower subdivision.
    const bool coast = locked && tempo > 180 && std::abs(tempo - fast) < 4 &&
                       (triplet || std::abs(2 * best - fast) < 4) &&
                       strength > .32 && strength > .68 * bestScore;
    // Starting inside a fast dance passage can leave only a few attacks.
    // Resolve the 3:2 alias when the faster grid wins by a clear margin
    // and also explains the next two subdivisions.
    const bool entering = !locked && triplet && strength > .55 &&
                          strength > 1.1 * bestScore &&
                          evidence((fast + 1) / 2) > .32 * strength &&
                          corr[int(std::round(60. * hz / fast))] > .25;
    if (direct || coast || entering ||
        (triplet && (!locked || std::abs(2 * tempo - fast) > 4) &&
         bestScore > 1.02 * strength && strength > .55 &&
         strength > .73 * bestScore &&
         evidence((fast + 1) / 2) > .47 * strength &&
         evidence((2 * fast + 1) / 3) > .44 * strength)) {
      best = fast;
      bestScore = strength * 1.4;
    }
    // Compare bass-weighted phase concentration before accepting a
    // 4:3 subdivision or promoting a 3:2 rhythm to a fast dance tempo.
    // Only defend a well-established beat against a 3:2 challenger
    // (or its half-time reading). Keep cold starts free to acquire
    // genuine fast kicks.
    bool phaseSupported = false;
    const bool fastTriplet = locked && count == capacity &&
                             std::abs(1.5 * tempo - fast) < 4 &&
                             (best == fast || std::abs(2 * best - fast) < 4);
    if (bestScore > .3 &&
        (fastTriplet || (best >= 120 && best <= 180 && !triplet))) {
      const int slow = fastTriplet ? (2 * fast + 1) / 3 : (3 * best + 2) / 4;
      auto coherence = [&](int bpm) {
        double x = 0, y = 0, mass = 0;
        const double w = 6.283185307 * bpm / (60 * hz);
        for (int i = 0; i < count; ++i) {
          mass += weight[i];
          x += weight[i] * std::cos(w * i);
          y += weight[i] * std::sin(w * i);
        }
        return std::hypot(x, y) / std::max(.000001, mass);
      };
      const double beats = coherence(slow), subdivisions = coherence(best);
      // Thin breaks can retain subdivisions after the bass fades.
      // Demand a distinct accent on the challenger before speeding up.
      if (!fastTriplet && locked && std::abs(tempo - slow) <= 2 &&
          evidence(slow) > .4 * bestScore &&
          subdivisions < .14 && beats > .5 * subdivisions) {
        votes = 0;
        return;
      }
      if (evidence(slow) > .25 * bestScore &&
          beats > (fastTriplet ? .22 : .055) && beats > 1.6 * subdivisions) {
        // Recover quickly when the current lock is the subdivision.
        phaseSupported = std::abs(best - tempo) < 4;
        best = slow;
        bestScore += std::min(.35, beats - subdivisions);
      }
    }
    // A six-second clock can trail an accelerating drummer by several
    // beats. When support is weak, let the last two seconds of attacks
    // steer within the current tempo neighborhood, never to a new alias.
    if (locked && count == capacity && bestScore < .31) {
      const int center = int(std::round(tempo));
      const int radius = int(std::round(.07 * tempo));
      auto recent = [&](int bpm) {
        double sum = 0;
        for (int n = 1; n <= 4; ++n) {
          const int lag = int(std::round(n * 60. * hz / bpm));
          sum += correlation(lag, 2 * hz);
        }
        return sum;
      };
      const double current = recent(center);
      double peak = current;
      int nearby = center;
      for (int bpm = std::max(minBpm, center - radius);
           bpm <= std::min(maxBpm, center + radius); ++bpm) {
        const double value = recent(bpm);
        if (value > peak) {
          peak = value;
          nearby = bpm;
        }
      }
      if (peak > .65 && peak > current + .22) {
        tempo += std::clamp(.2 * (nearby - tempo), -.8, .8);
        votes = 0;
        return;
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
      // A 3:2 alias shares every third kick. Prefer the established
      // faster grid on a near tie, but allow a sustained faster pulse
      // to displace a slower initial estimate.
      const bool faster = std::abs(best - 1.5 * tempo) < 3 &&
                          bestScore > .8 && lead > .025;
      const bool slower = std::abs(1.5 * best - tempo) < 3 && lead < .17;
      if (locked && !phaseSupported &&
          (slower || (!faster && lead < .12 &&
                      (bestScore < 1.05 || lead < .025)))) {
        votes = 0;
        return;
      }
      votes = std::abs(best - candidate) <= 3 ? votes + 1 : 1;
      candidate = best;
      // A short four-against-three fill can briefly dominate both
      // channels. Wait for sustained evidence before changing grids.
      const bool fill = std::abs(3 * best - 4 * tempo) < 7 &&
                        (bestScore < .65 || lead < .82 * bestScore);
      int required = lead > .12 ? 6 : faster ? 16 : 48;
      if (fill)
        required = std::max(32, required);
      if (!locked || phaseSupported)
        required = 4;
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
        settling = 7; // 140 ms of startup transients.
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
