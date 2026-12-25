#include "language.h"
#include "hotkeys.h"
#ifdef Q_OS_MACOS
#include <Carbon/Carbon.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#elif defined(BUDDY_X11)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#undef None
#endif

static const QStringList labels = {"Pause / Resume", "Hide / Show",
                                   "Open settings", "Quit"};
static QList<QKeySequence> defaults() {
#ifdef Q_OS_MACOS
  // Qt maps Ctrl to Command and Meta to the physical Control key on macOS.
  return {QKeySequence("Meta+Alt+Ctrl+P"), QKeySequence("Meta+Alt+Ctrl+H"),
          QKeySequence("Meta+Alt+Ctrl+S"), QKeySequence("Meta+Alt+Ctrl+X")};
#else
  return {QKeySequence("Ctrl+Alt+P"), QKeySequence("Ctrl+Alt+H"),
          QKeySequence("Ctrl+Alt+S"), QKeySequence("Ctrl+Alt+Shift+Q")};
#endif
}

struct Hotkeys::Platform {
  bool global = false;
  QList<QShortcut *> local;
#ifdef Q_OS_MACOS
  EventHandlerRef handler = nullptr;
  QList<EventHotKeyRef> refs;
#elif defined(Q_OS_WIN)
  QList<int> ids;
#elif defined(BUDDY_X11)
  Display *display = nullptr;
  QSocketNotifier *notifier = nullptr;
  QHash<unsigned, int> actions;
#endif
};

#ifdef Q_OS_MACOS
static int macKey(int key) {
  // Resolve the requested letter using the current keyboard layout.
  auto input = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
  if (!input)
    return -1;
  auto data = static_cast<CFDataRef>(
      TISGetInputSourceProperty(input, kTISPropertyUnicodeKeyLayoutData));
  int code = -1;
  if (data) {
    auto layout =
        reinterpret_cast<const UCKeyboardLayout *>(CFDataGetBytePtr(data));
    for (int i = 0; i < 128; ++i) {
      UInt32 dead = 0;
      UniChar chars[4];
      UniCharCount count = 0;
      if (UCKeyTranslate(layout, i, kUCKeyActionDisplay, 0, LMGetKbdType(),
                         kUCKeyTranslateNoDeadKeysMask, &dead, 4, &count,
                         chars) == noErr &&
          count == 1 && QChar(chars[0]).toUpper().unicode() == key) {
        code = i;
        break;
      }
    }
  }
  CFRelease(input);
  return code;
}
#elif defined(BUDDY_X11)
static bool grabFailed;
static int grabError(Display *, XErrorEvent *) {
  grabFailed = true;
  return 0;
}
#endif

void Hotkeys::start(QWidget *window, QSettings &settings,
                    std::function<void(int)> handler) {
  owner = window;
  trigger = std::move(handler);
  platform = new Platform;
#ifdef Q_OS_MACOS
  EventTypeSpec type{kEventClassKeyboard, kEventHotKeyPressed};
  platform->global =
      InstallApplicationEventHandler(
          [](EventHandlerCallRef, EventRef event, void *context) -> OSStatus {
            EventHotKeyID hot;
            if (GetEventParameter(event, kEventParamDirectObject,
                                  typeEventHotKeyID, nullptr, sizeof(hot),
                                  nullptr, &hot) != noErr ||
                hot.signature != 0x42425459 || hot.id >= 4)
              return eventNotHandledErr;
            auto *self = static_cast<Hotkeys *>(context);
            QTimer::singleShot(0, self, [self, hot] { self->trigger(hot.id); });
            return noErr;
          },
          1, &type, this, &platform->handler) == noErr;
#elif defined(Q_OS_WIN)
  platform->global = true;
  qApp->installNativeEventFilter(this);
#elif defined(BUDDY_X11)
  if (QGuiApplication::platformName() == "xcb" &&
      (platform->display = XOpenDisplay(nullptr))) {
    platform->global = true;
    Display *display = platform->display;
    platform->notifier = new QSocketNotifier(ConnectionNumber(display),
                                             QSocketNotifier::Read, this);
    connect(platform->notifier, &QSocketNotifier::activated, this,
            [this, display] {
              while (XPending(display)) {
                XEvent e;
                XNextEvent(display, &e);
                if (e.type == KeyPress) {
                  auto id = e.xkey.keycode |
                            ((e.xkey.state &
                              (ShiftMask | ControlMask | Mod1Mask | Mod4Mask))
                             << 8);
                  if (platform->actions.contains(id))
                    trigger(platform->actions.value(id));
                }
              }
            });
  }
#endif
  auto bindings = defaults();
  for (int i = 0; i < bindings.size(); ++i) {
    QString path = QString("hotkeys/%1").arg(i);
    if (settings.contains(path))
      bindings[i] = QKeySequence::fromString(settings.value(path).toString());
  }
  apply(bindings);
}

bool Hotkeys::nativeEventFilter(const QByteArray &, void *message, qintptr *) {
#ifdef Q_OS_WIN
  auto *msg = static_cast<MSG *>(message);
  if (msg->message == WM_HOTKEY && platform->ids.contains(int(msg->wParam))) {
    QTimer::singleShot(0, this, [this, action = int(msg->wParam) - 0x4210] {
      trigger(action);
    });
    return true;
  }
#else
  Q_UNUSED(message);
#endif
  return false;
}

bool Hotkeys::bind(int action, QKeyCombination combo) {
  if (!platform->global) {
    auto *shortcut = new QShortcut(QKeySequence(combo), owner);
    shortcut->setContext(Qt::ApplicationShortcut);
    connect(shortcut, &QShortcut::activated, this,
            [this, action] { trigger(action); });
    platform->local << shortcut;
    return true;
  }
  auto m = combo.keyboardModifiers();
  int key = combo.key();
#ifdef Q_OS_MACOS
  unsigned mods = (m & Qt::ControlModifier ? cmdKey : 0) |
                  (m & Qt::MetaModifier ? controlKey : 0) |
                  (m & Qt::AltModifier ? optionKey : 0) |
                  (m & Qt::ShiftModifier ? shiftKey : 0);
  int code = macKey(key);
  EventHotKeyRef ref = nullptr;
  if (code < 0 ||
      RegisterEventHotKey(code, mods, {0x42425459, unsigned(action)},
                          GetApplicationEventTarget(), 0, &ref) != noErr)
    return false;
  platform->refs << ref;
  return true;
#elif defined(Q_OS_WIN)
  unsigned mods = MOD_NOREPEAT | (m & Qt::ControlModifier ? MOD_CONTROL : 0) |
                  (m & Qt::MetaModifier ? MOD_WIN : 0) |
                  (m & Qt::AltModifier ? MOD_ALT : 0) |
                  (m & Qt::ShiftModifier ? MOD_SHIFT : 0);
  if (!RegisterHotKey(nullptr, 0x4210 + action, mods, key))
    return false;
  platform->ids << (0x4210 + action);
  return true;
#elif defined(BUDDY_X11)
  unsigned mods = (m & Qt::ControlModifier ? ControlMask : 0) |
                  (m & Qt::MetaModifier ? Mod4Mask : 0) |
                  (m & Qt::AltModifier ? Mod1Mask : 0) |
                  (m & Qt::ShiftModifier ? ShiftMask : 0);
  auto *d = platform->display;
  int code = XKeysymToKeycode(d, key);
  if (!code)
    return false;
  grabFailed = false;
  auto old = XSetErrorHandler(grabError);
  for (int extra : {0, LockMask, Mod2Mask, LockMask | Mod2Mask})
    XGrabKey(d, code, mods | extra, DefaultRootWindow(d), False, GrabModeAsync,
             GrabModeAsync);
  XSync(d, False);
  XSetErrorHandler(old);
  if (grabFailed) {
    for (int extra : {0, LockMask, Mod2Mask, LockMask | Mod2Mask})
      XUngrabKey(d, code, mods | extra, DefaultRootWindow(d));
    XFlush(d);
    return false;
  }
  platform->actions.insert(code | (mods << 8), action);
  return true;
#else
  return false;
#endif
}

void Hotkeys::clear() {
  qDeleteAll(platform->local);
  platform->local.clear();
#ifdef Q_OS_MACOS
  for (auto ref : platform->refs)
    UnregisterEventHotKey(ref);
  platform->refs.clear();
#elif defined(Q_OS_WIN)
  for (int id : platform->ids)
    UnregisterHotKey(nullptr, id);
  platform->ids.clear();
#elif defined(BUDDY_X11)
  if (auto *d = platform->display) {
    XUngrabKey(d, AnyKey, AnyModifier, DefaultRootWindow(d));
    XFlush(d);
    platform->actions.clear();
  }
#endif
}

Hotkeys::~Hotkeys() {
  if (!platform)
    return;
  clear();
#ifdef Q_OS_MACOS
  if (platform->handler)
    RemoveEventHandler(platform->handler);
#elif defined(Q_OS_WIN)
  qApp->removeNativeEventFilter(this);
#elif defined(BUDDY_X11)
  delete platform->notifier;
  if (platform->display)
    XCloseDisplay(platform->display);
#endif
  delete platform;
}

void Hotkeys::apply(const QList<QKeySequence> &bindings) {
  clear();
  conflicts.clear();
  keys = bindings;
  for (int i = 0; i < keys.size(); ++i)
    if (!keys[i].isEmpty() && !bind(i, keys[i][0]))
      conflicts << labels[i];
}

void Hotkeys::edit(QWidget *parent, QSettings &settings) {
  if (!platform)
    return;
  QDialog dialog(parent);
  dialog.setWindowTitle(uiText("Hotkeys"));
  auto *form = new QFormLayout(&dialog);
  form->addRow(new QLabel(
      platform->global ? uiText("Shortcuts work even when another app is active.")
                       : uiText("Shortcuts work while BeatBuddy is active.")));
  form->addRow(new QLabel(
      uiText("Use a modifier with A–Z or 0–9. Clear a field to disable it.")));
  QList<QKeySequenceEdit *> fields;
  for (int i = 0; i < keys.size(); ++i) {
    auto *field = new QKeySequenceEdit(keys[i]);
    field->setMaximumSequenceLength(1);
    field->setClearButtonEnabled(true);
    form->addRow(uiText(labels[i]), field);
    fields << field;
  }
  auto translatedConflicts = [&] {
    QStringList result;
    for (auto &name : conflicts)
      result << uiText(name);
    return result.join(", ");
  };
  auto *error = new QLabel;
  error->setWordWrap(true);
  if (!conflicts.isEmpty())
    error->setText(uiText("Unavailable shortcuts for ") + translatedConflicts());
  form->addRow(error);
  auto *buttons =
      new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel |
                           QDialogButtonBox::RestoreDefaults);
  if (russianUi) {
    buttons->button(QDialogButtonBox::Save)->setText("Сохранить");
    buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");
    buttons->button(QDialogButtonBox::RestoreDefaults)->setText("По умолчанию");
  }
  form->addRow(buttons);
  connect(buttons->button(QDialogButtonBox::RestoreDefaults),
          &QPushButton::clicked, &dialog, [&] {
            auto values = defaults();
            for (int i = 0; i < fields.size(); ++i)
              fields[i]->setKeySequence(values[i]);
          });
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
    QList<QKeySequence> next;
    for (auto *field : fields) {
      auto seq = field->keySequence();
      if (!seq.isEmpty()) {
        int k = seq[0].key();
        if (!((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) ||
            !(seq[0].keyboardModifiers() &
              (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
          error->setText(uiText("Choose a letter or number with Ctrl, Alt/Option, Command or Super."));
          return;
        }
        if (next.contains(seq)) {
          error->setText(uiText("Each action needs a different shortcut."));
          return;
        }
      }
      next << seq;
    }
    apply(next);
    if (!conflicts.isEmpty()) {
      error->setText(uiText("Already in use or unavailable for ") +
                     translatedConflicts());
      clear();
      return;
    }
    for (int i = 0; i < keys.size(); ++i)
      settings.setValue(QString("hotkeys/%1").arg(i), keys[i].toString());
    dialog.accept();
  });
  auto saved = keys;
  clear();
  if (!dialog.exec())
    apply(saved);
}
