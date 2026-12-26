#pragma once
#include "audio.h"
#include <QtWidgets>

// Bounded diagnostic session. Never capture a screen or another window.
// Keep frames in memory until the clock stops, so PNG encoding and disk
// latency cannot create the very stalls we are measuring.
struct PaintAudit {
  struct Frame {
    QImage image;
    qint64 tick, start, end;
    int update, blocks, pose;
    bool flipped, active;
    double beat, slide, lift;
  };
  QVector<Frame> frames;
  QVector<float> samples;
  QElapsedTimer clock;
  QDir folder;
  qint64 tick = 0, bytes = 0;
  int updates = 0, blocks = 0;
  static constexpr int blockSize = 768;
  bool overflow = false;

  bool prepare(const QString &pcm, const QString &out) {
    QFile file(pcm);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 48000 * 4 ||
        file.size() > 30 * 48000 * 4 || file.size() % 4)
      return false;
    samples.resize(file.size() / 4);
    if (file.read(reinterpret_cast<char *>(samples.data()), file.size()) !=
        file.size())
      return false;
    for (float &v : samples)
      v *= .5f;
    folder = QDir(out);
    return !folder.exists() && QDir().mkpath(out);
  }

  void advance(Meter &meter) {
    tick = clock.nsecsElapsed();
    ++updates;
    const int due = int(tick / 16000000);
    while (blocks < due && (blocks + 1) * blockSize <= samples.size()) {
      meter.feed(samples.constData() + blocks * blockSize, blockSize, 1, 48000);
      ++blocks;
    }
  }

  void record(QImage image, qint64 start, int pose, bool flip, bool active,
              double beat, QPointF travel, int height) {
    bytes += image.sizeInBytes();
    if (bytes > 384LL * 1024 * 1024) {
      overflow = true;
      return;
    }
    frames.push_back({std::move(image), tick, start, clock.nsecsElapsed(),
                      updates, blocks, pose, flip, active, beat,
                      travel.x() / height, -travel.y() / height});
  }

  int save() const {
    if (overflow || frames.size() < 2)
      return 81;
    QFile log(folder.filePath("paint.csv"));
    if (!log.open(QIODevice::NewOnly | QIODevice::WriteOnly))
      return 82;
    QTextStream stream(&log);
    stream << "tick_ns,start_ns,end_ns,update,blocks,pose,flip,active,beat,"
              "slide,lift\n";
    stream.setRealNumberPrecision(10);
    int i = 0;
    for (const auto &f : frames) {
      if (!f.image.save(folder.filePath(QString::number(i++) + ".png")))
        return 83;
      stream << f.tick << ',' << f.start << ',' << f.end << ',' << f.update
             << ',' << f.blocks << ',' << f.pose << ',' << int(f.flipped) << ','
             << int(f.active) << ',' << f.beat << ',' << f.slide << ','
             << f.lift << '\n';
    }
    stream.flush();
    return stream.status() == QTextStream::Ok && log.flush() ? 0 : 84;
  }
};
