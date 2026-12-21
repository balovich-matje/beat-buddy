#pragma once
#include <QtWidgets>
#include <functional>

class Hotkeys : public QObject, public QAbstractNativeEventFilter {
  struct Platform;
  Platform *platform = nullptr;
  QWidget *owner = nullptr;
  QList<QKeySequence> keys;
  QStringList conflicts;
  std::function<void(int)> trigger;
  bool bind(int action, QKeyCombination combination);
  void clear();
  void apply(const QList<QKeySequence> &bindings);
  bool nativeEventFilter(const QByteArray &, void *, qintptr *) override;

public:
  ~Hotkeys() override;
  void start(QWidget *window, QSettings &settings,
             std::function<void(int)> handler);
  void edit(QWidget *parent, QSettings &settings);
};
