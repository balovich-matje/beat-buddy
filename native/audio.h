#pragma once
#include "pulse.h"
#include "speech.h"
#include <QtMultimedia>
#include <array>
#include <cmath>
#include <functional>
#include <mutex>
using Feed = std::function<void(const float *, int, int, int)>;
#ifdef Q_OS_MACOS
bool beginTap(Feed, const QString &bundle = {}, bool exclude = false);
bool canFilterApps();
QMap<QString, QString> runningApps();
void stopTap();
void desktops(void *, bool);
#elif defined(Q_OS_WIN)
#include <audioclient.h>
#include <future>
#include <mmdeviceapi.h>
#include <thread>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
inline std::jthread worker;
inline void stopTap() { worker = std::jthread(); }
inline bool beginTap(Feed send) {
  auto ready = std::make_shared<std::promise<bool>>();
  auto f = ready->get_future();
  worker = std::jthread([ready, send](std::stop_token token) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
      ready->set_value(false);
      return;
    }
    struct Cleanup {
      ~Cleanup() { CoUninitialize(); }
    } cleanup;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> endpoint;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> stream;
    WAVEFORMATEX *fmt = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr,
                                CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(
            devices->GetDefaultAudioEndpoint(eRender, eConsole, &endpoint)) ||
        FAILED(endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                  (void **)client.GetAddressOf())) ||
        FAILED(client->GetMixFormat(&fmt))) {
      ready->set_value(false);
      return;
    }
    int ch = fmt->nChannels, rate = fmt->nSamplesPerSec;
    bool ok =
        fmt->wBitsPerSample == 32 &&
        (fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
         (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
          reinterpret_cast<WAVEFORMATEXTENSIBLE *>(fmt)->SubFormat.Data1 ==
              3)) &&
        SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                     AUDCLNT_STREAMFLAGS_LOOPBACK, 1000000, 0,
                                     fmt, nullptr));
    CoTaskMemFree(fmt);
    if (!ok || FAILED(client->GetService(IID_PPV_ARGS(&stream))) ||
        FAILED(client->Start())) {
      ready->set_value(false);
      return;
    }
    ready->set_value(true);
    while (!token.stop_requested()) {
      UINT32 n = 0;
      if (FAILED(stream->GetNextPacketSize(&n)))
        break;
      if (!n) {
        Sleep(6);
        continue;
      }
      BYTE *data = nullptr;
      DWORD flags = 0;
      if (FAILED(stream->GetBuffer(&data, &n, &flags, nullptr, nullptr)))
        break;
      if (data && !(flags & AUDCLNT_BUFFERFLAGS_SILENT))
        send((float *)data, n * ch, ch, rate);
      stream->ReleaseBuffer(n);
    }
    client->Stop();
  });
  return f.get();
}
#else
inline QProcess *monitor = nullptr;
inline void stopTap() {
  if (monitor) {
    monitor->kill();
    monitor->waitForFinished();
    delete monitor;
    monitor = nullptr;
  }
}
inline bool beginTap(Feed send) {
  monitor = new QProcess;
  QObject::connect(
      monitor, &QProcess::readyReadStandardOutput, monitor, [send] {
        auto data = monitor->read(monitor->bytesAvailable() / 4 * 4);
        send((const float *)data.constData(), int(data.size() / 4), 1, 48000);
      });
  monitor->start("parec",
                 {"--raw", "--device=@DEFAULT_MONITOR@", "--format=float32le",
                  "--channels=1", "--rate=48000", "--latency-msec=35"});
  return monitor->waitForStarted() && !monitor->waitForFinished(100);
}
#endif
enum class Motion { Rest, Sway, Dance };
struct Beat {
  Motion motion = Motion::Rest;
  std::array<double, 21> bars{};
  double beat = 0, level = 0;
  double bpm = 0;
  double speechSeconds = -1;
  double songBeat = 0; // Continuous across drop and quiet-mode overrides.
  bool active = false, drop = false, bassPulse = false;
  bool kickEntrance = false, metalDrive = false;
};
class Meter {
  struct Band {
    double c = 0, s = 0, x = 0, y = 0, k = 0, energy = 0;
  };
  std::array<Band, 21> bands{};
  int rate = 0, n = 0;
  double ref = .001, clock = 0, impact = -10;
  Pulse pulse;
  Conversation conversation;
  double slow = 0, slow2 = 0, fast = 0, midPower = 0, prevMid = 0, prevLow = 0;
  std::mutex mutex;
  Beat state;
  // 20 ms bass RMS windows. Compare a full second against the preceding six.
  std::array<double, 350> history{};
  std::array<double, 350> fullBand{};
  double lastPulse = -10, lastEntrance = -10;
  double priorMix = 0, mixPeak = 0;
  double fullPower = 0, fullSum = 0, bassSquares = 0;
  int cursor = 0;
  double low = 0, power = 0, recent = 0, prior = 0, strong = 0;
  QElapsedTimer heard;

public:
  void reset() {
    std::lock_guard lock(mutex);
    rate = 0;
    heard.invalidate();
    history.fill(0);
    fullBand.fill(0);
    lastPulse = lastEntrance = -10;
    priorMix = mixPeak = 0;
    fullPower = fullSum = bassSquares = 0;
    cursor = 0;
    low = power = recent = prior = strong = 0;
    state = {};
    clock = 0;
    impact = -10;
    ref = .001;
    pulse = {};
    conversation = {};
    slow = slow2 = fast = midPower = prevMid = prevLow = 0;
  }
  void feed(const float *data, int size, int channels, int hz) {
    if (!data || channels < 1 || hz < 8000)
      return;
    std::lock_guard lock(mutex);
    if (rate != hz || (heard.isValid() && heard.elapsed() > 2600))
      conversation = {};
    if (rate != hz) {
      rate = hz;
      n = 0;
      int i = 0;
      for (auto &b : bands) {
        double w = 6.283185 * 50 * pow(qMin(15000., hz * .42) / 50, i++ / 20.) /
                   hz,
               d = exp(-.1 * w);
        b = {d * cos(w), d * sin(w), 0, 0, 1 - d};
      }
    }
    // Isolate midrange attacks as a second cue when the kick disappears.
    const double k = std::min(.6, 3600. / rate);
    const double smoothing = std::min(.95, 24000. / rate);
    for (int j = 0; j < size; j += channels) {
      double v = data[j];
      low += (800. / rate) * (v - low);
      power += low * low;
      fullPower += v * v;
      slow += k * (v - slow);
      slow2 += k * (v - slow - slow2);
      fast += smoothing * (v - slow - slow2 - fast);
      midPower += fast * fast;
      for (auto &b : bands) {
        auto x = b.x * b.c - b.y * b.s + v * b.k;
        b.y = b.y * b.c + b.x * b.s;
        b.x = x;
        b.energy += x * x + b.y * b.y;
      }
      if (++n < rate / 50)
        continue;
      clock += double(n) / rate;
      double rms = sqrt(power / n);
      power = 0;
      double outgoing = history[(cursor + 300) % history.size()];
      // Compare the same second of bass and full-band audio. The ratio
      // survives changes in player volume. Require modulation so a steady
      // hum alone cannot drive the stronger choreography.
      double full = std::sqrt(fullPower / n);
      state.speechSeconds = conversation.advance(full);
      fullPower = 0;
      const double old = fullBand[(cursor + 300) % fullBand.size()];
      fullSum += full - old;
      priorMix += old - fullBand[cursor];
      fullBand[cursor] = full;
      bassSquares += rms * rms - outgoing * outgoing;
      prior += outgoing - history[cursor];
      recent += rms - outgoing;
      history[cursor] = rms;
      cursor = (cursor + 1) % history.size();
      double drive = recent / 50;
      double mix = fullSum / 50;
      // Dense guitar passages can sustain a loud, rhythmic mix even when
      // the kick is less prominent. Fast head swings also use this cue.
      mixPeak = qMax(mix, mixPeak * .9997);
      const double energyGate = state.metalDrive ? .77 : .86;
      state.metalDrive = clock >= 2 && mix > .003 && mix > energyGate * mixPeak &&
                         drive > .32 * mix && bassSquares / 50 > 1.018 * drive * drive;
      // A first kick can precede the sustained bass decision by a beat.
      // Require two bass-heavy windows after a lean second. A broadband
      // change in player volume alone should not qualify.
      if (clock > 1 && mix > .002 && drive < .46 * mix && rms > .55 * full &&
          std::min(rms, prevLow * prevLow) > drive * 4)
        lastEntrance = clock;
      state.kickEntrance = clock - lastEntrance < .08;
      // A sudden bass entrance after a buildup can qualify earlier.
      // Once dancing, tolerate softer kicks in the same phrase.
      // Raising player volume alone also doubles the full-band level.
      const bool surge = clock >= 7 && drive > 2 * prior / 300 &&
                         drive * priorMix > 1.25 * mix * prior;
      const double ratio = state.bassPulse ? .44 : surge ? .50 : .66;
      state.bassPulse = clock >= 1 && mix > .002 && drive > mix * ratio &&
                        bassSquares / 50 > 1.04 * drive * drive;
      if (state.bassPulse) {
        // A brief dip between kicks should not reopen phase acquisition.
        if (clock - lastPulse > 1. && clock > 3)
          pulse.bassEntrance();
        lastPulse = clock;
      }
      strong = qMax(drive, strong * .99995);
      double threshold = qMax(.18, strong * .68);
      if (clock > 5 && clock - impact > 12 && drive > threshold &&
          prior / 300 < drive * .52 && drive > .22)
        impact = clock;
      if (drive < qMax(.009, strong * .16))
        state.motion = Motion::Rest;
      else if (drive > threshold ||
               (state.motion == Motion::Dance && drive > threshold * .8))
        state.motion = Motion::Dance;
      else if (state.motion != Motion::Rest || drive > qMax(.016, strong * .24))
        state.motion = Motion::Sway;
      // Compress levels for tempo votes. Give the uncompressed low end
      // more weight when deciding where the kick lands within a beat.
      double mid = std::sqrt(std::sqrt(midPower / n)), sub = std::sqrt(rms);
      midPower = 0;
      double attack =
          std::max(0., mid - prevMid) + .22 * std::max(0., sub - prevLow);
      // The midrange attack scales with sqrt(gain), while bass grows
      // linearly. Partially restore its phase vote at quiet levels.
      const double bassGain =
          std::sqrt(.05 / std::clamp(mixPeak, .0125, .05));
      double accent =
          .4 * attack + bassGain * std::max(0., rms - prevLow * prevLow);
      prevMid = mid;
      prevLow = sub;
      double peak = 0;
      int i = 0;
      for (auto &b : bands) {
        double a = sqrt(b.energy / n);
        b.energy = 0;
        peak = qMax(peak, a);
        state.bars[i++] = a;
      }
      ref = qMax(peak, ref * .965);
      for (auto &a : state.bars)
        a = qBound(0., 1 + log10(qMax(1e-9, a / qMax(ref, .00001))) / 1.65, 1.);
      if (peak > .0002)
        heard.start();
      pulse.advance(attack, accent, double(n) / rate);
      state.level = qMin(1., peak / qMax(.001, ref));
      state.beat = state.songBeat = pulse.beat();
      state.bpm = pulse.bpm();
      // Compressed fast kicks can stay dense through a volume change
      // while the long-term peak is still calibrated to the old level.
      if (state.bpm > 180 && mix > .003 && drive > .48 * mix &&
          bassSquares / 50 > (drive > .55 * mix ? 1.012 : 1.04) * drive * drive)
        state.bassPulse = true;
      state.drop =
          clock - impact < 240 / state.bpm && state.motion == Motion::Dance;
      n = 0;
    }
  }
  Beat read() {
    std::lock_guard lock(mutex);
    auto v = state;
    v.active = heard.isValid() && heard.elapsed() < 2600;
    return v;
  }
};
