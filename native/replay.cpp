// Offline trace generator for tools/music_test.py. No speaker or capture
// access.
#include "plan.h"
#include "routine.h"
#include "archive.h"
#include <cstdio>

namespace {
constexpr int rate = 48000, frameMs = 16, stride = rate * frameMs / 1000;
int motionStyle = -1;
struct Replay {
  Skin skin;
  LiveBeatDisplay display;
  ShuffleClock shuffle;
  JumpIntensity jump;
  WaveClock wave;
  HeadbangClock head;
  Replay() {
    const int count = qEnvironmentVariableIntValue("BEATBUDDY_FRAMES");
    skin.frames.resize(motionStyle >= 0 && (count == 219 || count == 227 || count == 243 || count == 267 || count == 299) ? count : 207);
    skin.hasFootwork = skin.extendedSteps = skin.shuffleSteps = skin.armSteps =
        skin.industrialSteps = true;
  }
  void trace(Beat raw, int ms, double now, bool live) {
    if (!raw.active) {
      display = {};
      wave = {};
      head = {};
      shuffle = {};
      jump = {};
    }
    if (live && raw.active)
      raw.beat = raw.songBeat = display.advance(raw.songBeat, raw.bpm, now);
    auto h = raw.active ? head.advance(raw) : raw;
    int motif = raw.active ? wave.advance(raw) : -2;
    auto kicks = raw.active ? jump.advance(raw) : raw;
    auto glide = live && raw.active ? shuffle.advance(raw, now) : raw;
    if (ms < 0)
      return;
    auto musicFor = [&](int style) -> const Beat & {
      if (style == 2 || style == 11)
        return kicks;
      return style == 1 ? glide : (style == 7 || style == 10) ? h : raw;
    };
    auto stepFor = [&](int style) {
      if (!raw.active)
        return Step{6, false, 0, 0};
      auto step = style == 9 ? dashWave(raw, motif)
                             : danceStep(skin, musicFor(style), style, jump);
      if (step.frame < 0 || step.frame >= skin.frames.size() ||
          !std::isfinite(step.slide) || !std::isfinite(step.lift))
        qFatal("Invalid dance step");
      return step;
    };
    if (motionStyle >= 0) {
      const Beat &music = musicFor(motionStyle);
      const Step step = stepFor(motionStyle);
      std::printf("%d %d %d %.7f %.7f %.6f %.6f %d %d\n", ms, step.frame,
                  step.reverse, step.slide, step.lift, music.songBeat,
                  raw.songBeat, raw.active, int(music.motion));
      return;
    }
    std::printf("%d %.4f %.5f %d %d %.4f %.5f %d %d", ms, raw.bpm, raw.songBeat,
                int(raw.motion), raw.drop, h.bpm, h.songBeat, int(h.motion),
                motif);
    for (int style = 0; style < 11; ++style) {
      const auto step = stepFor(style);
      std::printf(" %d", step.reverse ? -step.frame : step.frame);
    }
    std::puts("");
  }
};
int fileTrace(const QString &path) {
  Plan plan;
  QEventLoop loop;
  QObject::connect(&plan.decoder, &QAudioDecoder::finished, &loop,
                   &QEventLoop::quit);
  QObject::connect(&plan.decoder,
                   qOverload<QAudioDecoder::Error>(&QAudioDecoder::error),
                   &loop, [&] { loop.exit(2); });
  QTimer::singleShot(120000, &loop, [&] { loop.exit(3); });
  plan.open(QUrl::fromLocalFile(path));
  if (loop.exec() || plan.period <= 0) {
    qWarning() << "Unable to analyze file" << path
               << plan.decoder.errorString();
    return 1;
  }
  Replay replay;
  for (int ms = 0; ms < plan.energy.size() * 10; ms += frameMs)
    replay.trace(plan.at(ms, {}), ms, ms / 1000., false);
  return 0;
}
} // namespace

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  auto args = app.arguments();
  if (args.size()==3 && args[1]=="--speech") {
    QFile file(args[2]);
    if (!file.open(QIODevice::ReadOnly)) return 3;
    std::array<float,960> samples;
    Conversation speech;
    int windows=0, listening=0, writing=0;
    while (file.read(reinterpret_cast<char *>(samples.data()),sizeof(samples))==sizeof(samples)) {
      double power=0;
      for (double x : samples) power += x*x;
      double t=speech.advance(std::sqrt(power/samples.size()));
      if (t>=0) ++listening;
      if (notebookPose(t)>=0) ++writing;
      ++windows;
    }
    if (!windows || file.error()!=QFileDevice::NoError) return 5;
    std::printf("%.2f %.2f %.2f\n",windows*.02,listening*.02,writing*.02);
    return 0;
  }
  if (args.size() == 4 && args[1] == "--export-pack") {
    return loadPack(args[2]) && cast.size() == 1 &&
                   BuddyPack::write(args[3], cast.first()) ? 0 : 8;
  }
  if (args.size() == 3 && args[1] == "--palette") {
    if (!loadPack(args[2], false))
      return 6;
    for (const auto &frame : cast.first().frames) {
      auto im = frame.toImage().convertToFormat(QImage::Format_ARGB32);
      for (int pass = 0; pass < 2; ++pass) {
        if (pass)
          HairTone::shade(im);
        const auto s = HairTone::sample(im);
        std::printf("%d %d %d %d%c", s.count, s.rgb[0], s.rgb[1], s.rgb[2],
                    pass ? '\n' : ' ');
      }
    }
    return 0;
  }
  if (args.size() == 4 && args[1] == "--atlas") {
    if (!loadPack(args[2]) || !cast.first().metal())
      return 6;
    const auto &skin = cast.first();
    // 200 px overlay, default orientation, no shadow or effects.
    QImage atlas(16 * 320, (skin.frames.size() + 15) / 16 * 320, QImage::Format_ARGB32_Premultiplied);
    atlas.fill(Qt::transparent);
    QPainter painter(&atlas);
    for (int i = 0; i < skin.frames.size(); ++i) {
      auto sprite = skin.frames[i].scaled(
          int(180 * skin.scale + .5), int(180 * skin.scale + .5),
          Qt::KeepAspectRatio, Qt::SmoothTransformation);
      const double foot = 180 * 42. / 512;
      painter.drawPixmap(QPointF(320 * (i % 16) + 160 - sprite.width() / 2,
                                 320 * (i / 16) + 254 +
                                     foot * (skin.scale - 1) - sprite.height() -
                                     (i == 4 ? 25 * skin.scale : 0)),
                         sprite);
    }
    painter.end();
    return atlas.save(args[3]) ? 0 : 7;
  }
  if (args.size() >= 4 && args[1] == "--motion") {
    bool ok;
    motionStyle = args[2].toInt(&ok);
    if (!ok || motionStyle < 0 || motionStyle >= 12)
      return 2;
    args.remove(1, 2);
    if (args.size() == 3 && args[1] == "--grid") {
      const int bpm = args[2].toInt();
      if (bpm < 40 || bpm > 240)
        return 2;
      Replay replay;
      Beat beat;
      beat.active = true;
      beat.bpm = bpm;
      for (int ms = 0; ms * bpm < 144 * 60000; ms += frameMs) {
        beat.songBeat = beat.beat = ms * bpm / 60000.;
        beat.motion =
            beat.beat < 8 || beat.beat >= 136 ? Motion::Rest : Motion::Dance;
        beat.drop = beat.beat >= 32 && beat.beat < 128;
        replay.trace(beat, ms, ms / 1000., false);
      }
      return 0;
    }
  }
  if (args.size() == 2)
    return fileTrace(args[1]);
  if (args.size() != 5)
    return 2;
  // Mono float32 PCM. Negative offsets warm up both clocks with the
  // previous song. Positive offsets start cold in the middle of a song.
  QFile file(args[1]);
  if (!file.open(QIODevice::ReadOnly))
    return 3;
  int offset = args[2].toInt(), callback = args[3].toInt();
  double gain = args[4].toDouble();
  if (callback <= 0 || callback > 4800 ||
      !file.seek(qMax(0, offset) * 48LL * 4))
    return 4;
  Replay replay;
  Meter meter;
  QVector<float> pcm(callback);
  qint64 fed = 0;
  for (int frame = 1;; ++frame) {
    while (fed + callback <= qint64(frame) * stride) {
      auto bytes = callback * sizeof(float);
      if (file.read(reinterpret_cast<char *>(pcm.data()), bytes) !=
          qint64(bytes))
        return file.error() == QFileDevice::NoError ? 0 : 5;
      // Gain zero selects a changing player volume, one level every 8s.
      static constexpr double levels[] = {1., .2, .5, .05};
      double volume = gain > 0 ? gain : levels[(fed / (8 * rate)) % 4];
      for (float &v : pcm)
        v *= volume;
      meter.feed(pcm.data(), callback, 1, rate);
      fed += callback;
    }
    if (fed)
      replay.trace(meter.read(), offset + frame * frameMs, frame * .016, true);
  }
}
