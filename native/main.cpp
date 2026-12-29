#include "archive.h"
#include "accents.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#ifdef Q_OS_MACOS
bool tapClientsChanged();
bool powerSaving();
#else
static bool powerSaving() {
#ifdef Q_OS_WIN
  SYSTEM_POWER_STATUS status{};
  return GetSystemPowerStatus(&status) && status.SystemStatusFlag == 1;
#elif defined(Q_OS_LINUX)
  const QDir sources("/sys/class/power_supply");
  for (const auto &entry : sources.entryList({"BAT*"},QDir::Dirs)) {
    QFile status(sources.filePath(entry+"/status"));
    if (status.open(QIODevice::ReadOnly) && status.readAll().trimmed()=="Discharging")
      return true;
  }
#endif
  return false;
}
#endif
#include "routine.h"
#include "plan.h"
#include "paint_audit.h"
#include "hotkeys.h"
#include "update.h"
#include "compass.h"
#include "buddy_icon.h"
#include <iostream>
#include <optional>

QSettings *prefs;
QString packDirectory() {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
         "/InstalledPacks";
}
QElapsedTimer timer;
Beat rhythm;
int setting(QString k, int def = 0) { return prefs->value(k, def).toInt(); }
double seconds() { return timer.elapsed() / 1000.; }
QColor tint() {
  return setting("cycle", 1)
             ? QColor::fromHsvF(
                   fmod(seconds() / qMax(10, setting("speed", 45)), 1.), .75,
                   1.)
             : QColor(prefs->value("color", "#48ddff").toString());
}
struct LockHint : QWidget {
  bool above = true;
  int tip = 0;
  LockHint(QWidget *owner)
      : QWidget(owner, Qt::Tool | Qt::FramelessWindowHint |
                           Qt::WindowDoesNotAcceptFocus |
                           Qt::WindowTransparentForInput |
                           Qt::WindowStaysOnTopHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
#endif
    setFixedSize(286, 82);
  }
  void showAt(QRect target, QRect bounds) {
    above = target.top() - height() >= bounds.top();
    int x = qBound(bounds.left(), target.center().x() - width() / 2,
                   bounds.right() - width() + 1);
    tip = qBound(16, target.center().x() - x, width() - 16);
    move(x, above ? target.top() - height() : target.bottom() + 1);
    show();
    update();
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(32, 35, 44, 248));
    auto box = rect().adjusted(0, above ? 0 : 9, 0, above ? -9 : 0);
    p.drawRoundedRect(box, 12, 12);
    int y = above ? box.bottom() - 1 : box.top() + 1;
    p.drawPolygon(
        QPolygon{{tip - 9, y}, {tip, above ? height() : 0}, {tip + 9, y}});
    p.setPen(QColor("#60b8ef"));
    p.drawText(box.adjusted(0, 7, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
               uiText("Interactions disabled"));
    p.setPen(Qt::white);
#ifdef Q_OS_MACOS
    const auto location = uiText("menu bar");
#else
    const auto location = uiText("system tray");
#endif
    p.drawText(
        box.adjusted(6, 24, -6, -3), Qt::AlignCenter | Qt::TextWordWrap,
        QString(uiText("Open Options from the BeatBuddy icon in the %1 to unlock."))
            .arg(location));
  }
};

// Composite the shadow before painting onto the overlay. A window-level
// shadow would also outline translucent visualizers such as Aura.
static QPixmap dancerPixmap(const QPixmap &source, int pixels) {
  QString key = QString("dancer-shadow/%1/%2").arg(source.cacheKey()).arg(pixels);
  QPixmap result;
  if (QPixmapCache::find(key, &result))
    return result;

  auto sprite = source.scaled(pixels, pixels, Qt::KeepAspectRatio,
                              Qt::SmoothTransformation);
  QGraphicsScene scene;
  auto *shadow = new QGraphicsDropShadowEffect;
  shadow->setOffset(0, pixels * .012);
  shadow->setBlurRadius(pixels * .038);
  shadow->setColor(QColor(0, 0, 0, 155));
  scene.addPixmap(sprite)->setGraphicsEffect(shadow);
  result = QPixmap(sprite.size());
  result.fill(Qt::transparent);
  QPainter painter(&result);
  scene.render(&painter, result.rect(), sprite.rect());
  painter.end();
  QPixmapCache::insert(key, result);
  return result;
}

struct Overlay : QWidget {
  PaintAudit *audit = nullptr;
  LockHint hint{this};
  ShuffleClock shuffleClock;
  JumpIntensity jumpIntensity;
  std::optional<Beat> jumpBeat;
  std::optional<Beat> headBeat;
  int waveMotif = -1;
  std::optional<Beat> liveShuffleBeat;
  bool locked = false, selected = true;
  int ownDance = 0, ownFx = 8;
  int danceStyle() const {
    int style = id ? ownDance : setting("dance");
    const auto &s = cast[skin];
    if ((style == 5 && !s.armSteps) || (style == 6 && !s.industrialSteps) ||
        (style >= 7 && !s.bonusSteps()) || (style == 9 && !s.dashWave()) ||
        (style == 10 && !s.metal()) || (style >= 11 && !s.hardjump()))
      return 3;
    return style;
  }
  int visualizer() const { return id ? ownFx : setting("fx", 8); }
  double dwell = -1;
  void reminder(QPoint cursor, double now) {
    QRect area = geometry().adjusted(width() / 4, height() / 8, -width() / 4,
                                     -height() / 10);
    if (!locked || !isVisible() || !area.contains(cursor)) {
      dwell = -1;
      hint.hide();
      return;
    }
    if (dwell < 0)
      dwell = now;
    if (now - dwell >= 8)
      hint.hide();
    else if (now - dwell >= 2 && !hint.isVisible())
      hint.showAt(geometry(), screen()->availableGeometry());
  }
  QPointer<QWidget> guide;
  int id, skin = 0;
  bool mirror = false, hover = false, drag = false;
  double flash = 0, nap = 0;
  QPoint anchor;
  std::function<void(int)> edit, remove;
  std::function<void(QString)> play;
  Overlay(int i)
      : QWidget(nullptr, Qt::FramelessWindowHint | Qt::Tool |
                             Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint),
        id(i) {
#ifdef Q_OS_MACOS
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
#endif
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAcceptDrops(true);
    setMouseTracking(true);
  }
  QString role() { return id ? QString(uiText("Extra %1")).arg(id) : uiText("Main"); }
  void place(QPoint at, QScreen *screen) {
    if (!screen)
      screen = QGuiApplication::primaryScreen();
    auto r = screen->geometry();
    r.setTop(screen->availableGeometry().top());
    move(qBound(r.x(), at.x(), r.right() - width() + 1),
         qBound(r.y(), at.y(), r.bottom() - height() + 1));
  }
  void center() {
    place(screen()->availableGeometry().center() - rect().center(), screen());
    flash = seconds() + 1.25;
  }
  void configure() {
    auto at = pos();
    bool shown = isVisible();
    locked = !selected || setting("locked");
    hint.hide();
    dwell = -1;
    hover = drag = false;
    if (locked)
      flash = 0;
    setAcceptDrops(!locked);
    setWindowFlag(Qt::WindowTransparentForInput, locked);
    int h = 144 + 72 * setting("size");
    setFixedSize(h * 7 / 6, h);
    setWindowFlag(Qt::WindowStaysOnTopHint, setting("top", 1));
    place(at, screen());
    if (shown)
      show();
#ifdef Q_OS_MACOS
    if (QGuiApplication::platformName() == "cocoa")
      desktops((void *)winId(), setting("spaces", 1));
#endif
  }
  void enterEvent(QEnterEvent *) override {
    hover = !locked;
    update();
  }
  void retainToolbar(QPoint local) {
    hover = hover && !locked && rect().contains(local);
  }
  void leaveEvent(QEvent *) override {
#ifdef Q_OS_WIN
    // Windows sends Leave over zero-alpha pixels in a layered window.
    // A second Leave may never arrive, so tick also checks the bounds.
    retainToolbar(mapFromGlobal(QCursor::pos()));
#else
    hover = false;
#endif
    update();
  }
  QRect toolbar() const { return QRect(0, 0, width(), 25); }
  QRect hideButton() const { return QRect(0, 0, width()/3, toolbar().height()); }
  bool toolbarVisible() const { return !locked && (hover || seconds() < flash); }
  void mousePressEvent(QMouseEvent *e) override {
    if (locked)
      return;
    if (toolbarVisible() && toolbar().contains(e->pos())) {
      if (hideButton().contains(e->pos()))
        remove(id);
      else
        edit(id);
      return;
    }
    anchor = e->position().toPoint();
    drag = true;
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (drag) {
      auto pt = e->globalPosition().toPoint();
      place(pt - anchor, QGuiApplication::screenAt(pt));
    }
  }
  void mouseReleaseEvent(QMouseEvent *) override {
    drag = false;
    if (!id)
      prefs->setValue("pos", pos());
  }
  void dragEnterEvent(QDragEnterEvent *e) override {
    if (e->mimeData()->hasUrls())
      e->acceptProposedAction();
  }
  void dropEvent(QDropEvent *e) override {
    play(e->mimeData()->urls().first().toLocalFile());
  }
  Accents accents;
  std::unique_ptr<CaptureWindow> capture;
  void tick() {
    bool visible = !setting("hidden") && (rhythm.active || setting("idle") ||
                                          flash > seconds() || drag || (guide && guide->isVisible()));
    // Cocoa can repaint synchronously while hiding. Clear the capture
    // after that last paint so the hidden dancer cannot linger in OBS.
    if (!visible) hover = false;
#ifdef Q_OS_WIN
    if (hover) retainToolbar(mapFromGlobal(QCursor::pos()));
#endif
    if (!visible && isVisible()) hide();
    if (selected && setting("obs") && !audit) {
      if (!capture) {
        capture = std::make_unique<CaptureWindow>();
        capture->setAttribute(Qt::WA_ShowWithoutActivating);
      }
      // Preserve the capture source when silence hides the overlay.
      if (!visible && !capture->frame.isNull()) {
        capture->frame = {};
        capture->update();
      }
      if (!capture->isVisible()) capture->show();
    } else if (capture) capture.reset();
    if (visible && !isVisible()) show();
    if (!rhythm.active) accents.reset();
    if (locked && selected)
      reminder(QCursor::pos(), seconds());
    if (!rhythm.active) {
      if (!nap)
        nap = seconds() + QRandomGenerator::global()->bounded(8, 15);
      if (seconds() > nap + 3)
        nap = seconds() + QRandomGenerator::global()->bounded(12, 31);
    } else
      nap = 0;
    if (visible)
      update();
  }
  void paintEvent(QPaintEvent *) override {
    QImage raster;
    qint64 started = 0;
    double paintedBeat = rhythm.songBeat;
    QPaintDevice *device = this;
    if (audit || capture) {
      if (audit) started = audit->clock.nsecsElapsed();
      raster = QImage(size() * devicePixelRatioF(), QImage::Format_ARGB32_Premultiplied);
      raster.setDevicePixelRatio(devicePixelRatioF());
      raster.fill(Qt::transparent);
      device = &raster;
    }
    QPainter p(device);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setRenderHint(QPainter::Antialiasing);
    double now = seconds();
    bool flip = mirror;
    QPointF travel;
    int k = setting("idle") == 2 ? (hover ? 27 : 7)
                                 : (int(now / 2) % 6 == 5 ? 7 : 6);
    const bool listening = rhythm.active && !cast.empty() &&
        !cast[skin].notebook.empty() && setting("notebook") && rhythm.speechSeconds >= 0;
    const int note = listening ? notebookPose(rhythm.speechSeconds) : -1;
    if (listening) {
      k = 6;
    } else if (rhythm.active) {
      effect(p, rect(), visualizer(), tint(),
             .29 + .06 * setting("radius", 1), rhythm);
      int dance = danceStyle();
      bool arms = dance >= 4 && cast[skin].armSteps;
      if (arms || (dance != 4 && cast[skin].hasFootwork)) {
        Beat music = rhythm;
        if ((dance == 2 || dance == 11) && jumpBeat)
          music = *jumpBeat;
        if (dance == 1 && liveShuffleBeat)
          music = *liveShuffleBeat;
        if ((dance == 7 || dance == 10) && headBeat)
          music = *headBeat;
        auto step = dance == 9 ? dashWave(music, waveMotif)
                               : danceStep(cast[skin], music, dance, jumpIntensity);
        paintedBeat = music.songBeat;
        k = step.frame;
        flip ^= step.reverse;
        travel =
            QPointF(mirror ? -step.slide : step.slide, -step.lift) * height();
      } else
        k = pose(dance == 4 ? rhythm.songBeat : rhythm.beat, dance, flip,
                 rhythm.drop, rhythm.motion);
    }
    if (!cast.empty()) {
      p.save();
      p.translate(travel);
      p.translate(width() / 2., qRound(height() * .97));
      if (flip)
        p.scale(-1, 1);
      double h = height() * .9;
      // Scale around the pack foot line, not the canvas bottom.
      p.translate(0, -h * 42 / 512);
      p.scale(cast[skin].scale, cast[skin].scale);
      p.translate(0, h * 42 / 512);
      auto pix = note >= 0 ? cast[skin].notebook[note] : cast[skin].frames[k];
      auto size = pix.size().scaled(int(h), int(h), Qt::KeepAspectRatio);
      // Filter down to device pixels once per sprite and display size.
      // A single bilinear sample can lose fine outlines on small overlays.
      int pixels = qRound(int(h) * devicePixelRatioF() * cast[skin].scale);
      pix = dancerPixmap(pix, pixels);
      QRect target(-size.width()/2, -size.height()-(k==4 ? height()/8 : 0),
                   size.width(),size.height());
      if (rhythm.active && !listening)
        accents.draw(p, setting("accentMask"), rhythm, tint(), pix, target,
                     .29 + .06 * setting("radius", 1));
      p.drawPixmap(target,pix);
      p.restore();
    }
    if (capture) {
      p.end();
      capture->frame = raster;
      capture->update();
      p.begin(this);
      p.drawImage(QPoint(),raster);
      p.setRenderHint(QPainter::Antialiasing);
    }
    if (nap && now >= nap && setting("idle")) {
      p.setOpacity(qBound(0., sin((now - nap) * 1.047) * 2, 1.));
      p.setPen(Qt::white);
      p.drawText(QPointF(width() * .72, height() * (.4 - .07 * (now - nap))),
                 "Zzz");
      p.setOpacity(1);
    }
    if (now < flash) {
      p.setPen(QPen(Qt::cyan, 3));
      p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 12, 12);
    }
    if (toolbarVisible()) {
      p.setPen(Qt::NoPen);
      p.setBrush(QColor(20, 22, 36, 220));
      p.drawRoundedRect(toolbar(), 8, 8);
      p.setPen(Qt::white);
      const auto left = hideButton();
      const auto right = toolbar().adjusted(left.width(), 0, 0, 0);
      const QString options = uiText("Options");
      p.drawText(left, Qt::AlignCenter, id ? QString("×") : QString(uiText("Hide")));
      if (p.fontMetrics().horizontalAdvance(options) + 6 <= left.width() &&
          p.fontMetrics().horizontalAdvance(role()) + 6 <= left.width()) {
        p.drawText(left.translated(left.width(), 0), Qt::AlignCenter, role());
        p.drawText(left.translated(right.width(), 0), Qt::AlignCenter, options);
      } else {
        p.drawText(right, Qt::AlignCenter, options);
      }
    }
    if (audit) {
      p.end();
      QPainter window(this);
      window.drawImage(QPoint(0, 0), raster);
      window.end();
      audit->record(std::move(raster), started, k, flip, rhythm.active,
                    paintedBeat, travel, height());
    }
  }
};
// Use the same platform label and arrow geometry as the other fields.
class AccentPicker final : public QComboBox {
public:
  QMenu *choices = new QMenu(this);
  void showPopup() override {
    choices->setMinimumWidth(width());
    choices->exec(mapToGlobal(QPoint(0, height())));
    hidePopup();
  }
};

struct Studio : QWidget {
  PaintAudit *audit = nullptr;
  Plan plan;
  QMediaPlayer player;
  QAudioOutput output;
  QAudioBufferOutput buffers;
  Meter meter;
  LiveBeatDisplay displayBeat;
  HeadbangClock headClock;
  WaveClock waveClock;
  QSystemTrayIcon tray;
  QMenu menu;
  QList<Overlay *> dancers;
  QComboBox target;
  QCheckBox individual{"Apply dance and visualizer to this dancer only"};
  void applyStyle(bool dance, int index) {
    for (auto *d : dancers) {
      if (individual.isChecked() && d != current())
        continue;
      if (!d->id)
        prefs->setValue(dance ? "dance" : "fx", index);
      else if (dance)
        d->ownDance = index;
      else
        d->ownFx = index;
    }
    highlight();
  }
  QStringList danceNames() {
    const auto &skin = cast[current()->skin];
    QStringList names{"Freestyle", "Shuffle",
                      skin.hasFootwork ? "Jumpstyle" : "Jump", "Groove", "Dab"};
    if (skin.armSteps)
      names << "Tecktonik";
    if (skin.industrialSteps)
      names << "Industrial";
    if (skin.bonusSteps())
      names << "Headbanging" << "Caramelldansen";
    if (skin.dashWave())
      names << "Dash Wave";
    if (skin.metal())
      names << "Metal";
    if (skin.hardjump())
      names << "Jumpstyle 2.0";
    return names;
  }
  QLabel status;
  QTimer frame;
  QElapsedTimer playbackClock;
  qint64 reportedPosition = -1;
  double displayPosition = 0;

  // Interpolate coarse player updates, ease small clock corrections and
  // snap on a seek. Never run more than 80 ms ahead during a stall.
  qint64 playbackPosition() {
    qint64 pos = player.position();
    qint64 dt = playbackClock.isValid() ? playbackClock.restart() : 0;
    if (!playbackClock.isValid())
      playbackClock.start();
    if (reportedPosition < 0 || qAbs(displayPosition - pos) > 120)
      displayPosition = pos;
    else {
      double next = displayPosition + dt;
      if (pos != reportedPosition)
        next += .3 * (pos - next);
      displayPosition =
          qBound(displayPosition, next, qMax(displayPosition, pos + 80.));
    }
    reportedPosition = pos;
    return qRound64(displayPosition);
  }
  int uid = 0;
  bool live = false;
  QElapsedTimer listeningStart;
  void primeDisplay() {
    listeningStart.start();
    frame.start(16);
  }
  QScrollArea *cardScroll = nullptr;
  // Member widgets must outlive their children during QObject teardown.
  QWidget gallery, packFooter, appearance;
  QLabel preview;
  Accents previewEffects;
  QStackedWidget *views = nullptr;
  QPushButton *advanced = nullptr;
  QPushButton *updateButton = nullptr;
  QString availableVersion;
  void updateCaption() {
    updateButton->setText(uiText(availableVersion.isEmpty() ? "Check updates" : "Update app"));
    updateButton->setToolTip(availableVersion.isEmpty() ? QString() : "BeatBuddy " + availableVersion);
  }
  void checkUpdates(bool silent = false) {
    Updates::check(this, [this](QString version) {
      availableVersion = version;
      updateCaption();
    }, silent);
  }
  Hotkeys hotkeys;
  bool pausedLive = false;
  QPushButton *pauseButton = nullptr, *hideButton = nullptr;
  QAction *pauseAction = nullptr, *hideAction = nullptr;
  void updateStates() {
    if (!hideAction)
      return;
    auto showState = [](QPushButton *button, QAction *action, bool inactive,
                        const QString &label) {
      button->setChecked(inactive);
      button->setText(label);
      action->setText(label);
    };
    const bool paused = pausedLive || player.playbackState() == QMediaPlayer::PausedState;
    const bool hidden = setting("hidden");
    showState(pauseButton, pauseAction, paused, uiText(paused ? "Resume" : "Pause"));
    showState(hideButton, hideAction, hidden, uiText(hidden ? "Show" : "Hide"));
  }
  Compass tabs;
  QGridLayout grid;
  enum Page { Characters, Visualizer, Dances, Appearance };
  Page pageIndex = Characters;
  QList<QToolButton *> cards;
  Overlay *current() {
    return dancers.value(qMax(0, target.currentIndex()), dancers.first());
  }
  void refresh(int idx) {
    QSignalBlocker b(target);
    target.clear();

    for (auto *d : dancers)
      target.addItem(d->role() + " · " + cast[d->skin].name);
    target.setCurrentIndex(idx);
    target.setVisible(dancers.size() > 1);
    individual.setVisible(dancers.size() > 1);
    for (auto *d : dancers) {
      if (d->selected != (d == current())) {
        d->selected = d == current();
        d->configure();
      }
    }
    if (pageIndex == Dances && gallery.isVisible())
      browse(Dances);
    highlight();
    prefs->setValue("skin", dancers.first()->skin);
    prefs->setValue("skinName", cast[dancers.first()->skin].name);
    prefs->setValue("mirror", int(dancers.first()->mirror));
  }
  void focus(int id) {
    for (int i = 0; i < dancers.size(); i++) {
      auto d = dancers[i];
      d->flash = d->id == id ? seconds() + 1.25 : 0;
      if (d->id == id)
        refresh(i);
    }
    show();
    raise();
    activateWindow();
  }
  void remove(int id) {
    if (!id) {
      prefs->setValue("hidden", 1);
      return;
    }
    for (int i = 1; i < dancers.size(); i++)
      if (dancers[i]->id == id) {
        auto *d = dancers.takeAt(i);
        d->hide();
        d->deleteLater();
        refresh(0);
        break;
      }
  }
  void add(bool focusNew = true) {
    auto *d = new Overlay(uid++);
    d->edit = [this](int id) { focus(id); };
    d->remove = [this](int id) { remove(id); };
    d->play = [this](QString f) { open(f); };
    d->configure();
    if (dancers.empty()) {
      if (prefs->contains("skinName")) {
        const QString saved = prefs->value("skinName").toString();
        for (int i = 0; i < cast.size(); ++i)
          if (cast[i].name == saved)
            d->skin = i;
      } else if (unsigned(setting("skin")) < unsigned(cast.size())) {
        d->skin = setting("skin");
      }
      d->mirror = setting("mirror");
      d->center();
      d->place(prefs->value("pos", d->pos()).toPoint(), d->screen());
    } else {
      d->skin = current()->skin;
      d->ownDance = current()->danceStyle();
      d->ownFx = current()->visualizer();
      d->place(current()->pos() - QPoint(d->width(), 0), current()->screen());
    }
    dancers << d;
    refresh(dancers.size() - 1);
    if (d->id && focusNew)
      focus(d->id);
  }
  void selectSkin(const QString &name) {
    for (int i = 0; i < cast.size(); ++i)
      if (cast[i].name == name) {
        current()->skin = i;
        refresh(target.currentIndex());
        break;
      }
  }
  void open(QString f) {
    auto syncButtons = qScopeGuard([this] { updateStates(); });
    if (f.isEmpty())
      return;
    pausedLive = false;
    if (live)
      stopTap();
    live = false;
    meter.reset();
    f = QFileInfo(f).absoluteFilePath();
    reportedPosition = -1;
    plan.open(QUrl::fromLocalFile(f));
    player.setSource(QUrl::fromLocalFile(f));
    player.play();
    status.setToolTip(f);
    status.setText(status.fontMetrics().elidedText(QFileInfo(f).fileName(),
                                                   Qt::ElideMiddle, 288));
  }
  void pauseOrResume() {
    auto syncButtons = qScopeGuard([this] { updateStates(); });
    if (live) {
      listen();
      pausedLive = true;
      status.setText(uiText("Listening paused"));
    } else if (pausedLive || player.source().isEmpty()) {
      listen();
    } else if (player.isPlaying()) {
      player.pause();
      status.setText(uiText("Playback paused"));
    } else {
      player.play();
      status.setText(player.source().fileName());
    }
  }
  void handleHotkey(int action) {
    switch (action) {
    case 0: pauseOrResume(); break;
    case 1: toggleHidden(); break;
    case 2: focus(current()->id); break;
    case 3: qApp->quit(); break;
    }
  }
  void toggleHidden() {
    auto syncButtons = qScopeGuard([this] { updateStates(); });
    const bool hiding = !setting("hidden");
    prefs->setValue("hidden", int(hiding));
    for (auto *d : dancers) {
      if (!hiding)
        d->flash = seconds() + 1.25;
      d->tick();
    }
  }
  void listen() {
    auto syncButtons = qScopeGuard([this] { updateStates(); });
    pausedLive = false;
    if (live) {
      stopTap();
      live = false;
      meter.reset();
      status.setText(uiText("Stopped"));
      return;
    }
    player.stop();
    meter.reset();
    Feed feed = [this](const float *d, int n, int ch, int r) {
      meter.feed(d, n, ch, r);
    };
#ifdef Q_OS_MACOS
    live = beginTap(feed, prefs->value("sourceBundle").toString(),
                    setting("excludeApp"));
#else
    live = beginTap(feed);
#endif
    if (!live)
      stopTap();
    else
      primeDisplay();
    status.setText(live ? uiText("Listening to system audio")
                        : uiText("Capture unavailable. Check output and permissions."));
  }
  void highlight() {
    int selected = pageIndex == Dances       ? current()->danceStyle()
                   : pageIndex == Visualizer ? current()->visualizer()
                                             : current()->skin;
    for (auto *card : cards)
      card->setChecked(card->property("idx").toInt() == selected);
  }
  void toggleAdvanced() {
    bool deep = views->currentIndex() == 0;
    views->setCurrentIndex(deep ? 1 : 0);
    advanced->setText(uiText(deep ? "Back to gallery" : "Advanced settings"));
    if (!deep)
      browse(pageIndex);
  }
  std::function<void()> refreshGuide;
  void browse(Page page) {
    QSignalBlocker block(tabs);
    tabs.setCurrentIndex(page);
    const bool changing = pageIndex != page;
    pageIndex = page;
    if (refreshGuide) refreshGuide();
    cardScroll->setVisible(page != Appearance);
    appearance.setVisible(page == Appearance);
    previewEffects.reset();
    if (changing)
      cardScroll->verticalScrollBar()->setValue(0);
    packFooter.setVisible(page == Characters);
    const auto dances = danceNames();
    cards.clear();
    while (auto *i = grid.takeAt(0)) {
      delete i->widget();
      delete i;
    }

    for (int i = 0; i < (page == Appearance ? 0
                         : page == Dances       ? dances.size()
                         : page == Visualizer ? effects.size()
                                              : cast.size());
         ++i) {
      int row = i / 3, col = i % 3;
      auto *btn = new QToolButton;
      btn->setText(page == Dances       ? uiText(dances[i])
                   : page == Visualizer ? uiText(effects[i])
                                        : cast[i].name);
      btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
      btn->setCheckable(true);
      btn->setFixedSize(132, page == Characters ? 122 : 108);
      btn->setCursor(Qt::PointingHandCursor);
      btn->setProperty("idx", i);
      btn->setIconSize(QSize(90, 78));
      if (page == Characters) {
        const auto &skin = cast[i];
        // Reserve the same badge row on every card, including complete packs.
        btn->setIconSize(QSize(90, 72));
        btn->setStyleSheet("QToolButton { padding-top:14px; }");
        btn->setToolTip(skin.coverage());
        btn->setAccessibleDescription(skin.coverage());
        if (!skin.spins()) {
          auto *badge = new QLabel(uiText("Incomplete"), btn);
          badge->setObjectName("incomplete");
          badge->setAttribute(Qt::WA_TransparentForMouseEvents);
          badge->setStyleSheet("background:#493719; color:#ffdc91; font-size:10px;"
                              "font-weight:600; border:0; border-radius:5px; padding:1px 5px;");
          badge->adjustSize();
          badge->move((btn->width() - badge->width()) / 2, 4);
        }
      }
      cards << btn;
      grid.addWidget(btn, row, col);
      connect(btn, &QPushButton::clicked, this, [this, page, i] {
        if (page == Characters)
          selectSkin(cast[i].name);
        else
          applyStyle(page == Dances, i);
      });
    }
    highlight();
  }
  void welcome() {
    // A short, dismissible guide for the first import. No extra setup page.
    auto *guide = new QWidget(&gallery);
    guide->setObjectName("welcome");
    auto *row = new QHBoxLayout(guide);
    row->setContentsMargins(4, 0, 4, 0);
    auto *tip = new QLabel;
    tip->setWordWrap(true);
    row->addWidget(tip, 1);
    auto *next = new QPushButton;
    auto *skip = new QPushButton(uiText("Skip"));
    row->addWidget(next);
    row->addWidget(skip);
    static_cast<QVBoxLayout *>(gallery.layout())->insertWidget(1, guide);
    current()->guide = guide;
    refreshGuide = [=, this] {
      const QStringList tips = {uiText("Drag your dancer anywhere on the desktop."),
          uiText("Pick a visualizer to move with the music."),
          uiText("Choose a dance, then play music in any app."),
          uiText("Adjust the colors and size of your effects.")};
      tip->setText(tips.at(pageIndex));
      next->setText(uiText(pageIndex == Appearance ? "Done" : "Next"));
      skip->setText(uiText("Skip"));
      skip->setVisible(pageIndex != Appearance);
    };
    auto dismiss = [this, guide] {
      refreshGuide = {};
      guide->hide();
      guide->deleteLater();
    };
    connect(next, &QPushButton::clicked, guide, [this, dismiss] {
      if (pageIndex == Appearance) dismiss();
      else tabs.setCurrentIndex(pageIndex + 1);
    });
    connect(skip, &QPushButton::clicked, guide, dismiss);
    tabs.setCurrentIndex(Characters);
    refreshGuide();
    guide->show();
  }

  Studio() {
    auto *shell = new QVBoxLayout(this);
    shell->setContentsMargins(10, 8, 10, 8);
    shell->setSpacing(5);
    views = new QStackedWidget;
    views->setFixedSize(456, qMin(524, screen()->availableGeometry().height() - 130));
    shell->addWidget(views);
    views->addWidget(&gallery);
    auto *settings = new QWidget;
    auto *left = new QScrollArea;
    left->setFrameShape(QFrame::NoFrame);
    left->setWidgetResizable(true);
    left->setWidget(settings);
    views->addWidget(left);
    // Never cache a translucent rendering of the stack. On macOS the
    // previous gallery could survive under the scroll area's native controls.
    views->setAutoFillBackground(true);
    left->viewport()->setAutoFillBackground(true);
    settings->setAutoFillBackground(true);
    advanced = new QPushButton;
    advanced->setCursor(Qt::PointingHandCursor);
    auto muted = advanced->palette();
    auto ink = muted.color(QPalette::WindowText);
    ink.setAlpha(178);
    muted.setColor(QPalette::Text, ink);
    advanced->setPalette(muted);
    advanced->setStyleSheet("QPushButton { background:transparent; border:none; color:palette(text); font-size:12px; padding:6px; }"
                            "QPushButton:hover,QPushButton:focus {background:rgba(128,128,128,0.12);border-radius:8px;}");
    auto *footer = new QHBoxLayout;
    auto *installed = new QLabel("v" BEATBUDDY_VERSION);
    installed->setObjectName("installedVersion");
    installed->setStyleSheet("color:palette(text);font-size:11px;padding-left:6px;");
    installed->setPalette(muted);
    footer->addWidget(installed, 1);
    footer->addWidget(advanced, 2);
    footer->addStretch(1);
    shell->addLayout(footer);
    connect(advanced, &QPushButton::clicked, this, &Studio::toggleAdvanced);
    auto *panel = new QVBoxLayout(&gallery);
    panel->setContentsMargins(8,2,8,4);
    panel->setSpacing(8);
    panel->addWidget(&tabs);
    auto *scroll = new QScrollArea;
    cardScroll = scroll;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setLayout(&grid);
    grid.setContentsMargins(2, 6, 2, 6);
    grid.setSpacing(6);
    grid.setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    page->setStyleSheet(
        "QToolButton {background:rgba(128,128,128,0.09); border:1px solid "
        "rgba(128,128,128,0.24); border-radius:10px;}"
        "QToolButton:hover {background:rgba(69,157,213,0.12);}"
        "QToolButton:checked {color:palette(window-text);selection-color:palette(window-text);border:2px solid "
        "#459dd5;background:rgba(69,157,213,0.17);}");
    scroll->setWidget(page);
    panel->addWidget(scroll, 1);
    panel->addWidget(&packFooter);
    panel->addWidget(&appearance, 1);
    appearance.hide();
    tabs.changed = [this](int index) { browse(Page(index)); };
    add();
    player.setAudioOutput(&output);
    player.setAudioBufferOutput(&buffers);
    connect(&buffers, &QAudioBufferOutput::audioBufferReceived, this,
            [this](const QAudioBuffer &buf) {
              if (live || !buf.isValid())
                return;
              auto f = buf.format();
              if (f.sampleFormat() == QAudioFormat::Float)
                meter.feed(buf.constData<float>(), buf.sampleCount(),
                           f.channelCount(), f.sampleRate());
              else {
                QVector<float> a(buf.frameCount());
                for (int i = 0; i < a.size(); i++)
                  a[i] = f.normalizedSampleValue(buf.constData<char>() +
                                                 i * f.bytesPerFrame());
                meter.feed(a.data(), a.size(), 1, f.sampleRate());
              }
            });
    auto *layout = new QVBoxLayout(settings);
    layout->setContentsMargins(16, 10, 16, 10);
    layout->setSpacing(6);
    settings->setStyleSheet(R"(
      QPushButton, QComboBox {
        background-color: rgba(128,128,128,0.13);
        border: 1px solid rgba(128,128,128,0.22);
        border-radius: 7px;
        padding: 0 6px;
        min-height: 25px;
      }
      QPushButton:hover, QComboBox:hover { background-color: rgba(69,157,213,0.16); }
      QPushButton:pressed, QPushButton:checked { background-color: rgba(69,157,213,0.25); }
      QPushButton:focus, QComboBox:focus { border-color: #459dd5; }
      QComboBox { padding-left: 10px; }
    )");
    appearance.setStyleSheet(settings->styleSheet());
    auto section = [&](QString title) {
      auto *l = new QLabel(title);
      l->setStyleSheet("font-size:11px; font-weight:600; letter-spacing:1px; "
                       "color:#459dd5; padding-top:6px;");
      layout->addWidget(l);
    };
    auto row = [&]() {
      auto *r = new QHBoxLayout;
      r->setSpacing(6);
      layout->addLayout(r);
      return r;
    };
    auto btn = [this](auto *l, QString name, auto fn) {
      auto *b = new QPushButton(name);
      b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
      l->addWidget(b, 1);
      connect(b, &QPushButton::clicked, this, fn);
      return b;
    };
    auto field = [&](QString name) {
      auto *r = row();
      auto *label = new QLabel(name);
      label->setFixedWidth(130);
      r->addWidget(label);
      return r;
    };
    auto choice = [&](QString key, QString name, QStringList values,
                      int def = 0) {
      auto *r = field(name);
      auto *c = new QComboBox;
      c->setObjectName(key);
      r->addWidget(c, 1);
      c->addItems(values);
      c->setCurrentIndex(setting(key, def));
      connect(c, &QComboBox::currentIndexChanged, this, [this, key](int i) {
        prefs->setValue(key, i);
        if (key == "size")
          for (auto *d : dancers)
            d->configure();
      });
      return c;
    };
    auto check = [&](auto *r, QString key, QString text, int def) {
      auto *c = new QCheckBox(text);
      c->setObjectName(key);
      c->setChecked(setting(key, def));
      r->addWidget(c, 1);
      connect(c, &QCheckBox::toggled, this, [this, key](bool b) {
        prefs->setValue(key, int(b));
        for (auto *d : dancers)
          d->configure();
      });
    };
    layout->addWidget(&target);
    individual.setChecked(true);
    layout->addWidget(&individual);
    auto *r = row();
    auto *centerButton = btn(r, "Center", [this] { current()->center(); });
    btn(r, "Mirror", [this] {
      current()->mirror = !current()->mirror;
      refresh(target.currentIndex());
    });
    connect(&target, &QComboBox::currentIndexChanged, this,
            [this](int) { focus(current()->id); });
    auto *packs = new QHBoxLayout(&packFooter);
    packs->setContentsMargins(2, 4, 2, 0);
    packs->setSpacing(6);
    packFooter.setStyleSheet(settings->styleSheet());
    btn(packs, "Import…", [this] {
      auto path = QFileDialog::getOpenFileName(
          this, uiText("Install character"), {}, uiText("BeatBuddy character (*.bbpack)"));
      if (path.isEmpty())
        return;
      if (!BuddyPack::install(path, packDirectory())) {
        QMessageBox::warning(this, uiText("Cannot install character"),
                             uiText("Check the archive, write access and whether this character is already installed."));
        return;
      }
      selectSkin(cast.last().name);
      browse(Characters);
    });
    btn(packs, "Export selected…", [this] {
      auto skin = cast[current()->skin];
      auto name = skin.name;
      name.replace(QRegularExpression("[^a-zA-Z0-9 _()-]"), "_");
      auto path = QFileDialog::getSaveFileName(
          this, uiText("Export character"), name + ".bbpack",
          uiText("BeatBuddy character (*.bbpack)"));
      if (path.isEmpty())
        return;
      if (!path.endsWith(".bbpack", Qt::CaseInsensitive)) {
        path += ".bbpack";
        if (QFileInfo::exists(path) &&
            QMessageBox::question(this, uiText("Replace character archive?"), path,
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes)
          return;
      }
      if (!BuddyPack::write(path, skin))
        QMessageBox::warning(this, uiText("Cannot export character"),
                             uiText("Choose a writable destination."));
    });
    btn(packs, "Load folder…", [this] {
      auto dir = QFileDialog::getExistingDirectory(this);
      if (dir.isEmpty())
        return;
      if (!loadPack(dir)) {
        status.setText(uiText("Invalid or duplicate character pack"));
        return;
      }
      auto dirs = prefs->value("packs").toStringList();
      dirs << dir;
      prefs->setValue("packs", dirs);
      selectSkin(cast.last().name);
      browse(Characters);
    });
    r = row();
    btn(r, "+ Dancer", [this] { add(); });
    btn(r, "Remove extras", [this] {
      if (current()->id)
        remove(current()->id);
      else
        while (dancers.size() > 1)
          remove(dancers.last()->id);
    });
    auto *lock = new QPushButton("Lock position and pass clicks through");
    lock->setObjectName("lockPosition");
    lock->setCheckable(true);
    lock->setChecked(setting("locked"));
    centerButton->setDisabled(lock->isChecked());
    layout->addWidget(lock);
    connect(lock, &QPushButton::toggled, this, [this, centerButton](bool on) {
      prefs->setValue("locked", int(on));
      centerButton->setDisabled(on);
      for (auto *d : dancers)
        d->configure();
    });
    section("DISPLAY");
    choice("performance", "Performance", {"Auto", "Eco 30 FPS", "Smooth 60 FPS"});
    choice("intensity", "Dance intensity", {"Adaptive", "Relaxed", "Energetic"});
    check(row(), "obs", "OBS window", 0);
    check(row(), "notebook", "Take notes during speech (beta)", 0);
    choice("idle", "On silence", {"Hide", "Rest", "Wait"});
    QStringList sizes = {"Small", "Medium", "Large"};
    choice("size", "Display size", sizes);
    auto *advancedLayout = layout;
    layout = new QVBoxLayout(&appearance);
    layout->setContentsMargins(16,0,16,14);
    layout->setSpacing(10);
    preview.setAlignment(Qt::AlignCenter);
    preview.setStyleSheet("background:#191827; border-radius:16px");
    preview.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    layout->addWidget(&preview, 1);
    // Preserve older single selections, leaving the retired slot empty.
    if (!prefs->contains("accentMask")) {
      const int old = setting("accent");
      prefs->setValue("accentMask", old >= 1 && old <= 8 && old != 6 ? 1 << old : 0);
    }
    auto *layers = new AccentPicker;
    layers->setObjectName("accent");
    layers->addItem(QString());
    field("Accents")->addWidget(layers, 1);
    auto *layerMenu = layers->choices;
    const QStringList names{"Off", "Musical notes", "Foot ripples", "Afterimage",
                            "Bass shockwave", "Lightning", "", "Neon outline", "Disco floor"};
    auto refreshLayers = [layers, layerMenu, names] {
      const int mask = setting("accentMask");
      QStringList chosen;
      for (auto *action : layerMenu->actions()) {
        const int i = action->data().toInt();
        action->setText(uiText(names[i]));
        action->setChecked(i ? (mask & (1 << i)) != 0 : !mask);
        if (i && action->isChecked()) chosen << action->text();
      }
      layers->setItemText(0, chosen.isEmpty() ? uiText("Off") : chosen.size()==1 ?
                      chosen.first() : uiText("%1 active").arg(chosen.size()));
      layers->setToolTip(chosen.join(", "));
    };
    for (int i=0; i<names.size(); ++i) {
      if (names[i].isEmpty()) continue;
      auto *action = layerMenu->addAction(names[i]);
      action->setData(i);
      action->setCheckable(true);
      connect(action, &QAction::triggered, this, [i, refreshLayers] {
        prefs->setValue("accentMask", i ? setting("accentMask") ^ (1 << i) : 0);
        refreshLayers();
      });
    }
    choice("radius", "Effect size", sizes, 1);
    auto mode = choice("cycle", "Color mode", {"Fixed", "Color Cycle"}, 1);
    auto *controls = new QStackedWidget;
    controls->setFixedHeight(mode->sizeHint().height());
    auto *fixed = new QWidget;
    auto *fixedRow = new QHBoxLayout(fixed);
    fixedRow->setContentsMargins(0, 0, 0, 0);
    fixedRow->setSpacing(6);
    auto *preset = new QComboBox;
    preset->addItems({"Ice", "Pink", "Amber", "Mint", "Violet", "Sun", "Snow"});
    preset->setCurrentIndex(setting("preset"));
    fixedRow->addWidget(preset, 2);
    controls->addWidget(fixed);
    auto *cycling = new QWidget;
    auto *cycleRow = new QHBoxLayout(cycling);
    cycleRow->setContentsMargins(0, 0, 0, 0);
    controls->addWidget(cycling);
    auto *controlLabel = new QLabel;
    controlLabel->setFixedWidth(130);
    r = row();
    r->addWidget(controlLabel);
    r->addWidget(controls, 1);
    connect(preset, &QComboBox::activated, this, [](int i) {
      prefs->setValue("preset", i);
      prefs->setValue("color",
                      QStringList{"#48ddff", "#ff64af", "#ffb144", "#60ffbd",
                                  "#bf86ff", "#fff166", "#ffffff"}[i]);
    });
    btn(fixedRow, "Custom", [this] {
      auto c = QColorDialog::getColor(tint(), this);
      if (c.isValid())
        prefs->setValue("color", c.name());
    });
    auto speed = new QSlider(Qt::Horizontal);
    speed->setRange(10, 120);
    speed->setInvertedAppearance(true);
    speed->setValue(setting("speed", 45));
    cycleRow->addWidget(speed);
    connect(speed, &QSlider::valueChanged,
            [](int v) { prefs->setValue("speed", v); });
    auto enable = [=](int i) {
      controls->setCurrentIndex(i);
      controlLabel->setText(i ? uiText("Cycle speed") : uiText("Color"));
    };
    connect(mode, &QComboBox::currentIndexChanged, this, enable);
    enable(mode->currentIndex());
    layout = advancedLayout;
    std::function<void()> refreshSource;
    section("AUDIO & APP");
    auto *language = choice("language", "Language", {"System", "English", "Русский"});
    r = row();
    btn(r, "Listen / stop", [this] { listen(); });
#ifdef Q_OS_MACOS
    if (canFilterApps()) {
      auto *source = btn(r, "Source", []{});
      auto *sources = new QMenu(source);
      source->setMenu(sources);
      auto updateSource = [source] {
        auto name = prefs->value("sourceApp").toString();
        auto label = name.isEmpty()
                         ? QString(uiText("All apps"))
                         : (setting("excludeApp") ? uiText("Except ") : uiText("Only ")) + name;
        source->setText(
            source->fontMetrics().elidedText(label, Qt::ElideRight, 72));
        source->setToolTip(uiText("Live audio source · ") + label);
      };
      refreshSource = updateSource;
      updateSource();
      connect(sources, &QMenu::aboutToShow, this,
              [this, sources, updateSource] {
                sources->clear();
                auto option = [this, updateSource](QMenu *menu, QString id,
                                                   QString name, bool exclude) {
                  auto *a = menu->addAction(
                      name, this, [this, id, name, exclude, updateSource] {
                        bool restart = live;
                        if (restart)
                          listen();
                        prefs->setValue("sourceBundle", id);
                        prefs->setValue("sourceApp",
                                        id.isEmpty() ? QString() : name);
                        prefs->setValue("excludeApp", int(exclude));
                        updateSource();
                        if (restart)
                          listen();
                      });
                  a->setCheckable(true);
                  a->setChecked(prefs->value("sourceBundle").toString() == id &&
                                bool(setting("excludeApp")) == exclude);
                };
                option(sources, {}, uiText("All apps"), false);
                auto *only = sources->addMenu(uiText("Only"));
                auto *except = sources->addMenu(uiText("Exclude"));
                auto apps = runningApps();
                for (auto it = apps.cbegin(); it != apps.cend(); ++it) {
                  option(only, it.key(), it.value(), false);
                  option(except, it.key(), it.value(), true);
                }
              });
    }
#endif
    check(r, "autoListen", "On launch", 1);
    r = row();
    btn(r, "Open music…", [this] { open(QFileDialog::getOpenFileName(this)); });
    pauseButton = btn(r, "Pause / Resume", [this] { pauseOrResume(); });
    r = row();
    r->setSpacing(10);
    check(r, "top", "On top", 1);
    check(r, "spaces", "All desktops", 1);
    hideButton = btn(r, "Hide / Show", [this] { toggleHidden(); });
    status.setMinimumWidth(0);
    status.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    status.setFixedHeight(18);
    status.setText("Ready");
    status.setStyleSheet("font-size:11px;color:#949ba5;");
    layout->addWidget(&status);
    layout->addStretch();
    r = row();
    updateButton = btn(r, "Check updates", [this] { checkUpdates(); });
    btn(r, "Hotkeys…", [this] { hotkeys.edit(this, *prefs); });
    btn(r, "Quit", [] { qApp->quit(); });
    refresh(0);

    shell->setSizeConstraint(QLayout::SetFixedSize);
#ifdef Q_OS_MACOS
    tray.setIcon(buddyIcon(true));
#else
    tray.setIcon(QApplication::windowIcon());
#endif
    menu.addAction("Options", this, [this] { focus(current()->id); });
    menu.addAction("Listen / stop", this, [this] { listen(); });
    pauseAction = menu.addAction("Pause / Resume", this, [this] { pauseOrResume(); });
    hideAction = menu.addAction("Hide / Show", this, [this] { toggleHidden(); });
    menu.addAction("Quit", qApp, &QApplication::quit);
    tray.setContextMenu(&menu);
    for (auto *button : {pauseButton, hideButton}) {
      button->setCheckable(true);
      button->setStyleSheet("QPushButton:checked { background:#762f39; color:white;"
                            " border-color:#b55a66; }"
                            "QPushButton:checked:hover { background:#903b47; }");
    }
    connect(&player, &QMediaPlayer::playbackStateChanged, this,
            [this] { updateStates(); });

    // Bind original captions once. Never translate user-supplied names.
    QList<std::function<void()>> captions;
    auto bindText = [&](auto *item) {
      captions.append([item, key = item->text()] { item->setText(uiText(key)); });
    };
    for (auto *area : {settings, &packFooter, &appearance})
      for (auto *button : area->findChildren<QAbstractButton *>())
        if (!button->text().isEmpty())
          bindText(button);
    for (auto *label : settings->findChildren<QLabel *>() + appearance.findChildren<QLabel *>())
      if (label != &status && label != controlLabel && label != &preview)
        bindText(label);
    for (auto *action : menu.actions())
      bindText(action);
    for (auto *combo : settings->findChildren<QComboBox *>() + appearance.findChildren<QComboBox *>()) {
      if (combo == &target || combo == layers)
        continue;
      for (int i = 0; i < combo->count(); ++i)
        captions.append([combo, i, key = combo->itemText(i)] {
          combo->setItemText(i, uiText(key));
        });
    }
    auto translate = [=, this](int choice) {
      russianUi = useRussian(choice);
      for (auto &caption : captions)
        caption();
      setWindowTitle(uiText("BeatBuddy · Settings"));
      refreshLayers();
      updateCaption();
      tabs.setTabText(0, uiText("Characters"));
      tabs.setTabText(1, uiText("Visualizer"));
      tabs.setTabText(2, uiText("Dances"));
      tabs.setTabText(3, uiText("Appearance"));
      advanced->setText(uiText(views->currentIndex() == 0 ? "Advanced settings" : "Back to gallery"));
      target.setToolTip(uiText("Only the selected dancer accepts clicks and dragging."));
      individual.setToolTip(uiText("Uncheck to apply the next dance or visualizer choice to everyone."));
      enable(mode->currentIndex());
      if (refreshSource)
        refreshSource();
      updateStates();
      if (pausedLive)
        status.setText(uiText("Listening paused"));
      else if (player.playbackState() == QMediaPlayer::PausedState)
        status.setText(uiText("Playback paused"));
      else if (!live && !player.isPlaying())
        status.setText(uiText("Ready"));
      refresh(target.currentIndex());
      browse(pageIndex);
    };
    connect(language, &QComboBox::currentIndexChanged, this, translate);
    translate(language->currentIndex());
    connect(&tray, &QSystemTrayIcon::activated, this, [this](auto reason) {
      if (reason == QSystemTrayIcon::Trigger)
        focus(current()->id);
    });
    connect(qApp, &QGuiApplication::screenRemoved, this, [this] {
      for (auto *d : dancers)
        d->configure();
    });
    connect(&frame, &QTimer::timeout, this, [this] {
      if (audit)
        audit->advance(meter);
#ifdef Q_OS_MACOS
      if (live && tapClientsChanged()) {
        listen();
        listen();
      }
#endif
      rhythm = meter.read();
      if (live)
        status.setText(rhythm.active ? uiText("System audio · Signal detected")
                                     : uiText("Listening · No signal yet"));
      if (player.isPlaying())
        rhythm = plan.at(playbackPosition(), rhythm);
      else
        reportedPosition = -1;
      // The first callback may contain less than one 20 ms meter window.
      // Wait for startup audio before dropping to the idle timer.
      const bool starting = (live || audit) && listeningStart.isValid() &&
                            listeningStart.elapsed() < 250;
      const int budget = setting("performance");
      static double nextPowerCheck = 0;
      static bool saving = false;
      if (!budget && !audit && seconds() >= nextPowerCheck) {
        nextPowerCheck = seconds() + 15;
        saving = powerSaving();
      }
      const bool eco = budget == 1 || (!budget && (dancers.size() > 4 || saving));
      int interval = rhythm.active || starting ? (eco ? 33 : 16) : 100;
      // Change the choreography envelope only. Preserve measured tempo and phase.
      if (rhythm.active) {
        const int intensity = setting("intensity");
        if (intensity == 1) {
          rhythm.drop = rhythm.metalDrive = rhythm.kickEntrance = false;
          if (rhythm.motion == Motion::Dance) rhythm.motion = Motion::Sway;
        } else if (intensity == 2 && rhythm.motion == Motion::Sway) {
          rhythm.motion = Motion::Dance;
        }
      }
      if (frame.interval() != interval)
        frame.setInterval(interval);
      const double now = seconds();
      if ((live || audit) && rhythm.active) {
        rhythm.beat = rhythm.songBeat =
            displayBeat.advance(rhythm.songBeat, rhythm.bpm, now);
      } else
        displayBeat = {};
      if (!rhythm.active) {
        headClock = {};
        waveClock = {};
      }
      const auto head = rhythm.active ? headClock.advance(rhythm) : rhythm;
      const int wave = rhythm.active ? waveClock.advance(rhythm) : -1;
      const bool liveMusic = (live || audit) && rhythm.active;
      for (auto *d : dancers) {
        d->headBeat = head;
        d->waveMotif = wave;
        if (rhythm.active && (d->danceStyle() == 2 || d->danceStyle() == 11) && cast[d->skin].jumpTurns() &&
            (liveMusic || cast[d->skin].spins()))
          d->jumpBeat = d->jumpIntensity.advance(rhythm);
        else {
          d->jumpBeat.reset();
          d->jumpIntensity = {};
        }
        if (liveMusic && d->danceStyle() == 1 && cast[d->skin].shuffleSteps)
          d->liveShuffleBeat = d->shuffleClock.advance(rhythm, now);
        else {
          d->liveShuffleBeat.reset();
          d->shuffleClock = {};
        }
        d->tick();
      }
      int sample = int(seconds() * 3) % 6;
      static int poses[] = {0, 1, 8, 9, 11, 3};
      if (appearance.isVisible() && preview.height() > 0) {
        const int side = qMin(preview.height(), preview.width());
        QPixmap img(qRound(side * devicePixelRatioF()), qRound(side * devicePixelRatioF()));
        img.setDevicePixelRatio(devicePixelRatioF());
        img.fill(QColor("#191827"));
        QPainter brush(&img);
        Beat demo = rhythm;
        demo.songBeat = demo.beat = seconds() * 2;
        for (int j = 0; j < 21; ++j)
          demo.bars[j] = .5 + .45 * sin(j + demo.beat * 3);
        demo.drop = int(demo.beat) % 4 == 0;
        demo.motion = Motion::Dance;
        brush.setRenderHint(QPainter::Antialiasing);
        effect(brush, QRect(0,0,side,side), current()->visualizer(), tint(),
               .29 + .06 * setting("radius", 1), demo);
        brush.setRenderHint(QPainter::SmoothPixmapTransform);
        const int sz = side * 2 / 3;
        const auto &pix = cast[current()->skin].frames[poses[sample]];
        brush.translate(side / 2. + sz * .085 * sin(demo.beat * 3.14159), (side + sz) / 2.);
        const QRect bounds(-sz / 2, -sz, sz, sz);
        previewEffects.draw(brush, setting("accentMask"), demo, tint(), pix, bounds,
                            .29 + .06 * setting("radius", 1));
        brush.drawPixmap(bounds, pix);
        brush.end();
        preview.setPixmap(img);
      }
      if (gallery.isVisible())
        for (auto *c : cards) {
          int i = c->property("idx").toInt();
          if (pageIndex == Dances) {
            auto &skin = cast[current()->skin];
            Beat preview;
            preview.beat = preview.songBeat = seconds() * 1.65;
            preview.motion = Motion::Dance;
            bool flip = false;
            int key;
            if ((i >= 4 && skin.armSteps) || (i < 4 && skin.hasFootwork)) {
              Step step = danceStep(skin, preview, i);
              key = step.frame;
              flip = step.reverse;
            } else
              key = pose(preview.beat, i, flip, false, Motion::Dance);
            if (c->property("key").isValid() &&
                c->property("key").toInt() == (flip ? -key - 1 : key))
              continue;
            c->setProperty("key", flip ? -key - 1 : key);
            auto icon = skin.frames[key].scaled(172, 172, Qt::KeepAspectRatio,
                                                Qt::SmoothTransformation);
            if (flip)
              icon = icon.transformed(QTransform().scale(-1, 1));
            c->setIcon(icon);
          } else if (pageIndex == Visualizer) {
            QPixmap img(90, 86);
            img.fill(QColor("#191827"));
            QPainter p(&img);
            Beat beat = rhythm;
            beat.beat = seconds() * 2;
            for (int j = 0; j < 21; j++)
              beat.bars[j] = .5 + .45 * sin(j + beat.beat * 3);
            effect(p, img.rect(), i, tint(), .34, beat);
            p.end();
            c->setIcon(img);
          } else
            c->setIcon(cast[i].frames[poses[sample]]);
        }
    });
    frame.setTimerType(Qt::PreciseTimer);
    frame.start(16);
  }
  ~Studio() {
    frame.stop();
    if (live)
      stopTap();
    player.stop();
    qDeleteAll(dancers);
  }
};
// Shared by normal startup and the smoke test, which must not open a real tap.
static void startAudio(const QStringList &args, auto openFile, auto listen) {
  if (args.size() > 1 && QFileInfo(args.last()).isFile())
    openFile(args.last());
  else if (args.contains("--check-live") || setting("autoListen", 1))
    listen();
}

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  app.setWindowIcon(buddyIcon());
  app.setQuitOnLastWindowClosed(false);
  timer.start();
  auto args = app.arguments();
  if (args.value(1) == "--verify-update")
    return Updates::verifyInstalled(args.value(2)) ? 0 : 98;
  const bool benchmark = args.value(1) == "--bench-qa";
  const bool capture = benchmark || args.value(1) == "--paint-qa";
  bool test = capture || args.contains("--check");
  QTemporaryDir tmp;
  QSettings normal("BeatBuddy", "Native"),
      temp(tmp.filePath("test.ini"), QSettings::IniFormat);
  prefs = test ? &temp : &normal;
  russianUi = useRussian(setting("language"));
  if (args.value(1) == "--update-failed")
    QMessageBox::warning(nullptr, "BeatBuddy", uiText("The update failed. Your previous version was restored."));
  auto base = app.applicationDirPath();
#ifdef Q_OS_MACOS
  base += "/../Resources";
#endif
  if (capture) {
    // --paint-qa PACK_DIR PCM_PATH OUTPUT_DIR STYLE_INDEX
    PaintAudit session;
    bool valid = false;
    const int style = args.value(5).toInt(&valid);
    if (args.size() != (benchmark ? 8 : 6) || !valid || style < 0 || style >= 12 ||
        !loadPack(args[2]) || !cast.first().metal() ||
        !session.prepare(args[3], args[4]))
      return 80;
    prefs->setValue("dance", style);
    const int count = benchmark ? args[6].toInt() : 1;
    const int budget = benchmark ? args[7].toInt(&valid) : 0;
    if (!valid || budget < 0 || budget > 2 || count < 1 || count > 12) return 80;
    prefs->setValue("performance", budget);
    prefs->setValue("fx", benchmark ? 8 : 0);
    prefs->setValue("locked", true);
    prefs->setValue("idle", 1);
    Studio ui;
    auto *d = ui.current();
    ui.frame.stop();
    d->skin = 0;
    d->place(d->screen()->availableGeometry().bottomRight() -
                 QPoint(d->width() + 40, d->height() + 40), d->screen());
    d->flash = 0;
    ui.audit = &session;
    if (!benchmark) d->audit = &session;
    for (int i = 1; i < count; ++i) ui.add(false);
    for (auto *actor : ui.dancers) actor->flash = 0;
    QElapsedTimer wall;
    wall.start();
    session.clock.start();
    ui.primeDisplay();
    QTimer::singleShot(int(session.samples.size()/48), Qt::PreciseTimer, &ui, [&] {
      ui.frame.stop();
      for (auto *actor : ui.dancers) actor->hide();
      if (benchmark) {
        QFile stats(session.folder.filePath("stats.json"));
        QJsonObject row{{"dancers", count}, {"performance", budget},
                        {"elapsedMs", wall.elapsed()}, {"ticks", session.updates},
                        {"platform", app.platformName()}, {"audioBlocks", session.blocks}};
        auto json = QJsonDocument(row).toJson();
        app.exit(stats.open(QFile::WriteOnly) && stats.write(json) == json.size() ? 0 : 82);
      } else app.exit(session.save());
    });
    return app.exec();
  }
  loadPack(base + "/Artwork/Atlas");
  QDir packs(base + "/Characters");
  for (auto d : packs.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    loadPack(packs.filePath(d));
  for (auto dir : prefs->value("packs").toStringList())
    loadPack(dir);
  if (!test)
    BuddyPack::restore(packDirectory());
  if (test && args.contains("--pack")) {
    int i = args.indexOf("--pack");
    if (!BuddyPack::install(args.value(i + 1), tmp.filePath("input")))
      return 34;
    args.removeAt(i + 1);
    args.removeAt(i);
  }
  if (test && cast.empty()) {
#ifdef BEATBUDDY_NO_ART
    // Exercise the empty distribution without installing any user data.
    Skin sample;
    sample.name = "Test";
    QPixmap blank(16, 16);
    blank.fill(Qt::transparent);
    sample.frames.fill(blank, 31);
    cast << sample;
#else
    return 1;
#endif
  }
  const bool firstImport = cast.empty();
  while (cast.empty()) {
    auto source = QFileDialog::getOpenFileName(
        nullptr, uiText("Choose your first BeatBuddy character"), {},
        uiText("BeatBuddy character (*.bbpack)"));
    if (source.isEmpty())
      return 0;
    if (!BuddyPack::install(source, packDirectory()))
      QMessageBox::warning(
          nullptr, uiText("Cannot install character"),
          uiText("Choose a valid .bbpack file and check your storage permissions."));
  }
  Studio ui;
  if (!test && args.contains("--skin"))
    ui.selectSkin(args.value(args.indexOf("--skin") + 1));
  if (!test && args.contains("--dance")) {
    int index =
        ui.danceNames().indexOf(args.value(args.indexOf("--dance") + 1));
    if (index >= 0)
      prefs->setValue("dance", index);
  }
  if (test) {
    auto *version = ui.findChild<QLabel *>("installedVersion");
    if (!version || version->text() != "v" BEATBUDDY_VERSION) return 129;
    ui.availableVersion = "1.2.3";
    ui.updateCaption();
    if (ui.updateButton->text() != uiText("Update app")) return 130;
    ui.availableVersion.clear();
    ui.updateCaption();
    if (ui.updateButton->text() != uiText("Check updates")) return 131;
    auto *onLaunch = ui.findChild<QCheckBox *>("autoListen");
    if (!onLaunch || !onLaunch->isChecked()) return 124;
    int taps = 0, files = 0;
    auto launch = [&](QStringList arguments) {
      startAudio(arguments, [&](const QString &) { ++files; }, [&] { ++taps; });
    };
    launch({"BeatBuddy"});
    if (taps != 1 || files) return 125;
    onLaunch->setChecked(false);
    launch({"BeatBuddy"});
    if (taps != 1 || files) return 126;
    onLaunch->setChecked(true);
    launch({"BeatBuddy", QCoreApplication::applicationFilePath()});
    if (taps != 1 || files != 1) return 127;
    launch({"BeatBuddy"});
    if (taps != 2 || files != 1) return 128;
  }
  if (test) {
    for (auto motion : {Motion::Rest, Motion::Sway, Motion::Dance}) {
      for (bool impact : {false, true}) {
        int seen = 0;
        for (int tick = 0; tick < 128; ++tick) {
          bool flip = false;
          int frame = pose(tick / 8., 4, flip, impact, motion);
          if (frame < 28 || frame > 30)
            return 8;
          if (tick % 8 == 0 && (frame != 28 || flip != (tick % 16 == 0)))
            return 10;
          seen |= 1 << (frame - 28);
        }
        if (seen != 7)
          return 9;
      }
    }
    QVector<float> tone(48000);
    for (int i = 0; i < tone.size(); i++)
      tone[i] = .4 * sin(i * .0157);
    ui.meter.feed(tone.data(), tone.size(), 1, 48000);
    rhythm = ui.meter.read();
    if (!rhythm.active)
      return 2;
    ui.add();
    if (ui.target.count() != 2 || ui.current()->id == 0)
      return 16;
    auto *mainDancer = ui.dancers.first();
    auto *copy = ui.current();
    ui.individual.setChecked(false);
    ui.applyStyle(true, 1);
    ui.applyStyle(false, 8);
    ui.individual.setChecked(true);
    ui.applyStyle(true, 2);
    ui.applyStyle(false, 3);
    if (!mainDancer->locked || copy->locked || mainDancer->danceStyle() != 1 ||
        mainDancer->visualizer() != 8 || copy->danceStyle() != 2 || copy->visualizer() != 3)
      return 46;
    ui.target.setCurrentIndex(0);
    if (mainDancer->locked || !copy->locked || !copy->windowFlags().testFlag(Qt::WindowTransparentForInput))
      return 47;
    ui.individual.setChecked(false);
    ui.applyStyle(false, 7);
    if (copy->visualizer() != 7 || copy->danceStyle() != 2)
      return 48;
    ui.current()->mirror = true;
    for (int i = 0; i < effects.size(); i++) {
      prefs->setValue("fx", i);
      prefs->setValue("dance", i % 5);
      if (ui.current()->grab().isNull())
        return 3;
    }
    ui.remove(1);
    if (ui.target.count() != 1 || ui.current()->id != 0)
      return 17;
    for (int i = 0; i < cast.size(); ++i) {
      if (!cast[i].hasFootwork)
        continue;
      ui.selectSkin(cast[i].name);
      if (ui.danceNames().at(2) != "Jumpstyle")
        return 11;
      if (cast[i].hardjump()) {
        JumpIntensity state;
        Beat clock{};
        clock.motion = Motion::Dance;
        clock.bpm = 150;
        int changes = 0, previous = -1;
        QSet<int> seen;
        for (int tick = 0; tick < 64 * 24; ++tick) {
          clock.songBeat = tick / 24.;
          auto input = state.advance(clock);
          const int frame = danceStep(cast[i], input, 11, state).frame;
          if (frame < 0 || frame >= cast[i].frames.size()) return 96;
          seen.insert(frame);
          changes += frame != previous;
          previous = frame;
        }
        if (changes < 170 || changes > 230 || seen.size() < 38 ||
            !seen.contains(243) || !seen.contains(231) ||
            (cast[i].frames.size() == 299 && seen.size() < 60))
          return 97;
      }
      const int styles = cast[i].hardjump() ? 12 : cast[i].metal() ? 11 : cast[i].dashWave() ? 10 : cast[i].bonusSteps() ? 9 : cast[i].industrialSteps ? 7
                          : cast[i].armSteps ? 6 : 4;
      if (cast[i].bonusSteps() && ui.danceNames().size() != styles)
        return 44;
      for (int dance = 0; dance < styles; ++dance) {
        prefs->setValue("dance", dance);
        for (int j = 0; j < 128; ++j) {
          rhythm.songBeat = j / 4.;
          rhythm.bpm = j < 64 ? 95 : 135;
          rhythm.motion = j < 16   ? Motion::Rest
                          : j < 32 ? Motion::Sway
                                   : Motion::Dance;
          rhythm.drop = j >= 112;
          auto step = danceStep(cast[i], rhythm, dance);
          if (step.frame < 31 || step.frame >= cast[i].frames.size() ||
              std::abs(step.slide) > (dance == 1 && cast[i].glide() ? .166 : .13) ||
              ui.current()->grab().isNull())
            return 12;
        }
      }
    }
    // The extended pack must actually exercise its complete movement set.
    QSet<int> used;
    for (int mode = 0; mode < 4; ++mode) {
      Beat testBeat;
      testBeat.motion = Motion::Dance;
      for (int tick = 0; tick < 128; ++tick) {
        testBeat.songBeat = tick / 4.;
        auto step = footwork(testBeat, mode, true);
        if (step.frame < 31 || step.frame >= 79)
          return 18;
        used.insert(step.frame);
      }
    }
    if (used.size() != 48)
      return 19;
    {
      Beat test;
      test.motion = Motion::Dance;
      int locks = 0;
      QSet<int> industrial, weighted;
      for (int i = 0; i < 64; ++i) {
        test.songBeat = i * .5;
        locks += armDance(test, 5).frame == 109;
        auto step = armDance(test, 6);
        if (step.frame < 111 || step.frame >= 127 || step.slide != 0 ||
            step.lift != 0)
          return 39;
        industrial.insert(step.frame);
        auto pivot = armDance(test, 6, true);
        if (pivot.frame < 111 || pivot.frame >= 143 || pivot.slide || pivot.lift)
          return 39;
        weighted.insert(pivot.frame);
      }
      if (locks != 2 || industrial.size() != 16 || weighted.size() != 32)
        return 40;
    }
    for (const auto &skin : cast) {
      if (!skin.armSteps)
        continue;
      QSet<int> keys;
      Beat sample;
      sample.motion = Motion::Dance;
      for (auto [bpm, flick] : {std::pair{95., false},
                                {119.9, false},
                                {120., true},
                                {124.81, true},
                                {137., true}}) {
        sample.bpm = bpm;
        for (int i = 0; i < 256; i++) {
          sample.songBeat = i / 8.;
          for (int mode = 4; mode <= (skin.industrialSteps ? 6 : 5); ++mode) {
            auto step = armDance(sample, mode, skin.industrialFootwork());
            if (step.frame < 95 || step.frame >= skin.frames.size())
              return 29;
            if (mode == 4 && i % 8 == 0 &&
                (step.reverse || step.frame != 95 + 4 * ((i / 8) % 2) + flick))
              return 30;
            keys.insert(step.frame);
          }
        }
      }
      if (keys.size() != (skin.industrialFootwork() ? 48 : skin.industrialSteps ? 32 : 16))
        return 31;
    }
    // At low playback levels, sustained rhythmic bass should still
    // start both routines. A steady tone or treble alone should not.
    {
      Meter meter;
      QVector<float> pcm(96000);
      for (double gain : {.02, .08}) {
        for (int kind : {0, 1, 2}) {
          meter.reset();
          for (int i = 0; i < pcm.size(); ++i) {
            double t = i / 48000.;
            double pulse = i % 24000 < 12000 ? 1. : .25;
            pcm[i] = gain * (kind == 1 ? 1. : pulse) *
                     std::sin(6.283185307 * (kind == 2 ? 2000 : 60) * t);
          }
          meter.feed(pcm.constData(), pcm.size(), 1, 48000);
          auto sample = meter.read();
          if (sample.bassPulse != (kind == 0) ||
              sample.motion == Motion::Dance ||
              (WaveClock{}.advance(sample) >= 0) != sample.bassPulse ||
              (HeadbangClock{}.advance(sample).motion == Motion::Dance) !=
                  sample.bassPulse)
            return 59;
        }
      }
    }
    // Weak four-against-three accents must not trigger hardcore whips.
    {
      HeadbangClock clock;
      Beat sample;
      sample.bpm = 132;
      sample.motion = Motion::Sway;
      clock.advance(sample);
      sample.bpm = 176;
      for (int tick = 1; tick <= 160; ++tick) {
        sample.songBeat = tick / 10.;
        auto held = clock.advance(sample);
        int key = bonusDance(held, 7).frame - 143;
        if (std::abs(held.songBeat - tick * .075) > .001 ||
            (key != 1 && key != 7))
          return 56;
      }
      sample.motion = Motion::Dance;
      for (int tick = 161; tick <= 240; ++tick) {
        sample.songBeat = tick / 10.;
        auto fast = clock.advance(sample);
        if (tick < 219 && fast.bpm != 132)
          return 64;
        if (tick >= 231 && (fast.bpm != 176 || fast.motion != Motion::Dance))
          return 57;
      }
    }
    // A kick arriving just after the grid can still make the first hit.
    // A later accent must not turn a recovery into an extra downstroke.
    for (double phase : {.07, .5}) {
      HeadbangClock clock;
      Beat sample;
      sample.bpm = 132;
      clock.advance(sample);
      sample.songBeat = phase;
      sample.kickEntrance = true;
      if ((bonusDance(clock.advance(sample), 7).frame == 143) != (phase < .1))
        return 65;
    }
    // Metal can sustain a swing through a dense passage without
    // promoting ordinary Headbanging or cutting off mid-beat.
    {
      HeadbangClock clock;
      Beat sample;
      sample.bpm = 92;
      sample.metalDrive = true;
      const auto held = clock.advance(sample);
      if (metalDance(held).frame != 199 || bonusDance(held, 7).frame == 143)
        return 70;
      sample.metalDrive = false;
      sample.songBeat = .5;
      if (!clock.advance(sample).metalDrive)
        return 71;
      sample.songBeat = 1;
      if (clock.advance(sample).metalDrive)
        return 72;
    }
    // Each headbang should already be down at the beat, then rise,
    // swing back and snap down again without skipping a stage.
    for (int bpm : {95, 128, 132, 159, 160, 180}) {
      Beat sample;
      sample.motion = Motion::Dance;
      sample.bpm = bpm;
      int previous = -1, changes = 0;
      for (int i = 0; i < 4 * 3600 / bpm; ++i) {
        sample.songBeat = i * bpm / 3600.;
        int key = bonusDance(sample, 7).frame - 143;
        if (sample.songBeat - int(sample.songBeat) < .05 && key != 0 && key != 4)
          return 44;
        if ((key >= 4 && key <= 6) || (bpm >= 128 && key == 2) ||
            (bpm >= 160 && key == 3))
          return 53;
        if (key != previous) {
          static constexpr int rebound[] = {0, 1, 3, 7, 1};
          if (bpm >= 128 && bpm < 160 && key != rebound[changes % 5])
            return 66;
          ++changes;
        }
        previous = key;
      }
      if (changes < 16)
        return 45;
    }
    {
      Beat sample;
      QSet<int> poses;
      for (auto mode : {Motion::Rest, Motion::Sway, Motion::Dance}) {
        sample.motion = mode;
        for (int i = 0; i < 128; ++i) {
          sample.songBeat = i / 4.;
          auto step = dashWave(sample);
          if (step.frame < 175 || step.frame >= 199 || step.slide || step.lift ||
              (mode == Motion::Rest && step.frame >= 183))
            return 54;
          poses.insert(step.frame);
        }
      }
      if (poses.size() != 24)
        return 55;
    }
    {
      WaveClock clock;
      Beat sample;
      for (int tick = 0; tick < 4 * 176; ++tick) {
        sample.songBeat = tick / 4.;
        int beat = tick / 4;
        sample.motion = beat < 64 || beat >= 80 ? Motion::Dance : Motion::Rest;
        int motif = clock.advance(sample);
        if (beat == 64)
          continue; // Finish the preceding beat.
        int expected = beat < 32 ? 0 : beat < 64 ? 1 : beat < 80 ? -1
                                    : beat < 112 ? 2 : 0;
        if (motif != expected)
          return 58;
      }
    }
    {
      WaveClock clock;
      Beat sample;
      for (int b = 0; b <= 44; ++b) {
        sample.songBeat = b;
        sample.bassPulse = b < 40 || b == 44;
        int motif = clock.advance(sample);
        if ((b == 39 && motif != 1) || (b == 44 && motif != 0))
          return 61;
      }
    }
    // Extended kicks should resolve into a flexed recovery on the
    // same beat. Include every combination at several listening tempos.
    for (int bpm : {95, 135, 175, 195}) {
      Beat beat;
      beat.bpm = bpm;
      beat.motion = Motion::Dance;
      int held = 0, hits = 0;
      for (int ms = 0; ms < 64 * 60000 / bpm; ms += 10) {
        beat.songBeat = ms * bpm / 60000.;
        int pose = jumpCombo(beat, 0).frame;
        bool extended = pose == 39 || pose == 41 || pose == 69 || pose == 73 ||
                        pose == 167 || pose == 220 || pose == 222 || pose == 235 ||
                        pose == 239 || pose == 240 || pose == 241 || pose == 242;
        if (extended && !held) ++hits;
        held = extended ? held + 10 : 0;
        if (held > 110) return 93;
      }
      if (!hits) return 94;
    }
    // A turn must finish in order even if the beat loses intensity.
    for (int turns : {1, 2}) {
      Beat beat;
      int frames = 0, previous = -1;
      for (int i = 0; i < 240; ++i) {
        beat.songBeat = i / 60.;
        auto pose = jumpCombo(beat, turns);
        if (pose.frame >= 227 && pose.frame <= 234 && pose.frame != previous) {
          if (pose.frame != 227 + frames % 8)
            return 90;
          ++frames;
        }
        previous = pose.frame;
      }
      if (frames != turns * 8 + 1 || previous != 223)
        return 91;
    }
    {
      JumpIntensity clock;
      Beat rhythm;
      rhythm.bpm = 135;
      rhythm.motion = Motion::Dance;
      for (int i = 0; i < 112; ++i) {
        rhythm.songBeat = i / 2.;
        if (i == 105) rhythm.motion = Motion::Rest;
        clock.advance(rhythm);
        if (clock.turns != (i >= 104 ? 2 : i >= 40 && i < 48 ? 1 : 0))
          return 92;
      }
    }
    // Optional turn library and spin frequency, even in an art-free build.
    {
      Beat sample;
      sample.motion = Motion::Dance;
      // Check both mirrored cycles and every permitted intensity change.
      auto heading = [](Step step) {
        int f = step.frame;
        int angle = f == 174 ? 135
                    : f == 75 || f == 172 ? -135
                    : f >= 76 && f <= 78 || f >= 159 && f <= 166 || f == 173 ? 180
                    : f >= 39 && f <= 42 || f >= 59 && f <= 61 ||
                      f == 73 || f == 74 ? -90
                    : f == 62 || f == 63 || f == 71 || f == 72 ||
                      f >= 167 && f <= 171 ? -45 : 0;
        return step.reverse ? -angle : angle;
      };
      for (int tick = 0; tick < 256; ++tick) {
        for (auto before : {Motion::Rest, Motion::Sway, Motion::Dance}) {
          for (auto after : {Motion::Rest, Motion::Sway, Motion::Dance}) {
            JumpIntensity clock;
            Beat input;
            input.songBeat = tick / 4.;
            input.motion = before;
            int a = heading(footwork(clock.advance(input), 2, true, true, true));
            input.songBeat += .25;
            input.motion = after;
            auto next = clock.advance(input);
            int b = heading(footwork(next, 2, true, true, true));
            if (next.motion != (tick % 2 ? after : before) ||
                std::abs(std::remainder(b - a, 360.)) > 45)
              return 89;
          }
        }
      }
      QSet<int> jumpKeys;
      int spin = 0, classic = 0;
      for (int tick = 0; tick < 512; ++tick) {
        sample.songBeat = tick / 4.;
        int key = footwork(sample, 2, true, true, true).frame;
        if (key < 31 || key >= 175)
          return 49;
        jumpKeys.insert(key);
        spin += footwork(sample, 1, true, true, true).frame == 43;
        classic += footwork(sample, 1, true, true).frame == 43;
      }
      if (jumpKeys.size() != 40 || spin != 2 || classic != 8)
        return 50;
      sample.motion = Motion::Sway;
      QSet<int> steadyKeys;
      int previous = -1;
      for (int tick = 0; tick < 128; ++tick) {
        sample.songBeat = tick / 4.;
        int key = footwork(sample, 2, true, true, true).frame;
        if (!jumpKeys.contains(key) || (tick % 2 && key != previous))
          return 51;
        steadyKeys.insert(key);
        previous = key;
      }
      if (steadyKeys.size() < 32 || !steadyKeys.contains(31 + 8) ||
          !steadyKeys.contains(31 + 132))
        return 52;
    }
    // Fast breaks keep a gentle nod. Full downstrokes wait for the drop.
    for (int bpm : {132, 175}) {
      Beat test;
      test.bpm = bpm;
      for (int beat = 0; beat < 8; ++beat) {
        test.songBeat = beat;
        if (bonusDance(test, 7).frame != (beat % (bpm == 175 ? 2 : 4) ? 150 : 144))
          return 62;
      }
    }
    // Check all pack generations even in builds without bundled art.
    for (int count : {143, 159, 175, 199, 207}) {
      QSet<int> bonus, accents;
      Beat test;
      test.motion = Motion::Dance;
      for (int tick = 0; tick < 1024; ++tick) {
        test.songBeat = tick / 8.;
        auto mix = freestyle(test, count);
        if (mix.frame < 31 || mix.frame >= count || std::abs(mix.slide) > .096)
          return 41;
        for (auto motion : {Motion::Rest, Motion::Sway, Motion::Dance}) {
          Beat sample = test;
          sample.motion = motion;
          int key = freestyle(sample, count).frame;
          if ((key >= 43 && key <= 46) || (key >= 55 && key <= 58) ||
              (key >= 151 && key <= 158))
            return 63;
        }
        accents.insert(mix.frame);
        for (int mode : {7, 8}) {
          int key = bonusDance(test, mode).frame;
          if (key < 143 + 8 * (mode - 7) || key >= 151 + 8 * (mode - 7))
            return 42;
          bonus.insert(key);
        }
      }
      if (bonus.size() != 12 || !accents.contains(39) || !accents.contains(103) ||
          !accents.contains(128) || !accents.contains(95) ||
          (count >= 159 && !accents.contains(143)))
        return 43;
    }
    auto sampleSkin = cast.last();
    for (const auto &candidate : cast)
      if (candidate.armSteps && sampleSkin.notebook.empty())
        sampleSkin = candidate;
    sampleSkin.name = "Round trip";
    auto path = tmp.filePath("one.bbpack"),
         installed = tmp.filePath("installed");
    if (!BuddyPack::write(path, sampleSkin) ||
        !BuddyPack::install(path, installed) ||
        BuddyPack::install(path, installed))
      return 32;
    cast.removeLast();
    QFile::remove(path);
    QFile invalid(path);
    if (!invalid.open(QIODevice::WriteOnly))
      return 35;
    invalid.write("BBP1");
    invalid.close();
    if (BuddyPack::install(path, installed))
      return 36;
    auto count = cast.size();
    BuddyPack::restore(installed);
    if (cast.size() != count + 1 ||
        cast.last().frames.size() != sampleSkin.frames.size() ||
        cast.last().notebook.size() != sampleSkin.notebook.size() ||
        cast.last().industrialSteps != sampleSkin.industrialSteps ||
        cast.last().name != sampleSkin.name)
      return 33;
    cast.removeLast();
    // The brown material preserves alpha and leaves neutral armour,
    // skin and the lower half of the sprite unchanged.
    {
      QImage probe(64, 100, QImage::Format_ARGB32);
      probe.fill(qRgb(90, 69, 64));
      probe.setPixel(3, 5, qRgb(175, 175, 175));
      probe.setPixel(4, 6, qRgb(251, 195, 162));
      probe.setPixel(0, 1, qRgba(90, 69, 64, 88));
      HairTone::shade(probe);
      if (qRed(probe.pixel(2, 8)) >= 90 || qAlpha(probe.pixel(0, 1)) != 88 ||
          probe.pixel(3, 5) != qRgb(175, 175, 175) ||
          probe.pixel(4, 6) != qRgb(251, 195, 162) ||
          probe.pixel(5, 80) != qRgb(90, 69, 64))
        return 76;
    }
    // Full phrases must pivot through diagonals, including at the wrap.
    for (int bpm : {95, 130, 195}) {
      Beat sample;
      sample.bpm = bpm;
      int priorAngle = 0;
      Step prior{};
      QSet<int> seen;
      for (int tick = 0; tick <= 32 * 64; ++tick) {
        sample.songBeat = tick / 64.;
        sample.motion = tick % 121 < 20 ? Motion::Rest : Motion::Dance;
        auto key = Glide::shuffle(sample);
        int angle = int(Glide::facing(key.frame)) * (key.reverse ? 1 : -1);
        if (std::abs(angle - priorAngle) > 1 || std::abs(key.slide) > .166 ||
            (tick && std::abs(key.slide - prior.slide) > .015))
          return 74;
        if (tick && (key.slide - prior.slide) * (((tick - 1) / 512) % 2 ? -1 : 1) < -1e-6)
          return 77;
        prior = key;
        priorAngle = angle;
        seen.insert(key.frame);
      }
      for (int i = 207; i < 219; ++i)
        if (!seen.contains(i))
          return 75;
    }
    ShuffleClock clock;
    Beat jitter;
    for (int i = 0; i < 200; ++i) {
      jitter.songBeat = i * .025 + (i % 20 == 5 ? .42 : 0);
      double previous = clock.phase;
      double progress = clock.advance(jitter, i * .016).songBeat - previous;
      if (progress < 0 || progress > .035)
        return 28;
    }
    // After a fast tempo lock, Shuffle should converge to the kick grid.
    for (int i = 200; i < 500; ++i) {
      jitter.bpm = 195;
      jitter.songBeat = i * .016 * jitter.bpm / 60;
      double previous = clock.phase;
      double value = clock.advance(jitter, i * .016).songBeat;
      if (value <= previous || value - previous > .07 ||
          (i > 450 && std::abs(std::remainder(value - jitter.songBeat, 1.)) > .02))
        return 73;
    }
    for (auto motion : {Motion::Sway, Motion::Dance}) {
      QSet<int> shuffleFrames;
      Beat sample;
      sample.motion = motion;
      Step prior{};
      for (int i = 0; i < 128; ++i) {
        sample.songBeat = i / 4.;
        auto step = footwork(sample, 1, true, true);
        if (step.frame < 31 || step.frame >= 95)
          return 25;
        if (i % 2 &&
            (step.frame != prior.frame || step.reverse != prior.reverse))
          return 27;
        prior = step;
        shuffleFrames.insert(step.frame);
      }
      for (int i = 79; i < 95; ++i)
        if (!shuffleFrames.contains(i))
          return 26;
    }
    // A sprite casts a soft shadow, while the rest of its canvas stays clear.
    QPixmap square(128, 128);
    square.fill(Qt::transparent);
    {
      QPainter paint(&square);
      paint.fillRect(48, 48, 32, 32, Qt::white);
    }
    auto shaded = dancerPixmap(square, 128).toImage();
    if (!ui.current()->windowFlags().testFlag(Qt::NoDropShadowWindowHint) ||
        shaded.pixelColor(64, 64) != QColor(Qt::white) ||
        shaded.pixelColor(64, 81).alpha() == 0 ||
        shaded.pixelColor(64, 100).alpha() != 0)
      return 45;
    auto *language = ui.findChild<QComboBox *>("language");
    if (!language || !useRussian(0, {"ru-RU"}) || useRussian(0, {"de-DE"}) ||
        useRussian(1, {"ru"}) || !useRussian(2, {"en"}))
      return 67;
    language->setCurrentIndex(2);
    ui.pausedLive = true;
    ui.updateStates();
    if (ui.tabs.tabText(0) != "Персонажи" || setting("language") != 2 ||
        ui.pauseButton->text() != "Продолжить" || !ui.pauseButton->isChecked() ||
        ui.pauseAction->text() != ui.pauseButton->text())
      return 68;
    ui.pausedLive = false;
    language->setCurrentIndex(1);
    if (ui.pauseButton->isChecked() || ui.pauseButton->text() != "Pause" ||
        ui.tabs.tabText(0) != "Characters")
      return 69;
    auto *toggle = ui.findChild<QPushButton *>("lockPosition");
    auto *buddy = ui.current();
    buddy->show();
    QPoint before = buddy->pos();
    toggle->setChecked(true);
    if (!buddy->windowFlags().testFlag(Qt::WindowTransparentForInput) ||
        buddy->acceptDrops() || buddy->pos() != before)
      return 20;
    auto pt = buddy->geometry().center();
    buddy->reminder(pt, 1);
    if (buddy->hint.isVisible())
      return 21;
    buddy->reminder(pt, 3.1);
    if (!buddy->hint.isVisible())
      return 22;
    buddy->reminder(pt, 10);
    if (buddy->hint.isVisible())
      return 23;
    ui.handleHotkey(1);
    if (buddy->isVisible() || !setting("hidden") || !ui.hideButton->isChecked() ||
        ui.hideButton->text() != "Show" || ui.hideAction->text() != "Show")
      return 48;
    ui.handleHotkey(1);
    if (!buddy->isVisible() || !buddy->locked || ui.hideButton->isChecked())
      return 49;
    toggle->setChecked(false);
    if (buddy->windowFlags().testFlag(Qt::WindowTransparentForInput) ||
        !buddy->acceptDrops())
      return 24;
    int compact = ui.width();
    ui.browse(Studio::Characters);
    for (auto *card : ui.cards) {
      auto &skin = cast[card->property("idx").toInt()];
      if (card->iconSize() != QSize(90, 72) || card->toolTip().isEmpty() ||
          bool(card->findChild<QLabel *>("incomplete")) == skin.spins())
        return 60;
    }
    if (ui.packFooter.isHidden() || ui.packFooter.findChildren<QPushButton *>().size() != 3)
      return 46;
    ui.browse(Studio::Visualizer);
    if (!ui.packFooter.isHidden())
      return 47;
    if (ui.cards.size() != 12 || ui.dancers.size() != 1)
      return 4;
    if (ui.width() != compact)
      return 13;
    ui.cards.first()->click();
    if (setting("fx") != 0)
      return 14;
    ui.tabs.setCurrentIndex(Studio::Dances);
    if (!ui.packFooter.isHidden() || ui.cards.size() != ui.danceNames().size())
      return 37;
    ui.cards.at(4)->click();
    if (setting("dance") != 4 || !ui.cards.at(4)->isChecked())
      return 38;
    ui.tabs.setCurrentIndex(0);
    if (ui.cards.size() != cast.size())
      return 5;
    ui.cards.first()->click();
    ui.tabs.setCurrentIndex(Studio::Appearance);
    if (!ui.cards.isEmpty() || ui.appearance.isHidden() || !ui.cardScroll->isHidden() ||
        !ui.findChild<QComboBox *>("accent"))
      return 101;
    ui.advanced->click();
    if (!ui.gallery.isHidden() || !ui.findChild<QComboBox *>("performance") ||
        !ui.findChild<QComboBox *>("intensity"))
      return 102;
    ui.advanced->click();
    ui.tabs.setCurrentIndex(Studio::Characters);
    for (int i = 0; i < 4; ++i) {
      ui.advanced->click();
      if (!ui.gallery.isHidden() || ui.views->graphicsEffect() ||
          !ui.views->autoFillBackground() || ui.views->currentWidget()->isHidden())
        return 107;
      ui.advanced->click();
      if (ui.gallery.isHidden() || !ui.views->widget(1)->isHidden())
        return 108;
    }
    if (ui.tray.icon().isNull() || ui.width() != compact)
      return 15;
    ui.welcome();
    auto *guide = ui.findChild<QWidget *>("welcome");
    if (!guide || guide->isHidden()) return 132;
    auto actionsGuide = guide->findChildren<QPushButton *>();
    if (actionsGuide.size() != 2) return 133;
    for (int step = 1; step <= 4; ++step) {
      actionsGuide.first()->click();
      if (step < 4 && ui.pageIndex != step) return 134;
    }
    if (!guide->isHidden()) return 135;
    ui.tabs.setCurrentIndex(0);
    // Route real Qt events through a label, including wheel input while moving.
    {
      Compass strip;
      strip.resize(420, 50);
      strip.show();
      int page = 0;
      strip.changed = [&](int i) { page = i; };
      auto *label = strip.childAt(210, 25);
      if (!label) return 120;
      auto wheel = [&](QPoint pixels, QPoint angles) {
        QWheelEvent e({70,25}, label->mapToGlobal(QPoint(70,25)), pixels, angles,
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(label, &e);
      };
      wheel({}, {0,-120});
      if (page != 1) return 121;
      wheel({70,0}, {});
      if (page != 0) return 122;
      auto mouse = [&](QEvent::Type type, int x) {
        QPoint pt = label->mapFrom(&strip, QPoint(x,25));
        QMouseEvent e(type, pt, label->mapToGlobal(pt),
                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                      Qt::NoModifier);
        QApplication::sendEvent(label, &e);
      };
      mouse(QEvent::MouseButtonPress, 210);
      mouse(QEvent::MouseMove, 320);
      mouse(QEvent::MouseButtonRelease, 320);
      if (page != 3) return 123;
    }
    // Cross the transparent gap above a moving dancer, then click each label.
    {
      Overlay probe(0);
      probe.setFixedSize(252, 216);
      probe.locked = false;
      probe.hover = true;
      probe.retainToolbar({120, 35});
      if (!probe.toolbarVisible()) return 115;
      int action = 0;
      probe.remove = [&](int) { action = 1; };
      probe.edit = [&](int) { action = 2; };
      auto click = [&](int x) {
        QPointF pt(x, 12);
        QMouseEvent press(QEvent::MouseButtonPress, pt, pt, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        probe.mousePressEvent(&press);
      };
      click(42);
      if (action != 1) return 116;
      click(210);
      if (action != 2) return 117;
      probe.retainToolbar({120, -1});
      if (probe.toolbarVisible()) return 118;
      probe.locked = true;
      click(42);
      if (action != 2) return 119;
    }
    // Render the clean capture path independently of a running OBS instance.
    prefs->setValue("obs", 1);
    rhythm.active = rhythm.drop = true;
    rhythm.motion = Motion::Dance;
    auto *subject = ui.current();
    subject->tick();
    if (!subject->capture) return 103;
    // Test capture output on CI even when the package contains no characters.
    {
      auto *obs = subject->capture.get();
      QImage fixture(42,36,QImage::Format_ARGB32_Premultiplied);
      fixture.fill(Qt::transparent);
      QPainter mark(&fixture);
      mark.fillRect(16,12,10,12,Qt::red);
      mark.end();
      obs->frame = fixture;
      for (bool green : {false, true, false}) {
        obs->green = green;
        auto image = obs->grab().toImage();
        if (image.isNull() || image.pixelColor(image.rect().center()) != QColor(Qt::red) ||
            (green ? image.pixelColor(1,1) != QColor(Qt::green)
                   : image.pixelColor(1,1).alpha() != 0))
          return 136;
      }
    }
    // A note already in flight stays on the same path through a turn.
    {
      Accents test;
      auto render = [&](double beat, int shift, int facing) {
        QImage image(240,240,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.translate(120+shift,220);
        painter.scale(facing,1);
        Beat sample;
        sample.songBeat=beat;
        sample.motion=Motion::Dance;
        test.draw(painter,2,sample,Qt::white,{},QRect(-100,-200,200,200),.35);
        painter.end();
        return image;
      };
      auto blank=render(4,0,1);
      auto flight=render(4.25,0,1);
      if (flight==blank || render(4.25,35,-1)!=flight || render(4.6,35,-1)==flight)
        return 113;
    }
    auto actions = ui.findChild<QComboBox *>("accent")->findChild<QMenu *>()->actions();
    if (actions.size()!=8) return 110;
    actions.first()->trigger();
    for (int i = 1; i < actions.size(); ++i) {
      actions[i]->trigger();
      if (!actions[i]->isChecked() || !actions[1]->isChecked()) return 111;
      rhythm.songBeat = 4;
      subject->grab();
      rhythm.songBeat = 4.28;
      subject->grab();
      if (subject->capture->frame.isNull()) return 104;
    }
    actions.first()->trigger();
    if (setting("accentMask")) return 112;
    if (!cast[subject->skin].notebook.empty()) {
      prefs->setValue("notebook",1);
      for (double t : {.1,.3,.6,1.1,1.5,2.7,9.}) {
        rhythm.speechSeconds=t;
        subject->grab();
        if (subject->capture->frame.isNull()) return 109;
      }
      prefs->setValue("notebook",0);
      rhythm.speechSeconds=-1;
    }
    prefs->setValue("hidden", 1);
    subject->tick();
    if (!subject->capture->isVisible() || !subject->capture->frame.isNull()) return 106;
    prefs->setValue("hidden", 0);
    prefs->setValue("obs", 0);
    rhythm = {};
    subject->tick();
    if (subject->capture) return 105;
    qInfo() << cast.size()
            << "skins, 12 effects, audio, galleries and overlays passed";
    if (args.size() == 2)
      return 0;
    for (auto &skin : cast)
      if (skin.hasFootwork) {
        ui.selectSkin(skin.name);
        prefs->setValue("dance", 1);
        break;
      }
    ui.meter.reset();
    ui.output.setMuted(true);
    ui.open(args.last());
    QTimer::singleShot(2400, &ui, [&] {
      qInfo() << "playback" << ui.player.position() << rhythm.level
              << ui.plan.energy.size() << ui.plan.period
              << ui.plan.decoder.errorString();
      app.exit(ui.player.position() > 0 && rhythm.level > 0 ? 0 : 7);
    });
  } else {
    ui.hotkeys.start(&ui, *prefs, [&ui](int action) { ui.handleHotkey(action); });
    ui.tray.show();
    ui.show();
    if (firstImport) {
      ui.welcome();
      auto *actor = ui.current();
      if (!prefs->contains("pos") && ui.frameGeometry().intersects(actor->geometry())) {
        auto bounds = ui.screen()->availableGeometry();
        auto side = ui.frameGeometry().right() + 12;
        if (side + actor->width() > bounds.right())
          side = ui.frameGeometry().left() - actor->width() - 12;
        actor->place({side, ui.frameGeometry().center().y() - actor->height()/2}, ui.screen());
      }
    }
    if (!args.contains("--check-live")) {
      QTimer::singleShot(2500, &ui, [&ui] { ui.checkUpdates(true); });
      auto *daily = new QTimer(&ui);
      QObject::connect(daily, &QTimer::timeout, &ui, [&ui] { ui.checkUpdates(true); });
      daily->start(std::chrono::hours(24));
    }
    startAudio(args, [&](const QString &path) { ui.open(path); }, [&] { ui.listen(); });
#ifdef Q_OS_MACOS
    if (args.contains("--check-live")) {
      QTimer::singleShot(5100, &ui, [&] {
        auto d = ui.current();
        bool stay = d->testAttribute(Qt::WA_MacAlwaysShowToolWindow);
        qInfo() << "live" << ui.live << "signal" << rhythm.active << "beat"
                << rhythm.beat << "visible" << d->isVisible() << "stay" << stay
                << "focus" << app.applicationState();
        app.exit(ui.live && rhythm.active && d->isVisible() && stay &&
                         app.applicationState() != Qt::ApplicationActive
                     ? 0
                     : 9);
      });
    }
#endif
  }
  return app.exec();
}