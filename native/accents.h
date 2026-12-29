#pragma once
#include "audio.h"
#include <QtWidgets>

// Work in beat time, so dropped display frames don't change particle speed.
class Accents {
  struct Echo { QPixmap sprite; QTransform transform; QRect target; double beat; };
  QList<Echo> trail;
  double last = -1, hit = -100;
  bool dropping = false;
  int previous = 0;
public:
  void reset() { trail.clear(); last = -1; hit = -100; dropping = false; }
  void draw(QPainter &p, int mode, const Beat &b, QColor ink, const QPixmap &pix,
            QRect target, double radius) {
    double t = b.songBeat;
    if (mode != previous || t < last || t-last > 1.5) reset();
    previous = mode;
    if (!mode) return;
    if (b.drop && !dropping) hit = t;
    dropping = b.drop;
    last = t;
    const double phase = t - std::floor(t);
    p.save();
    if (mode == 3) {
      auto transform = p.worldTransform();
      while (!trail.empty() && t-trail.first().beat > .59) trail.removeFirst();
      for (auto &e : trail) {
        p.setWorldTransform(e.transform);
        p.setOpacity(.27 * (1 - (t-e.beat)/.6));
        p.drawPixmap(e.target, e.sprite);
      }
      if (trail.empty() || t-trail.last().beat > .16)
        trail.append({pix,transform,target,t});
      p.restore();
      return;
    }
    if (mode == 7) {
      QString key = QString("rim/%1/%2").arg(pix.cacheKey()).arg(ink.hue()/12);
      QPixmap mask;
      if (!QPixmapCache::find(key,&mask)) {
        mask = pix.copy();
        QPainter m(&mask);
        m.setCompositionMode(QPainter::CompositionMode_SourceIn);
        m.fillRect(mask.rect(),ink);
        m.end();
        QPixmapCache::insert(key,mask);
      }
      p.setOpacity(.4+.45*(1-phase));
      int r = std::max(1,target.width()/80);
      for (auto pt : {QPoint(r,0),QPoint(-r,0),QPoint(0,r),QPoint(0,-r)})
        p.drawPixmap(target.translated(pt),mask);
      p.restore();
      return;
    }
    p.scale(target.width()/100., target.height()/100.);
    p.translate(0,-8);
    const double reach = radius/.35;
    const double strength = b.drop ? 1. : b.motion == Motion::Rest ? .42 : .76;
    p.setPen(QPen(ink,1.4,Qt::SolidLine,Qt::RoundCap));
    if (mode == 1) {
      for (int j=0;j<4;++j) {
        double u = (phase+j)/4;
        int n = int(t)-j;
        if (n<0 || (strength<.6 && n%2)) continue;
        p.save();
        p.translate((n%2 ? 1 : -1)*(21+15*u*reach+3*std::sin(9*u+n)), -53-35*u);
        p.rotate(12*std::sin(n+6*u));
        p.setOpacity(std::sin(3.14159*u));
        p.setBrush(ink);
        p.drawEllipse(QPointF(-1,0),1.55,1.1);
        p.drawLine(0,0,0,-7);
        p.drawLine(0,-7,4,-6);
        if (n%3) { p.drawLine(4,-6,4,1); p.drawEllipse(QPointF(3,1),1.55,1.1); }
        p.restore();
      }
    } else if (mode == 2 || mode == 4) {
      double u = mode==2 ? phase : (t-hit)/1.8;
      if (u>=0 && u<1) {
        p.setOpacity((1-u)*strength);
        double r = (5+38*std::sqrt(u))*reach;
        if (mode==2) p.drawEllipse(QPointF(0,-2),r,r*.12);
        else {
          p.drawEllipse(QPointF(0,-42),r,r);
          p.setOpacity(.38*(1-u));
          p.drawEllipse(QPointF(0,-42),r*.83,r*.83);
        }
      }
    } else if (mode == 5 && phase<.42) {
      p.setOpacity(strength*(1-phase/.42));
      for (int sign : {-1,1}) {
        QPolygonF bolt;
        for (int i=0;i<=8;++i)
          bolt << QPointF(sign*(16+reach*(i%2?12:5)+5*std::sin(i*37+int(t)*71+sign)), -61+7*i);
        p.drawPolyline(bolt);
      }
    } else if (mode == 6 && t-hit<3) {
      double u=(t-hit)/3;
      p.setOpacity(1-u*u);
      p.setPen(Qt::NoPen);
      for(int i=0;i<30;++i) {
        p.save();
        p.translate(43*reach*u*std::sin(i*47), -35-u*(85+29*std::cos(i*11))+144*u*u);
        p.rotate(i*42+u*520);
        p.setBrush(QColor::fromHsv((ink.hsvHue()+360+37*i)%360,170,255));
        p.drawRect(QRectF(-1,-2,2,4));
        p.restore();
      }
    } else if (mode==8) {
      p.setPen(Qt::NoPen);
      for(int y=0;y<3;++y) for(int x=-4;x<=4;++x) {
        p.setOpacity(.2+.7*std::abs(std::sin(2.1*x+y-t*2))*strength);
        p.setBrush(QColor::fromHsv((ink.hsvHue()+360+x*9+y*16)%360,180,255));
        p.drawRoundedRect(QRectF((x-.45)*(8+y)*reach,-6+y*4,(7+y)*reach,3),.65,.65);
      }
    }
    p.restore();
  }
};

class CaptureWindow final : public QWidget {
public:
  QImage frame;
  bool green = false;
  CaptureWindow() {
    setWindowTitle("BeatBuddy OBS");
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowFlag(Qt::FramelessWindowHint);
    setFixedSize(420,360);
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (e->button()==Qt::LeftButton) windowHandle()->startSystemMove();
    if (e->button()==Qt::RightButton) { green=!green; update(); }
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.fillRect(rect(),green ? Qt::green : Qt::transparent);
    if (!frame.isNull()) p.drawImage(rect(),frame);
  }
};
