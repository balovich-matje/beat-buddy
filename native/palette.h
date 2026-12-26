#pragma once
#include <QtGui>
#include <array>

// Optional pack material for a short, dark brown bob. Work in straight
// alpha at load time so rendering and BBP1 export see the same colours.
namespace HairTone {
struct Sample {
  int top = 0, height = 0, count = 0;
  std::array<int, 3> rgb{};
};

inline bool brown(int r, int g, int b) {
  return r >= g + 3 && g >= b - 1 && r - b > 5 && 100 * (r - b) < 42 * r;
}

inline Sample sample(const QImage &im) {
  Sample s;
  int bottom = -1;
  s.top = im.height();
  for (int y = 0; y < im.height(); ++y) {
    const auto *row = reinterpret_cast<const QRgb *>(im.constScanLine(y));
    for (int x = 0; x < im.width(); ++x)
      if (qAlpha(row[x]) > 180) {
        s.top = std::min(s.top, y);
        bottom = y;
        break;
      }
  }
  if (bottom < s.top)
    return s;
  s.height = bottom - s.top + 1;
  int hist[3][256] = {};
  for (int y = s.top; y < s.top + s.height * 35 / 100; ++y) {
    const auto *row = reinterpret_cast<const QRgb *>(im.constScanLine(y));
    for (int x = 0; x < im.width(); ++x) {
      const auto p = row[x];
      int r = qRed(p), g = qGreen(p), b = qBlue(p);
      if (qAlpha(p) <= 220 || r <= 28 || r >= 155 || !brown(r, g, b))
        continue;
      ++hist[0][r];
      ++hist[1][g];
      ++hist[2][b];
      ++s.count;
    }
  }
  if (s.count < std::max(32, s.height * s.height / 70)) {
    s.count = 0;
    return s;
  }
  for (int c = 0; c < 3; ++c) {
    int remaining = s.count / 2;
    while (remaining >= hist[c][s.rgb[c]])
      remaining -= hist[c][s.rgb[c]++];
  }
  return s;
}

inline void shade(QImage &im) {
  im = im.convertToFormat(QImage::Format_ARGB32);
  const auto s = sample(im);
  if (!s.count)
    return;
  constexpr int target[] = {65, 51, 49};
  double gain[3];
  for (int c = 0; c < 3; ++c)
    gain[c] = std::clamp(1. - double(target[c]) / s.rgb[c], 0., .4);
  for (int y = s.top; y < s.top + s.height / 2; ++y) {
    auto *row = reinterpret_cast<QRgb *>(im.scanLine(y));
    double fade = std::min(1., (0.5 - double(y - s.top) / s.height) * 10);
    for (int x = 0; x < im.width(); ++x) {
      const auto p = row[x];
      int r = qRed(p), g = qGreen(p), b = qBlue(p);
      if (!qAlpha(p) || !brown(r, g, b) || r >= 224)
        continue;
      const double weight = fade * std::min(1., (224 - r) / 80.);
      row[x] = qRgba(qRound(r * (1 - weight * gain[0])),
                     qRound(g * (1 - weight * gain[1])),
                     qRound(b * (1 - weight * gain[2])), qAlpha(p));
    }
  }
}
} // namespace HairTone
