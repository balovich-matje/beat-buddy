#include "release.h"

int main() {
  const QString name = "BeatBuddy-Windows-x64.zip";
  const QString digest = "sha256:" + QString(64, '0');
  const QString base =
      "https://github.com/balovich-matje/beat-buddy/releases/download/v1.2.3/";
  const QJsonObject asset{{"name", name},
                          {"digest", digest},
                          {"size", 100},
                          {"browser_download_url", base + name},
                          {"state", "uploaded"}};
  QJsonObject data{{"tag_name", "v1.2.3"},
                   {"draft", false},
                   {"prerelease", false},
                   {"assets", QJsonArray{asset}}};
  const auto package = Release::parse(data, name);
  if (package.version != QVersionNumber(1, 2, 3) ||
      package.url != QUrl(base + name) || package.size != 100 ||
      package.digest.size() != 32 ||
      !Release::parse(data, "other").url.isEmpty())
    return 1;
  const QVersionNumber older(1,2,2);
  if (Release::installableVersion(package, older, true) != "1.2.3" ||
      !Release::installableVersion(package, older, false).isEmpty() ||
      !Release::installableVersion(package, package.version, true).isEmpty() ||
      !Release::installableVersion(package, QVersionNumber(2,0,0), true).isEmpty() ||
      !Release::installableVersion(Release::parse(data,"missing"), older, true).isEmpty())
    return 5;
  for (auto key : {"digest", "size", "browser_download_url", "name", "state"}) {
    auto bad = asset;
    bad[key] = key == QByteArray("size") ? QJsonValue(Release::maxArchive + 1)
                                         : QJsonValue("invalid");
    auto altered = data;
    altered["assets"] = QJsonArray{bad};
    if (!Release::parse(altered, name).url.isEmpty())
      return 2;
  }
  for (auto key : {"draft", "prerelease"}) {
    auto bad = data;
    bad[key] = true;
    if (!Release::parse(bad, name).version.isNull())
      return 3;
  }
  data["tag_name"] = "v1.2.3-rc";
  if (!Release::parse(data, name).version.isNull() ||
      !Release::trustedRedirect(
          QUrl("https://release-assets.githubusercontent.com/asset")) ||
      Release::trustedRedirect(
          QUrl("http://release-assets.githubusercontent.com/asset")) ||
      Release::trustedRedirect(QUrl(
          "https://release-assets.githubusercontent.com.example.org/asset")))
    return 4;
  return 0;
}
