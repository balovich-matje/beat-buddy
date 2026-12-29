#include "update.h"
#include "language.h"
#include "release.h"
#include <QtNetwork>
#include <QtWidgets>

namespace Updates {
namespace {
#ifdef Q_OS_MACOS
const QString root = "BeatBuddy.app";
const QString executable = "Contents/MacOS/BeatBuddy";
#elif defined(Q_OS_WIN)
const QString root = "BeatBuddy";
const QString executable = "BeatBuddy.exe";
#else
const QString root = "BeatBuddy";
const QString executable = "BeatBuddy";
#endif

QString assetName() {
#ifdef Q_OS_MACOS
#ifdef Q_PROCESSOR_ARM_64
  return "BeatBuddy-macOS-arm64.zip";
#elif defined(Q_PROCESSOR_X86_64)
  return "BeatBuddy-macOS-x64.zip";
#endif
#elif defined(Q_OS_WIN) && defined(Q_PROCESSOR_X86_64)
  return "BeatBuddy-Windows-x64.zip";
#elif defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
  return "BeatBuddy-Linux-x64.tar.gz";
#endif
  return {};
}

QString currentFolder() {
  QDir dir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_MACOS
  if (!dir.cdUp() || !dir.cdUp())
    return {};
#endif
  return dir.canonicalPath();
}

bool isPackage(const QString &path) {
  if (path.isEmpty() || QFileInfo(path).isSymLink() || QDir(path).isRoot())
    return false;
  const QDir folder(path);
  const QFileInfo binary(folder.filePath(executable));
  if (!binary.isFile() || !binary.isExecutable() || binary.isSymLink() ||
      binary.canonicalFilePath() != folder.canonicalPath() + "/" + executable)
    return false;
#ifdef Q_OS_MACOS
  QFile plist(folder.filePath("Contents/Info.plist"));
  return folder.dirName().endsWith(".app") && plist.open(QIODevice::ReadOnly) &&
         plist.read(65536).contains("local.taskbar.dancer");
#else
  QFile marker(folder.filePath(".beatbuddy-portable"));
  return folder.dirName() == root && !QFileInfo(marker).isSymLink() &&
         marker.open(QIODevice::ReadOnly) &&
         marker.read(64).trimmed() == "BeatBuddy-v1";
#endif
}

bool canInstall() {
#if defined(BEATBUDDY_PORTABLE_UPDATE) && defined(BEATBUDDY_NO_ART)
  const QString installed = currentFolder();
  return isPackage(installed) && installed != QDir::homePath() &&
         !QFileInfo::exists(installed + "/Characters") &&
         !QFileInfo::exists(installed + "/Artwork");
#else
  return false;
#endif
}

// The system helper runs outside the installed folder. Wait for the app to
// release all files, move the entire old package to Previous, then promote
// the verified staged package. Keep Previous for manual recovery as well.
// Paths are passed as data and never interpolated into the script text.
bool scheduleSwap(const QString &installed, const QString &stage,
                  const QString &version) {
  QProcess helper;
  helper.setWorkingDirectory(stage);
  const QString pid = QString::number(QCoreApplication::applicationPid());
#ifdef Q_OS_WIN
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("BB_INSTALL", QDir::toNativeSeparators(installed));
  env.insert("BB_STAGE", QDir::toNativeSeparators(stage));
  env.insert("BB_VERSION", version);
  env.insert("BB_PID", pid);
  helper.setProcessEnvironment(env);
  helper.setProgram(QDir::toNativeSeparators(
      qEnvironmentVariable("SystemRoot") +
      "/System32/WindowsPowerShell/v1.0/powershell.exe"));
  helper.setArguments({"-NoProfile", "-NonInteractive", "-WindowStyle",
                       "Hidden", "-Command",
                       R"PS(
$ErrorActionPreference = 'Stop'
$app = $env:BB_INSTALL
$old = Join-Path $env:BB_STAGE 'Previous'
$new = Join-Path $env:BB_STAGE 'BeatBuddy'
$exe = Join-Path $app 'BeatBuddy.exe'
$parent = Get-Process -Id ([int]$env:BB_PID) -ErrorAction SilentlyContinue
if ($parent -and !$parent.WaitForExit(30000)) { exit 1 }
try {
  [IO.Directory]::Move($app, $old)
  [IO.Directory]::Move($new, $app)
  $probe = Start-Process -FilePath $exe -ArgumentList '--verify-update',$env:BB_VERSION -WorkingDirectory $app -PassThru
  if (!$probe.WaitForExit(15000)) { $probe.Kill(); $probe.WaitForExit(); throw 'Timeout' }
  if ($probe.ExitCode -ne 0) { throw 'Invalid package' }
  Start-Process -FilePath $exe -WorkingDirectory $app
} catch {
  if ([IO.Directory]::Exists($old)) {
    if ([IO.Directory]::Exists($app)) { [IO.Directory]::Move($app, $new) }
    [IO.Directory]::Move($old, $app)
  }
  Start-Process -FilePath $exe -ArgumentList '--update-failed' -WorkingDirectory $app
}
)PS"});
#else
  helper.setProgram("/bin/sh");
  helper.setArguments({"-c", R"SH(
app=$1
new=$2
old=$3
exe=$4
tries=0
while kill -0 "$5" 2>/dev/null; do
  tries=$((tries+1))
  [ "$tries" -lt 300 ] || exit 1
  sleep 0.1
done
if /bin/mv "$app" "$old"; then
  if /bin/mv "$new" "$app"; then
    if "$app/$exe" --verify-update "$6"; then
      cd "$app" && exec "$app/$exe"
    fi
    /bin/mv "$app" "$new" || exit 1
  fi
  /bin/mv "$old" "$app" || exit 1
fi
cd "$app" && exec "$app/$exe" --update-failed
)SH",
                       "BeatBuddy", installed, stage + "/" + root,
                       stage + "/Previous", executable, pid, version});
#endif
  return helper.startDetached();
}

class Job final : public QObject {
  QWidget *owner;
  QProgressDialog *progress = nullptr;
  std::function<void(QString)> available;
  QNetworkAccessManager net;
  Release::Package package;
  std::unique_ptr<QTemporaryDir> stage;
  QFile archive;
  QCryptographicHash hash{QCryptographicHash::Sha256};
  QByteArray metadata;
  bool done = false;

  void finish(const QString &message = {}, bool error = true) {
    if (done)
      return;
    done = true;
    if (progress) {
      progress->hide();
      progress->deleteLater();
    }
    if (progress && !message.isEmpty()) {
      if (error)
        QMessageBox::warning(owner, "BeatBuddy", message);
      else
        QMessageBox::information(owner, "BeatBuddy", message);
    }
    deleteLater();
  }

  void fetch(const QUrl &url, bool binary) {
    QNetworkRequest request(url);
    request.setTransferTimeout(30000);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "BeatBuddy/" BEATBUDDY_VERSION);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::UserVerifiedRedirectPolicy);
    request.setMaximumRedirectsAllowed(5);
    auto *reply = net.get(request);
    reply->setReadBufferSize(1024 * 1024);
    connect(reply, &QNetworkReply::redirected, this,
            [reply, binary](const QUrl &next) {
              if (binary && Release::trustedRedirect(next))
                reply->redirectAllowed();
              else
                reply->abort();
            });
    auto drain = [this, reply, binary] {
      if (done || !reply->isOpen())
        return;
      const auto chunk = reply->readAll();
      if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() !=
          200)
        return;
      if (!binary) {
        metadata.append(chunk);
        if (metadata.size() > 1024 * 1024)
          reply->abort();
      } else if (archive.pos() + chunk.size() > package.size ||
                 archive.write(chunk) != chunk.size()) {
        reply->abort();
      } else {
        hash.addData(chunk);
        progress->setValue(int(archive.pos() * 100 / package.size));
      }
    };
    connect(reply, &QNetworkReply::readyRead, this, drain);
    connect(
        reply, &QNetworkReply::finished, this, [this, reply, drain, binary] {
          reply->deleteLater();
          drain();
          if (done)
            return;
          if (reply->error() != QNetworkReply::NoError ||
              reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                      .toInt() != 200) {
            finish(uiText(
                "Update request failed. Check your connection and try again."));
            return;
          }
          if (!binary) {
            offer();
            return;
          }
          if (!archive.flush() || archive.pos() != package.size ||
              hash.result() != package.digest) {
            finish(uiText(
                "The update failed verification. Nothing was installed."));
            return;
          }
          archive.close();
          unpack();
        });
  }

  void offer() {
    package =
        Release::parse(QJsonDocument::fromJson(metadata).object(), assetName());
    if (package.version.isNull())
      return finish(uiText("No release available"));
    const auto installed = QVersionNumber::fromString(BEATBUDDY_VERSION);
    const auto version = package.version.toString();
    available(Release::installableVersion(package, installed, canInstall()));
    // A background probe only updates the label. Never prompt or download.
    if (!progress) return finish();
    if (package.version <= installed) return finish(uiText("BeatBuddy is up to date."), false);
    if (package.url.isEmpty())
      return finish(
          uiText("No verified package is available for this platform."));
    if (!canInstall())
      return finish(uiText("Version %1 is available. In-app installation "
                           "requires an official portable build.")
                        .arg(version),
                    false);
    progress->hide();
    if (QMessageBox::question(
            owner, "BeatBuddy",
            uiText("Install BeatBuddy %1 and restart now?").arg(version)) !=
        QMessageBox::Yes)
      return finish();
    const auto parent = QFileInfo(currentFolder()).absolutePath();
    stage =
        std::make_unique<QTemporaryDir>(parent + "/.BeatBuddy-update-XXXXXX");
    if (!stage->isValid())
      return finish(uiText(
          "Cannot stage the update. Move BeatBuddy to a writable folder."));
    archive.setFileName(stage->filePath(assetName()));
    if (!archive.open(QIODevice::WriteOnly | QIODevice::NewOnly))
      return finish(uiText(
          "Cannot stage the update. Move BeatBuddy to a writable folder."));
    progress->setLabelText(uiText("Downloading update…"));
    progress->setRange(0, 100);
    progress->show();
    fetch(package.url, true);
  }

  void prepareFailed() {
    finish(uiText("Could not prepare the update. Nothing was installed."));
  }

  void runTool(const QString &program, const QStringList &arguments,
               std::function<void()> next) {
    auto *tool = new QProcess(this);
    tool->setWorkingDirectory(stage->path());
    connect(tool, &QProcess::errorOccurred, this, [this] { prepareFailed(); });
    connect(tool, &QProcess::finished, this,
            [this, tool, next](int code, QProcess::ExitStatus status) {
              tool->deleteLater();
              if (done)
                return;
              if (code || status != QProcess::NormalExit)
                return prepareFailed();
              next();
            });
    tool->start(program, arguments);
    QTimer::singleShot(60000, tool, [tool] {
      if (tool->state() != QProcess::NotRunning)
        tool->kill();
    });
  }

  void unpack() {
    progress->setLabelText(uiText("Preparing update…"));
    progress->setRange(0, 0);
    progress->setCancelButton(nullptr);
    auto unpacked = [this] {
      const auto path = stage->filePath(root);
      if (!isPackage(path) || !archive.remove())
        return prepareFailed();
      auto probe = [this, path] {
        runTool(path + "/" + executable,
                {"--verify-update", package.version.toString()}, [this] {
                  if (!canInstall() ||
                      !scheduleSwap(currentFolder(), stage->path(),
                                    package.version.toString()))
                    return prepareFailed();
                  stage->setAutoRemove(false);
                  finish();
                  qApp->quit();
                });
      };
#ifdef Q_OS_MACOS
      runTool("/usr/bin/codesign", {"--verify", "--deep", "--strict", path},
              probe);
#else
      probe();
#endif
    };
#ifdef Q_OS_MACOS
    runTool("/usr/bin/ditto", {"-x", "-k", archive.fileName(), stage->path()},
            unpacked);
#elif defined(Q_OS_WIN)
    runTool(qEnvironmentVariable("SystemRoot") + "/System32/tar.exe",
            {"-xf", archive.fileName()}, unpacked);
#else
    runTool("/usr/bin/tar", {"-xzf", archive.fileName()}, unpacked);
#endif
  }

public:
  Job(QWidget *window, std::function<void(QString)> notify)
      : QObject(window), owner(window), available(std::move(notify)) {
    fetch(Release::latest, false);
  }
  void interactive() {
    if (done || progress) return;
    progress = new QProgressDialog(uiText("Checking for updates…"),
                                   uiText("Cancel"), 0, 0, owner);
    progress->setWindowTitle("BeatBuddy");
    progress->setAutoClose(false);
    progress->setAutoReset(false);
    progress->setWindowModality(Qt::WindowModal);
    connect(progress, &QProgressDialog::canceled, this, [this] { finish(); });
    progress->show();
  }
};
} // namespace

bool verifyInstalled(const QString &version) {
  return canInstall() && version == BEATBUDDY_VERSION;
}

void check(QWidget *owner, std::function<void(QString)> available, bool silent) {
  // A click during the launch check promotes the same request.
  static QPointer<Job> current;
  if (!current)
    current = new Job(owner, std::move(available));
  if (!silent)
    current->interactive();
}
} // namespace Updates
