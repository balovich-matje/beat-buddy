#pragma once
#include <array>
#include <cmath>
#include <QtWidgets>

// Four cyclic pages with three visible at once. Actual buttons keep the
// adjacent destinations accessible to keyboard and assistive technology.
class Compass final : public QWidget {
  std::array<QPushButton *, 4> buttons{};
  QVariantAnimation motion;
  double position = 0;
  int active = 0;
  int wheelTravel = 0;
  QElapsedTimer wheelTimer;

  void arrange() {
    const double step = width() / 3.;
    for (int i = 0; i < 4; ++i) {
      auto *button = buttons[i];
      const double offset = std::remainder(i - position, 4.);
      button->setVisible(std::abs(offset) < 1.5);
      button->setGeometry(qRound((offset + 1.) * step) + 2, 3,
                          qRound(step) - 4, height() - 6);
    }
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
    setFixedHeight(44);
    setStyleSheet(R"(
      QPushButton { border:none; border-radius:11px; background:transparent;
                    color:palette(text); padding:0; font-size:13px; }
      QPushButton:hover { background:rgba(128,128,128,0.12); }
      QPushButton:checked { background:rgba(65,143,245,0.19); font-weight:600; }
      QPushButton:focus { border:1px solid #579beb; }
    )");
    for (int i = 0; i < 4; ++i) {
      auto *b = buttons[i] = new QPushButton(this);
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
    motion.setDuration(230);
    motion.setEasingCurve(QEasingCurve::OutCubic);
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
      motion.setStartValue(position);
      motion.setEndValue(position + std::remainder(active - position, 4.));
      motion.start();
    } else {
      position = i;
      arrange();
    }
    if (!signalsBlocked() && changed)
      changed(i);
  }
};
