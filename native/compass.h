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
    // Let the strip handle clicks and drags. Keyboard activation stays native.
    void mousePressEvent(QMouseEvent *e) override { e->ignore(); }
    void mouseMoveEvent(QMouseEvent *e) override { e->ignore(); }
    void mouseReleaseEvent(QMouseEvent *e) override { e->ignore(); }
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
        p.setPen(QPen(palette().windowText().color(), 2));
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
  bool pressed = false, dragging = false;
  double startX = 0, origin = 0;
  Label *pressedLabel = nullptr;

  void arrange() {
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
  void resizeEvent(QResizeEvent *) override { arrange(); }
  // The moving labels fill the strip. Track the pointer in the strip's
  // coordinates so moving a label never changes the drag distance.
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (event->type() == QEvent::Wheel) {
      wheelEvent(static_cast<QWheelEvent *>(event));
      return true;
    }
    return QWidget::eventFilter(watched, event);
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button() != Qt::LeftButton) return;
    pressed = true;
    dragging = false;
    startX = e->position().x();
    pressedLabel = static_cast<Label *>(childAt(e->pos()));
    wheelTravel = 0;
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!pressed || !(e->buttons() & Qt::LeftButton)) return;
    const double dx = e->position().x() - startX;
    if (!dragging) {
      if (std::abs(dx) < QApplication::startDragDistance()) return;
      dragging = true;
      motion.stop();
      origin = position;
    }
    position = origin - dx / (width() / 3.);
    arrange();
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (!pressed || e->button() != Qt::LeftButton) return;
    pressed = false;
    if (dragging) {
      dragging = false;
      const double travel = position - origin;
      int target = qRound(position);
      if (std::abs(travel) >= .25 && std::abs(travel) < .5)
        target = qRound(origin) + (travel > 0 ? 1 : -1);
      setCurrentIndex((target % 4 + 4) % 4);
    } else if (pressedLabel && pressedLabel == childAt(e->pos())) {
      pressedLabel->click();
    }
  }
  void wheelEvent(QWheelEvent *event) override {
    event->accept();
    if (pressed || event->phase() == Qt::ScrollMomentum) return;
    if (!wheelTimer.isValid() || wheelTimer.elapsed() > 180 ||
        event->phase() == Qt::ScrollBegin)
      wheelTravel = 0;
    wheelTimer.restart();
    const bool pixels = !event->pixelDelta().isNull();
    const auto d = pixels ? event->pixelDelta() : event->angleDelta();
    const int delta = std::abs(d.x()) > std::abs(d.y()) ? d.x() : d.y();
    if ((delta < 0 && wheelTravel > 0) || (delta > 0 && wheelTravel < 0))
      wheelTravel = 0;
    wheelTravel += delta;
    if (std::abs(wheelTravel) >= (pixels ? 64 : 120)) {
      const int direction = wheelTravel < 0 ? 1 : -1;
      wheelTravel = 0;
      setCurrentIndex((active + direction + 4) % 4);
    }
  }
public:
  std::function<void(int)> changed;
  Compass() {
    setFixedHeight(50);
    for (int i = 0; i < 4; ++i) {
      auto *b = buttons[i] = new Label(this);
      b->installEventFilter(this);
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
    const bool switched = active != i;
    if (!switched && (motion.state() == QAbstractAnimation::Running ||
                      std::abs(std::remainder(i - position, 4.)) < 1e-6))
      return;
    if (switched) buttons[active]->setChecked(false);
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
    if (switched && !signalsBlocked() && changed)
      changed(i);
  }
};
