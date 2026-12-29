#pragma once
#include <QString>
#include <functional>
class QWidget;
namespace Updates {
void check(QWidget *owner, std::function<void(QString)> available, bool silent = false);
bool verifyInstalled(const QString &version);
} // namespace Updates
