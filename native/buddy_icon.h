#pragma once
#include <QtGui>

// A single-colour mask stays legible in both light and dark menu bars.
inline QPixmap buddyGlyph(int size, QColor color) {
  QPixmap image(size, size);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 18., size / 18.);
  p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap));
  QPainterPath band;
  band.moveTo(2, 10);
  band.cubicTo(2, -.4, 16, -.4, 16, 10);
  p.drawPath(band);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  for (double x : {1., 13.5})
    p.drawRoundedRect(QRectF(x, 8.4, 3.5, 6.6), 1.65, 1.65);
  for (double x : {6.2, 10.})
    p.drawRoundedRect(QRectF(x, 8, 1.8, 3.4), .9, .9);
  p.setPen(QPen(color, 1.55, Qt::SolidLine, Qt::RoundCap));
  p.setBrush(Qt::NoBrush);
  QPainterPath smile;
  smile.moveTo(6.5, 13.7);
  smile.quadTo(9, 16.5, 11.5, 13.7);
  p.drawPath(smile);
  return image;
}

inline QIcon buddyIcon(bool menuBar = false) {
  QIcon icon;
  for (int size : {16, 18, 22, 32, 36, 44, 64, 128, 256}) {
    if (menuBar) {
      icon.addPixmap(buddyGlyph(size, Qt::black));
      continue;
    }
    QPixmap tile(size, size);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient bg(0, 0, size*.55, size);
    bg.setColorAt(0, QColor("#408aff"));
    bg.setColorAt(1, QColor("#5331c9"));
    p.setBrush(bg);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, 0, size, size), size*.23, size*.23);
    int margin = qRound(size*.09);
    p.drawPixmap(margin, margin, buddyGlyph(size-2*margin, Qt::white));
    p.end();
    icon.addPixmap(tile);
  }
  icon.setIsMask(menuBar);
  return icon;
}
