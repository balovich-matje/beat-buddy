#pragma once
#include <QtCore>

namespace Release {
inline const QUrl latest(
    "https://api.github.com/repos/balovich-matje/beat-buddy/releases/latest");
inline constexpr qint64 maxArchive = 256 * 1024 * 1024;

struct Package {
  QVersionNumber version;
  QUrl url;
  qint64 size = 0;
  QByteArray digest;
};

// Match only stable, canonical releases and exact assets of our own repository.
// Never derive a local filename or shell arguments from release metadata.
inline Package parse(const QJsonObject &data, const QString &assetName) {
  const QString tag = data.value("tag_name").toString();
  static const QRegularExpression stable(
      R"(\Av?([0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6})\z)");
  static const QRegularExpression sha(R"(\Asha256:([0-9a-f]{64})\z)");
  const auto match = stable.match(tag);
  if (!match.hasMatch() || data.value("draft").toBool(true) ||
      data.value("prerelease").toBool(true))
    return {};
  Package result;
  result.version = QVersionNumber::fromString(match.captured(1));
  const auto expected =
      "https://github.com/balovich-matje/beat-buddy/releases/download/" + tag +
      "/" + assetName;
  for (const auto &item : data.value("assets").toArray()) {
    const auto asset = item.toObject();
    if (asset.value("name").toString() != assetName ||
        asset.value("browser_download_url").toString() != expected ||
        asset.value("state").toString() != "uploaded")
      continue;
    const auto digest = sha.match(asset.value("digest").toString());
    const qint64 size = asset.value("size").toInteger();
    if (digest.hasMatch() && size > 0 && size <= maxArchive) {
      result.url = QUrl(expected);
      result.size = size;
      result.digest = QByteArray::fromHex(digest.captured(1).toLatin1());
      break;
    }
  }
  return result;
}

inline QString installableVersion(const Package &package,
                                  const QVersionNumber &installed, bool portable) {
  if (!portable || package.url.isEmpty() || package.version <= installed)
    return {};
  return package.version.toString();
}

inline bool trustedRedirect(const QUrl &url) {
  return url.scheme() == "https" && url.port(443) == 443 &&
         url.userInfo().isEmpty() &&
         (url.host() == "release-assets.githubusercontent.com" ||
          url.host() == "objects.githubusercontent.com");
}
} // namespace Release
