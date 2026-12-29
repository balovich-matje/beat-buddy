#pragma once
#include <array>
#include <cmath>
#include <QtWidgets>

// Four cyclic pages with three visible at once. Actual buttons keep the
// adjacent destinations accessible to keyboard and assistive technology.
class Compass final : public QWidget {
  class Label final : public QAbstractButton {
  public:
    using QAbstractButton::QAbstractButton;
    double distance = 0, shift = 0;
    void paintEvent(QPaintEvent *) override {
      QPainter p(this);
      p.setRenderHint(QPainter::TextAntialiasing);
      const double focus = .5 + .5 * std::cos(std::min(1., distance) * 3.14159265);
      const double edge = std::clamp((1.55 - distance) / .55, 0., 1.);
      auto face = font();
      face.setPixelSize(20);
      face.setWeight(QFont::DemiBold);
      p.setFont(face);
      QFontMetricsF metrics(face);
      double w = metrics.horizontalAdvance(text());
      double scale = std::min(.65 + .35 * focus, (width()-6.) / std::max(1., w));
      p.translate(width()*.5 + shift, height()*.5);
      p.scale(scale, scale);
      p.setOpacity(edge * ((underMouse() || hasFocus()) ? 1. : .58 + .42 * focus));
      p.setPen(palette().color(QPalette::WindowText));
      double base = (metrics.ascent()-metrics.descent())*.5;
      p.drawText(QPointF(-w*.5, base), text());
      if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        p.setPen(QPen(palette().highlight().color(), 2));
        p.drawLine(QPointF(-9, base+5), QPointF(9, base+5));
      }
    }
  };
  std::array<Label *, 4> buttons{};
  QVariantAnimation motion;
  double position = 0;
  int active = 0;
  int wheelTravel = 0;
  QElapsedTimer wheelTimer;

  void arrange() {
    update();
    const double step = width() / 3.;
    for (int i = 0; i < 4; ++i) {
      auto *button = buttons[i];
      const double offset = std::remainder(i - position, 4.);
      double x = width()*.5 + offset*step;
      int span = qRound(step);
      int left = qRound(x-span*.5);
      button->distance = std::abs(offset);
      button->shift = x - left - span*.5;
      button->setGeometry(left, 0, span, height());
      button->setVisible(button->distance < 1.55);
      button->update();
    }
  }
  // Fixed glass and centre index over a moving scale, like a marine compass.
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = palette().window().color().lightnessF() < .5;
    QRectF lens = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath rim;
    rim.addRoundedRect(lens, 23, 23);
    QLinearGradient glass(0, 0, 0, height());
    glass.setColorAt(0, dark ? QColor("#505861") : QColor("#fdfefe"));
    glass.setColorAt(.46, dark ? QColor("#30363e") : QColor("#eef3fa"));
    glass.setColorAt(1, dark ? QColor("#191d24") : QColor("#d7e0ed"));
    p.fillPath(rim, glass);
    p.setClipPath(rim);
    QRadialGradient glow(width()*.5, height()*1.35, width()*.38);
    glow.setColorAt(0, QColor(84,178,255,52));
    glow.setColorAt(1, Qt::transparent);
    p.fillRect(rect(), glow);
    const double mid = width()*.5;
    const double unit = width()/36.;
    for (int i = -19; i <= 19; ++i) {
      const double x = mid + (i - std::remainder(position*12, 1.))*unit;
      double u = (x-mid)/mid;
      const double base = height()-4-6*u*u;
      QColor tick = palette().windowText().color();
      tick.setAlphaF(.29*std::max(0., 1-u*u));
      p.setPen(QPen(tick, 1));
      p.drawLine(QPointF(x, base), QPointF(x, base-((i+qRound(position*12))%3 ? 3 : 6)));
    }
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor("#88d5ff") : QColor("#1273ad"));
    p.drawPolygon(QPolygonF{{mid-3,4},{mid+3,4},{mid,9}});
    p.setPen(QPen(p.brush(),2));
    p.drawLine(QPointF(mid,height()-11), QPointF(mid,height()-3));
    QPainterPath shine;
    shine.moveTo(0,0);
    shine.lineTo(width(),0);
    shine.lineTo(width(),height()*.24);
    shine.quadTo(mid,height()*.62,0,height()*.24);
    p.fillPath(shine, QColor(255,255,255,dark ? 14 : 70));
    p.setClipping(false);
    QLinearGradient bevel(0,0,0,height());
    bevel.setColorAt(0, QColor(255,255,255,160));
    bevel.setColorAt(.7, QColor(109,131,159,72));
    bevel.setColorAt(1, QColor(0,0,0,72));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(bevel,1));
    p.drawPath(rim);
  }
  void resizeEvent(QResizeEvent *) override { arrange(); }
  void wheelEvent(QWheelEvent *event) override {
    if (!wheelTimer.isValid() || wheelTimer.elapsed() > 180)
      wheelTravel = 0;
    wheelTimer.restart();
    const bool pixels = !event->pixelDelta().isNull();
    const auto d = pixels ? event->pixelDelta() : event->angleDelta();
    wheelTravel += std::abs(d.x()) > std::abs(d.y()) ? d.x() : d.y();
    if (std::abs(wheelTravel) >= (pixels ? 64 : 120) && motion.state() != QAbstractAnimation::Running) {
      setCurrentIndex((active + (wheelTravel < 0 ? 1 : 3)) % 4);
      wheelTravel = 0;
    }
    event->accept();
  }
public:
  std::function<void(int)> changed;
  Compass() {
    setFixedHeight(58);
    for (int i = 0; i < 4; ++i) {
      auto *b = buttons[i] = new Label(this);
      b->setCheckable(true);
      b->setChecked(i == active);
      b->setCursor(Qt::PointingHandCursor);
      connect(b, &QPushButton::clicked, this, [this,i] { setCurrentIndex(i); });
    }
    for (int direction : {-1,1}) {
      auto *key = new QShortcut(QKeySequence(direction < 0 ? Qt::Key_Left : Qt::Key_Right), this);
      key->setContext(Qt::WidgetWithChildrenShortcut);
      connect(key, &QShortcut::activated, this, [this,direction] {
        setCurrentIndex((active + direction + 4) % 4);
        buttons[active]->setFocus();
      });
    }
    motion.setDuration(330);
    motion.setEasingCurve(QEasingCurve::InOutCubic);
    connect(&motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
      position = v.toDouble();
      arrange();
    });
  }
  void setTabText(int i, const QString &text) { buttons[i]->setText(text); }
  QString tabText(int i) const { return buttons[i]->text(); }
  void setCurrentIndex(int i) {
    buttons[i]->setChecked(true);
    if (active == i)
      return;
    buttons[active]->setChecked(false);
    active = i;
    motion.stop();
    if (isVisible()) {
      const double from = position;
      motion.setStartValue(from);
      motion.setEndValue(from + std::remainder(active - from, 4.));
      motion.start();
    } else {
      position = i;
      arrange();
    }
    if (!signalsBlocked() && changed)
      changed(i);
  }
};
