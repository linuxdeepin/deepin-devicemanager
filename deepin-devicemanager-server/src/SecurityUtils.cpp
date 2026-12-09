// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file SecurityUtils.cpp
 * @brief 路径安全校验公共函数实现
 */

#include "SecurityUtils.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QString>

#include <unistd.h>
#include <cstdio>

bool isValidModName(const QString &modName)
{
    if (modName.isEmpty())
        return false;
    // 仅允许字母、数字、下划线和连字符，禁止路径穿越字符和空白符
    static const QRegularExpression kValidModName(QLatin1String("^[a-zA-Z0-9_-]+$"));
    return kValidModName.match(modName).hasMatch();
}

bool isValidPackageName(const QString &name)
{
    if (name.isEmpty() || name.size() > 200)
        return false;
    static const QRegularExpression kPackageName(QLatin1String("^[a-z0-9][a-z0-9+.-]*$"));
    return kPackageName.match(name).hasMatch();
}

bool isValidPackageVersion(const QString &version)
{
    if (version.isEmpty() || version.size() > 128)
        return false;
    static const QRegularExpression kPackageVersion(QLatin1String("^[A-Za-z0-9.+~:_-]+$"));
    return kPackageVersion.match(version).hasMatch();
}

bool isSafeSysfsPath(const QString &relativePath)
{
    if (relativePath.isEmpty())
        return false;

    // 必须是以 / 开头的绝对路径（相对 /sys），防止拼出 /sysdevices 之类的路径
    if (!relativePath.startsWith(QLatin1Char('/')))
        return false;

    // 第一层：拒绝包含 ".." 的路径，防止路径穿越
    if (relativePath.contains(QLatin1String("..")))
        return false;

    /*
     * 第二层：对路径中「已存在的最深祖先目录」做 canonical path 校验，
     * 确保真实解析位置在 /sys 之下，防止符号链接穿越到 /sys 外部。
     *
     * 注意：不能要求完整路径本身存在——设备被禁用时会通过
     * /sys/.../remove 从内核移除，对应的 sysfs 目录随之消失，
     * 而「启用」操作正是针对这些不存在的路径恢复设备。
     */
    QString existing = QStringLiteral("/sys") + relativePath;
    while (!QFileInfo::exists(existing)) {
        const QString parent = QFileInfo(existing).dir().absolutePath();
        if (parent == QLatin1String("/") || parent == existing) {
            existing = QStringLiteral("/");
            break;
        }
        existing = parent;
    }

    const QString canonicalPath = QFileInfo(existing).canonicalFilePath();
    if (canonicalPath.isEmpty())
        return false;

    // 确保 canonical path 在 /sys 之内（/sys 本身也是合法祖先）
    if (canonicalPath != QLatin1String("/sys") && !canonicalPath.startsWith(QLatin1String("/sys/")))
        return false;

    return true;
}

bool isRegularFile(const QString &path)
{
    if (path.isEmpty())
        return false;
    const QFileInfo info(path);
    return info.exists() && info.isFile();
}

bool isValidInterfaceName(const QString &name)
{
    if (name.isEmpty() || name.size() > 15)   // IFNAMSIZ - 1
        return false;
    static const QRegularExpression kIfName(QLatin1String("^[A-Za-z0-9_.:-]+$"));
    return kIfName.match(name).hasMatch();
}

bool isSafeOpenedFd(int fd)
{
    if (fd < 0)
        return false;

    char linkPath[64] = {0};
    snprintf(linkPath, sizeof(linkPath), "/proc/self/fd/%d", fd);

    char target[1024] = {0};
    const ssize_t n = ::readlink(linkPath, target, sizeof(target) - 1);
    if (n <= 0)
        return false;
    target[n] = '\0';

    const QString path = QString::fromLocal8Bit(target);
    return path == QLatin1String("/sys") || path.startsWith(QLatin1String("/sys/"));
}
