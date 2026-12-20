#pragma once
#include <QtMultimedia>
#include <array>
#include <cmath>
#include <functional>
#include <mutex>
using Feed = std::function<void(const float *, int, int, int)>;
#ifdef Q_OS_MACOS
bool beginTap(Feed, const QString &bundle = {}, bool exclude = false);
bool canFilterApps();
QMap<QString,QString> runningApps();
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
  double songBeat = 0; // Continuous across drop and quiet-mode overrides.
  bool active = false, drop = false;
};
class Meter {
  struct Band {
    double c = 0, s = 0, x = 0, y = 0, k = 0, energy = 0;
  };
  std::array<Band, 21> bands{};
  int rate = 0, n = 0;
  double ref = .001, avg = .001, last = -10, period = .48, clock = 0, base = 0,
         impact = -10;
  std::mutex mutex;
  Beat state;
  // 20 ms bass RMS windows. Compare a full second against the preceding six.
  std::array<double, 350> history{};
  int cursor = 0;
  double low = 0, power = 0, recent = 0, prior = 0, strong = 0;
  QElapsedTimer heard;

public:
  void reset() {
    std::lock_guard lock(mutex);
    rate = 0;
    heard.invalidate();
    history.fill(0);
    cursor = 0;
    low = power = recent = prior = strong = 0;
    state = {};
    clock = base = 0;
    last = impact = -10;
    avg = ref = .001;
    period = .48;
  }
  void feed(const float *data, int size, int channels, int hz) {
    if (!data || channels < 1 || hz < 8000)
      return;
    std::lock_guard lock(mutex);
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
    for (int j = 0; j < size; j += channels) {
      double v = data[j];
      low += (800. / rate) * (v - low);
      power += low * low;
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
      prior += outgoing - history[cursor];
      recent += rms - outgoing;
      history[cursor] = rms;
      cursor = (cursor + 1) % history.size();
      double drive = recent / 50;
      strong = qMax(drive, strong * .99995);
      double threshold = qMax(.18, strong * .68);
      if (clock > 5 && clock - impact > 12 && drive > threshold &&
          prior / 300 < drive * .52 && drive > .22)
        impact = clock;
      if (drive < qMax(.009, strong * .16))
        state.motion = Motion::Rest;
      else if (drive > threshold || (state.motion == Motion::Dance && drive > threshold * .8))
        state.motion = Motion::Dance;
      else if (state.motion != Motion::Rest || drive > qMax(.016, strong * .24))
        state.motion = Motion::Sway;
      double bass = 0, peak = 0;
      int i = 0;
      for (auto &b : bands) {
        double a = sqrt(b.energy / n);
        b.energy = 0;
        if (i < 6)
          bass += a;
        peak = qMax(peak, a);
        state.bars[i++] = a;
      }
      ref = qMax(peak, ref * .965);
      for (auto &a : state.bars)
        a = qBound(0., 1 + log10(qMax(1e-9, a / qMax(ref, .00001))) / 1.65, 1.);
      if (peak > .0002)
        heard.start();
      double dt = clock - last;
      if (bass > qMax(.002, avg * 1.32) && dt > .265) {
        if (dt < .79)
          period = period * .75 + dt * .25;
        base = last < 0 ? 0 : base + qMax(1., round(dt / period));
        last = clock;
      }
      avg = .93 * avg + .07 * bass;
      state.level = qMin(1., peak / qMax(.001, ref));
      state.beat = last < 0 ? clock / period : base + (clock - last) / period;
      state.songBeat = state.beat;
      state.bpm = 60 / period;
      if (state.motion != Motion::Dance)
        state.beat = clock / .5;
      state.drop = clock - impact < period * 4 && state.motion == Motion::Dance;
      if (state.drop)
        state.beat = (clock - impact) / period;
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
