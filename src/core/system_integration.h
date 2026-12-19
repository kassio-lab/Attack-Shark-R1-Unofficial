#pragma once

#include <QString>

namespace r1::system {

QString autostartEntryPath();
bool isAutostartEnabled();
bool setAutostartEnabled(bool enabled, const QString &executablePath = QString());

} // namespace r1::system
