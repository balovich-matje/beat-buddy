#pragma once
#include "audio.h"
#include "file_tempo.h"
struct Plan {
  QAudioDecoder decoder;
  QVector<Beat> spectrum;
  QVector<double> energy;
  QVector<int> drops;
  QVector<Motion> motion;
  Meter analyzer;
  FileTempo tempo;
  double period = 0, offset = 0, bass = 0, power = 0;
  int samples = 0;
  Plan() {
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, &decoder, [this] {
      auto buf = decoder.read();
      if (!buf.isValid())
        return;
      auto f = buf.format();
      int rate = f.sampleRate(), n = rate / 100;
      QVector<float> values(buf.frameCount());
      int start = 0;
      for (int i = 0; i < values.size(); i++) {
        float x = f.normalizedSampleValue(buf.constData<char>() +
                                          i * f.bytesPerFrame());
        values[i] = x;
        bass += (800. / rate) * (x - bass);
        power += bass * bass;
        if (++samples >= n) {
          analyzer.feed(values.constData() + start, i - start + 1, 1, rate);
          start = i + 1;
          energy.append(sqrt(power / n));
          if (energy.size() % 3 == 0)
            spectrum.append(analyzer.read());
          power = 0;
          samples = 0;
        }
      }
      if (start < values.size())
        analyzer.feed(values.constData() + start, values.size() - start, 1,
                      rate);
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &decoder,
                     [this] { analyze(); });
  }
  ~Plan() { decoder.stop(); }
  void open(QUrl url) {
    decoder.stop();
    energy.clear();
    tempo.clear();
    spectrum.clear();
    drops.clear();
    motion.clear();
    period = bass = power = samples = 0;
    analyzer.reset();
    decoder.setSource(url);
    decoder.start();
  }
  void analyze() {
    if (energy.size() < 300)
      return;
    double best = 0;
    auto scan = [&](int bpm) {
      double p = 6000. / bpm, hist[32] = {};
      for (int i = 1; i < qMin(9000, int(energy.size())); i++)
        hist[qMin(31, int(fmod(i, p) / p * 32))] +=
            qMax(0., energy[i] - energy[i - 1]);
      for (int k = 0; k < 32; k++)
        if (hist[k] > best) {
          best = hist[k];
          period = p;
          offset = k * p / 32;
        }
    };
    for (int bpm = 90; bpm <= 220; bpm++)
      scan(bpm);
    // A drummer can drift enough that no single 90-second phase bin
    // dominates. In that case trust a consistent local pulse over a weak
    // histogram peak. Keep a single continuous clock for file playback.
    double rises = 0;
    for (int i = 1; i < qMin(9000, int(energy.size())); ++i)
      rises += qMax(0., energy[i] - energy[i - 1]);
    if (best > 0 && best * 32 < 2 * rises && spectrum.size() > 1000) {
      QVector<double> tempos;
      for (int i = 200; i < spectrum.size(); i += 10)
        tempos << spectrum[i].bpm;
      std::sort(tempos.begin(), tempos.end());
      int bpm = qRound(tempos[tempos.size() / 2]);
      auto agreement = std::count_if(tempos.begin(), tempos.end(),
                                     [bpm](double v) { return std::abs(v - bpm) <= 3; });
      if (bpm >= 90 && bpm <= 220 && agreement * 2 > tempos.size() &&
          std::abs(bpm - 6000 / period) > 2) {
        best = 0;
        scan(bpm);
      }
    }
    if (period > 0)
      tempo.build(energy.constData(), int(energy.size()), 6000 / period, offset);
    auto sorted = energy;
    std::sort(sorted.begin(), sorted.end());
    double ref = sorted[sorted.size() * 85 / 100];
    QVector<double> sums{0};
    for (double e : energy)
      sums << sums.last() + e;
    // Use track-wide bass strength so a quiet passage cannot normalize itself
    // into a chorus. Hysteresis keeps individual kicks from switching modes.
    ref = qMax(ref, .001);
    Motion mode = Motion::Rest;
    for (int i = 0; i < energy.size(); ++i) {
      int start = qMax(0, i - 75), end = qMin(int(energy.size()), i + 25);
      double drive = (sums[end] - sums[start]) / ((end - start) * ref);
      if (drive < .17)
        mode = Motion::Rest;
      else if (drive > .59 || (mode == Motion::Dance && drive > .46))
        mode = Motion::Dance;
      else if (drive > .23 || mode != Motion::Rest)
        mode = Motion::Sway;
      motion << mode;
    }
    // Require six restrained seconds and two strong seconds after onset.
    // Choose the sharpest transition.
    double bestRise = 0;
    for (int i = 600; i + 200 < energy.size(); ++i) {
      double pre = (sums[i] - sums[i - 600]) / (600 * ref);
      double first = (sums[i + 100] - sums[i]) / (100 * ref);
      double second = (sums[i + 200] - sums[i + 100]) / (100 * ref);
      if (pre > .42 || first < .62 || second < .58 ||
          first - pre < .34 || energy[i] < .72 * ref)
        continue;
      double rise = sums[i + 50] + sums[i - 50] - 2 * sums[i];
      if (drops.empty() || i - drops.last() > 1200) {
        drops << i;
        bestRise = rise;
      } else if (i - drops.last() < 100 && rise > bestRise) {
        drops.last() = i;
        bestRise = rise;
      }
    }
  }
  Beat at(qint64 ms, Beat live) {
    int t = qMax(0, int(ms / 10));
    if (t / 3 < spectrum.size())
      live = spectrum[t / 3];
    if (period > 0) {
      live.beat = qMax(0., (t - offset) / period);
      // Keep sub-frame timing for glides instead of snapping to 10 ms bins.
      live.songBeat = qMax(0., (ms / 10. - offset) / period);
      live.bpm = 6000 / period;
      if (!tempo.empty()) {
        live.songBeat = live.beat = qMax(0., tempo.beatAt(ms / 10., live.bpm));
      }
      live.kickEntrance = live.bassPulse = false; // Track-wide energy is already normalized.
      live.motion = motion.value(t, Motion::Rest);
      live.drop = false;
      for (int hit : drops)
        if (t >= hit && t < hit + 4 * 6000 / live.bpm) {
          live.beat = (t - hit) * live.bpm / 6000;
          live.drop = true;
          break;
        }
    }
    live.active = true;
    return live;
  }
};