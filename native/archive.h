#pragma once
#include "art.h"

// BBP1: fixed-order PNG frames, no filesystem paths or executable content.
// Lengths are big-endian uint32. Validate lengths before allocating.
namespace BuddyPack {
inline bool write(const QString &path, const Skin &skin) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly))
    return false;
  QDataStream out(&file);
  out.setVersion(QDataStream::Qt_6_8);
  auto name = skin.name.toUtf8();
  if (name.isEmpty() || name.size() > 256)
    return false;
  if (!skin.notebook.empty() && (skin.frames.size()!=299 || skin.notebook.size()!=6))
    return false;
  out << quint32(0x42425031) << quint32(skin.frames.size()+skin.notebook.size()) << skin.scale;
  auto block = [&](const QByteArray &bytes) {
    out << quint32(bytes.size());
    return out.writeRawData(bytes.constData(), bytes.size()) == bytes.size();
  };
  if (!block(name))
    return false;
  for (const auto &frame : skin.frames + skin.notebook) {
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !frame.save(&buffer, "PNG") ||
        !block(png))
      return false;
  }
  return out.status() == QDataStream::Ok && file.commit();
}

inline bool read(const QString &path, Skin &skin) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly) || file.size() > 160 * 1024 * 1024)
    return false;
  QDataStream in(&file);
  in.setVersion(QDataStream::Qt_6_8);
  quint32 magic, count;
  Skin next;
  in >> magic >> count >> next.scale;
  if (magic != 0x42425031 ||
      (count != 31 && count != 63 && count != 79 && count != 95 &&
       count != 111 && count != 127 && count != 143 && count != 159 && count != 175 &&
       count != 199 && count != 207 && count != 219 && count != 227 && count != 243 && count != 267 && count != 299 && count != 305) ||
      !(next.scale >= .5 && next.scale <= 1.5))
    return false;
  auto block = [&](quint32 limit) {
    quint32 length;
    in >> length;
    if (in.status() != QDataStream::Ok || length > limit ||
        length > file.bytesAvailable())
      return QByteArray();
    return file.read(length);
  };
  next.name = QString::fromUtf8(block(256));
  if (next.name.trimmed().isEmpty() ||
      next.name.contains(QRegularExpression("[\\p{C}]")))
    return false;
  for (quint32 i = 0; i < count; ++i) {
    auto png = block(2 * 1024 * 1024);
    QBuffer data(&png);
    data.open(QIODevice::ReadOnly);
    QImageReader reader(&data, "png");
    reader.setAutoDetectImageFormat(false);
    auto size = reader.size();
    if (size.isEmpty() || size.width() > 512 || size.height() > 512)
      return false;
    auto image = reader.read();
    if (image.isNull())
      return false;
    (i < 299 ? next.frames : next.notebook) << QPixmap::fromImage(
        image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
  }
  if (!file.atEnd() || in.status() != QDataStream::Ok)
    return false;
  next.hasFootwork = count >= 63;
  next.extendedSteps = count >= 79;
  next.shuffleSteps = count >= 95;
  next.armSteps = count >= 111;
  next.industrialSteps = count >= 127;
  skin = std::move(next);
  return true;
}

inline bool install(const QString &source, const QString &directory) {
  Skin skin;
  if (!read(source, skin))
    return false;
  for (const auto &s : cast)
    if (s.name == skin.name)
      return false;
  if (!QDir().mkpath(directory))
    return false;
  auto dest = QDir(directory).filePath(
      QUuid::createUuid().toString(QUuid::Id128) + ".bbpack");
  if (!write(dest, skin))
    return false;
  cast << skin;
  return true;
}
inline void restore(const QString &directory) {
  QDir root(directory);
  for (auto name : root.entryList({"*.bbpack"}, QDir::Files | QDir::NoSymLinks,
                                  QDir::Time | QDir::Reversed)) {
    Skin skin;
    if (read(root.filePath(name), skin) &&
        std::none_of(cast.begin(), cast.end(),
                     [&](const Skin &s) { return s.name == skin.name; }))
      cast << skin;
  }
}
} // namespace BuddyPack
