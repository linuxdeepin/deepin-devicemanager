// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "SysfsUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace SysfsUtils {

QString canonicalDevicePath(const QString &path)
{
    static const QRegularExpression validPath(
        QStringLiteral("\\A/(?:devices|class|bus)/[^\\x00-\\x1f\\x7f]+\\z"));
    if (path.size() > 4096 || path.contains(QStringLiteral(".."))
            || !validPath.match(path).hasMatch()) {
        return QString();
    }

    const QString cleaned = QDir::cleanPath(QStringLiteral("/sys") + path);
    if (!cleaned.startsWith(QStringLiteral("/sys/devices/"))
            && !cleaned.startsWith(QStringLiteral("/sys/class/"))
            && !cleaned.startsWith(QStringLiteral("/sys/bus/"))) {
        return QString();
    }

    const QString canonical = QFileInfo(QStringLiteral("/sys") + path).canonicalFilePath();
    if (!canonical.startsWith(QStringLiteral("/sys/devices/"))
            && !canonical.startsWith(QStringLiteral("/sys/class/"))
            && !canonical.startsWith(QStringLiteral("/sys/bus/"))) {
        return QString();
    }
    return canonical;
}

bool writeDeviceAttribute(const QString &devicePath, const QString &attribute,
                          const char *value)
{
    const QString canonical = canonicalDevicePath(devicePath);
    if (canonical.isEmpty() || attribute.isEmpty() || attribute.contains(QLatin1Char('/'))
            || attribute == QLatin1String(".") || attribute == QLatin1String("..") || !value) {
        return false;
    }

    const QString filePath = canonical + QLatin1Char('/') + attribute;
    const int fd = ::open(filePath.toLocal8Bit().constData(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return false;

    struct stat fileStat;
    if (::fstat(fd, &fileStat) != 0 || !S_ISREG(fileStat.st_mode)) {
        ::close(fd);
        return false;
    }

    const size_t size = strlen(value);
    const ssize_t written = ::write(fd, value, size);
    ::close(fd);
    return written == static_cast<ssize_t>(size);
}

} // namespace SysfsUtils
