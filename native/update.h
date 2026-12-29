#pragma once
#include <QString>
class QWidget;
namespace Updates {
void check(QWidget *owner);
bool verifyInstalled(const QString &version);
} // namespace Updates
