#pragma once
#include "audio.h"
#include "language.h"
#include "palette.h"
#include <QtWidgets>
struct Skin {
  QString name;
  QList<QPixmap> frames;
  double scale = 1;
  bool hasFootwork = false;
  bool extendedSteps = false;
  bool shuffleSteps = false;
  bool armSteps = false;
  bool industrialSteps = false;
  QList<QPixmap> notebook;
  bool industrialFootwork() const { return frames.size() >= 143; }
  bool bonusSteps() const { return frames.size() >= 159; }
  bool jumpTurns() const { return frames.size() >= 175; }
  bool dashWave() const { return frames.size() >= 199; }
  bool metal() const { return frames.size() >= 207; }
  bool glide() const { return frames.size() >= 219; }
  bool wheels() const { return frames.size() >= 227; }
  bool spins() const { return frames.size() >= 243; }
  bool hardjump() const { return frames.size() >= 267; }
  QString coverage() const {
    QStringList missing;
    if (!hasFootwork) missing << uiText("Shuffle and Jumpstyle footwork");
    if (!extendedSteps) missing << uiText("extended Jumpstyle");
    if (!shuffleSteps) missing << uiText("extended Shuffle");
    if (!armSteps) missing << uiText("extended Dab and Tecktonik");
    if (!industrialSteps) missing << uiText("Industrial");
    else if (!industrialFootwork()) missing << uiText("extended Industrial");
    if (!bonusSteps()) missing << uiText("Headbanging and Caramelldansen");
    if (!jumpTurns()) missing << uiText("Jumpstyle turns");
    if (!dashWave()) missing << uiText("Dash Wave");
    if (!metal()) missing << uiText("Metal");
    if (!glide()) missing << uiText("Shuffle glide");
    if (!wheels()) missing << uiText("Jumpstyle wheels");
    if (!spins()) missing << uiText("Jumpstyle spins");
    if (frames.size() == 299) return QString(uiText("%1 of 299 frames")).arg(frames.size());
    if (hardjump()) return QString(uiText("%1 of 267 frames")).arg(frames.size());
    return QString(uiText("%1 of 243 frames")).arg(frames.size()) +
           (missing.isEmpty() ? QString() : "\n" + uiText("Missing ") + missing.join(", "));
  }
};
QList<Skin> cast;
bool loadPack(QString dir, bool materials = true) {
  QDir root(dir);
  QFile file(root.filePath("pack.json"));
  if (!file.open(QFile::ReadOnly) || file.size() > 1000000)
    return false;
  auto obj = QJsonDocument::fromJson(file.readAll()).object();
  auto poses = obj["poses"].toArray();
  if (obj["version"].toInt() != 1 || poses.size() != 28)
    return false;
  QMap<QString, QString> fallback;
  for (QJsonValue p : poses)
    fallback[p["id"].toString()] = p["fallback"].toString();
  if (fallback.size() != 28)
    return false;
  QList<Skin> add;
  QSet<QString> names;
  for (auto &skin : cast)
    names.insert(skin.name);
  for (QJsonValue value : obj["skins"].toArray()) {
    Skin skin{value["name"].toString(), {}};
    if (skin.name.isEmpty() || names.contains(skin.name))
      return false;
    names.insert(skin.name);
    auto map = value["frames"].toObject();
    auto load = [&](QString f) {
      QFileInfo info(root.filePath(f));
      if (!info.isFile() || info.isSymLink() ||
          !info.canonicalFilePath().startsWith(root.canonicalPath() + "/") ||
          info.size() > 8000000)
        return false;
      QImageReader reader(info.filePath(), "png");
      if (!reader.size().isValid() || reader.size().width() > 2048 ||
          reader.size().height() > 2048)
        return false;
      auto im = reader.read();
      if (im.isNull())
        return false;
      // Keep native detail through the final high-DPI paint.
      if (im.width() > 512 || im.height() > 512)
        im = im.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      if (materials && value["hairTone"].toString() == "dark-brown")
        HairTone::shade(im);
      skin.frames << QPixmap::fromImage(im);
      return true;
    };
    for (QJsonValue p : poses) {
      auto k = p["id"].toString();
      for (int j = 0; j < 28 && !map.contains(k); j++)
        k = fallback.value(k);
      if (!load(map[k].toString()))
        return false;
    }
    auto prefix = map["stand"].toString();
    if (prefix.endsWith("0.png")) {
      prefix.chop(5);
      for (auto suffix : {"Dab", "Ease", "Center"})
        if (!load(prefix + suffix + ".png"))
          break;
    }
    if (skin.frames.size() != 31) {
      skin.frames.resize(28);
      for (int j : {19, 18, 0})
        skin.frames << skin.frames.at(j);
    }
    if (value.toObject().contains("footwork")) {
      auto extra = value["footwork"].toArray();
      if (extra.size() != 32 && extra.size() != 48 && extra.size() != 64 &&
          extra.size() != 80 && extra.size() != 96 && extra.size() != 112 && extra.size() != 128 && extra.size() != 144 &&
          extra.size() != 168 && extra.size() != 176 && extra.size() != 188 && extra.size() != 196 && extra.size() != 212 && extra.size() != 236 && extra.size() != 268)
        return false;
      for (auto path : extra)
        if (!load(path.toString()))
          return false;
      skin.hasFootwork = true;
      skin.extendedSteps = extra.size() >= 48;
      skin.shuffleSteps = extra.size() >= 64;
      skin.armSteps = extra.size() >= 80;
      skin.industrialSteps = extra.size() >= 96;
    }
    if (value.toObject().contains("notebook")) {
      auto notes = value["notebook"].toArray();
      if (skin.frames.size() != 299 || notes.size() != 6) return false;
      for (auto path : notes) {
        if (!load(path.toString())) return false;
        skin.notebook << skin.frames.takeLast();
      }
    }
    skin.scale = value["scale"].toDouble(1.);
    if (skin.scale < .5 || skin.scale > 1.5)
      return false;
    add << skin;
  }
  cast += add;
  return !add.empty();
}
constexpr int combos[][16] = {
    {1, 8, 9, 11, 8, 10, 10, 9, 1, 11, 8, 9, 22, 3, 23, 24},
    {8, 9, 1, 8, 11, 9, 10, 10, 8, 11, 1, 9, 8, 10, 9, 0},
    {11, 1, 9, 8, 10, 10, 8, 9, 11, 1, 8, 9, 10, 8, 1, 7},
    {8, 9, 11, 1, 22, 3, 23, 24, 18, 18, 7, 0, 11, 1, 8, 9},
    {19, 20, 21, 7, 8, 9, 10, 10, 1, 11, 15, 16, 4, 17, 5, 5},
    {11, 1, 8, 9, 18, 18, 7, 0, 22, 3, 23, 24, 19, 19, 1, 8},
    {15, 16, 4, 17, 5, 5, 1, 0, 15, 15, 16, 17, 5, 7, 18, 19},
    {1, 15, 16, 4, 17, 5, 5, 0, 11, 15, 16, 16, 17, 5, 1, 0},
    {15, 4, 17, 5, 1, 8, 15, 16, 4, 17, 5, 0, 15, 16, 17, 5},
    {18, 18, 19, 20, 21, 20, 19, 7, 18, 19, 21, 20, 22, 3, 23, 24},
    {20, 21, 19, 18, 7, 7, 20, 18, 19, 21, 18, 20, 19, 18, 21, 0},
    {19, 21, 18, 7, 20, 19, 21, 18, 22, 3, 23, 24, 20, 21, 19, 7}};
constexpr int order[] = {0, 10, 3, 6, 2, 9, 5, 11, 7, 1, 4, 8};

int pose(double b, int dance, bool &flip, bool impact, Motion motion) {
  int i = int(b * 2);
  static int jump[] = {15, 16, 4, 17, 5, 5, 0, 0},
             groove[] = {0, 18, 18, 0, 7, 7, 0, 18},
             drop[] = {25, 16, 4, 17, 26, 5, 27, 27, 22, 3, 23, 24};
  if (dance == 4) {
    // Land on alternating beats. Mirror only while passing through center.
    int beat = int(b);
    double phase = b - beat;
    double release = impact                    ? .55
                     : motion == Motion::Dance ? .45
                     : motion == Motion::Sway  ? .33
                                               : .25;
    double center = (release + .85) / 2;
    flip ^= (beat % 2 == 0) != (phase >= center);
    if (phase < release)
      return 28;
    return phase < release + .12 || phase >= .85 ? 29 : 30;
  }
  if (impact)
    return drop[int(b * 3) % 12];
  // A small step every two beats in quiet intros, then one per beat.
  static constexpr int quiet[] = {1, 6, 7, 0, 8, 0, 7, 6};
  static constexpr int buildup[] = {1, 8, 0, 7, 9, 10, 1, 0};
  if (motion == Motion::Rest)
    return quiet[int(b / 2) % 8];
  if (motion == Motion::Sway)
    return buildup[int(b) % 8];
  if (dance == 3)
    return groove[int(b) % 8];
  if (dance == 2)
    return jump[i % 8];
  return combos[dance ? i / 16 % 3 : order[i / 16 % 12]][i % 16];
}
QStringList effects = {"Off",   "Silk",      "Aura",   "Nova",
                       "Orbit", "Bloom",     "Pulse",  "Spark",
                       "Bars",  "Fireflies", "Tunnel", "Ribbon"};
void effect(QPainter &p, QRect box, int id, QColor color, double radius,
            Beat beat) {
  if (!id)
    return;
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.translate(box.center());
  double r = box.height() * radius;
  p.scale(r, r);
  double b = beat.beat, pulse = exp(-5 * (b - floor(b)));
  color.setAlpha(160);
  p.setPen(QPen(color, .016));
  if (id == 2) {
    QRadialGradient g(0, 0, 1 + pulse * .16);
    g.setColorAt(0, color);
    color.setAlpha(0);
    g.setColorAt(1, color);
    p.fillRect(QRectF(-1.3, -1.3, 2.6, 2.6), g);
  }
  if (id == 8) {
    color.setAlpha(124);
    for (int i = 0; i < 21; i++) {
      double h = .02 + 1.7 * beat.bars[i];
      p.fillRect(QRectF((i - 10) * .122 - .04, .98 - h, .08, h), color);
      p.fillRect(QRectF((i - 10) * .122 - .04, .94 - h, .08, .019),
                 QColor(255, 255, 255, 150));
    }
  }
  for (int i = 0; i < 72; i++) {
    double a = i * .087266 + b * .27, x = cos(a), y = sin(a),
           v = beat.bars[i % 21], u = fmod(b * .22 + i * .2, 1.);
    auto dot = [&](double x, double y, double d) {
      p.setBrush(color);
      p.drawEllipse(QPointF(x, y), d, d);
    };
    switch (id) {
    case 1:
    case 4:
      if (i < (id == 1 ? 11 : 3)) {
        p.rotate(22 + sin(b) * 7);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(), 1.2, .38 + .15 * sin(b + i));
        if (id == 4)
          dot(cos(b) * 1.2, sin(b) * .38, .06);
      }
      break;
    case 3:
    case 7:
      p.drawLine(QPointF(x, y) * .64,
                 QPointF(x, y) *
                     (.72 + .44 * v + .13 * pulse +
                      (id == 7 ? .2 * sin(i * 49 + int(b * 9)) : 0)));
      break;
    case 5:
      dot(x * (.7 + .28 * sin(a * 6 + b)), y * (.7 + .28 * sin(a * 6 + b)),
          .032 + .025 * pulse);
      break;
    case 6:
    case 10:
      if (i < 5) {
        p.setOpacity(sin(u * 3.14159));
        p.rotate(20 + b);
        if (id == 6)
          p.drawEllipse(QPointF(), u, u);
        else
          p.drawRect(QRectF(-u, -u, 2 * u, 2 * u));
      }
      break;
    case 9:
      dot(sin(i * 9) + .18 * cos(b + i), 1 - 2 * fmod(i * .618 + b * .17, 1.),
          .012 + .02 * v);
      break;
    case 11: {
      double h = cos(i * .16 + b) * (.25 + v * .28),
             q = sin(i * .11 + 2 * b) * .46;
      p.drawLine(QPointF(i / 28. - 1.28, q - h),
                 QPointF(i / 28. - 1.28, q + h));
      break;
    }
    }
  }
  p.restore();
}