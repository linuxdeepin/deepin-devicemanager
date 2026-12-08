// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file securityutils.h
 * @brief 设备控制服务使用的输入安全校验函数（header-only）
 *
 * 这些函数只做纯字符串/文件元数据判断，不包含任何业务副作用，供
 * D-Bus 入参、数据库持久化路径、驱动包名等不可信输入在构造文件路径
 * 或外部命令参数前统一校验，避免路径穿越、参数注入以及 root 进程被
 * 特殊文件阻塞。
 */

#ifndef SECURITYUTILS_H
#define SECURITYUTILS_H

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

/**
 * @brief 校验 sysfs 相对路径（不含 /sys 前缀）是否可以安全拼接
 *
 * 允许的路径必须位于 /sys 的设备子树（devices/class/bus）下，禁止空路径、
 * 控制字符和 ".." 穿越；路径存在时还要求其 canonical 真实路径仍位于 /sys，
 * 防止通过符号链接逃出 sysfs。
 *
 * @param path 相对 /sys 的设备路径，例如 "/devices/pci0000:00/..."
 * @return true:安全 false:不安全
 */
inline bool isSafeSysfsPath(const QString &path)
{
    if (path.isEmpty() || path.size() > 4096)
        return false;
    if (!path.startsWith(QLatin1Char('/')))
        return false;
    if (path.contains(QLatin1String("..")))
        return false;

    for (const QChar ch : path) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            return false;
    }

    const QString cleanedPath = QDir::cleanPath(QStringLiteral("/sys") + path);
    static const QStringList allowedRoots = {
        QStringLiteral("/sys/devices/"),
        QStringLiteral("/sys/class/"),
        QStringLiteral("/sys/bus/")
    };
    bool underAllowedRoot = false;
    for (const QString &root : allowedRoots) {
        if (cleanedPath.startsWith(root)) {
            underAllowedRoot = true;
            break;
        }
    }
    if (!underAllowedRoot)
        return false;

    // 路径存在时进一步确认符号链接解析结果仍在 /sys 内
    const QFileInfo info(QStringLiteral("/sys") + path);
    if (info.exists()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !canonical.startsWith(QStringLiteral("/sys/")))
            return false;
    }
    return true;
}

/**
 * @brief 校验内核模块名是否合法
 *
 * 内核模块名允许字母、数字、下划线、连字符和点号，长度受限，但不允许
 * 路径分隔符，且不能是 "." 或 ".."（模块名会作为单个路径片段使用）。
 * 使用 \A...\z 绝对锚点，避免 $ 匹配结尾换行导致 "foo\n" 通过校验。
 *
 * @param modName 模块名称（不带 .ko 后缀）
 * @return true:合法 false:非法
 */
inline bool isValidModName(const QString &modName)
{
    if (modName == QLatin1String(".") || modName == QLatin1String(".."))
        return false;
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9_.-]{1,128}\\z"));
    return pattern.match(modName).hasMatch();
}

/**
 * @brief 校验 Debian 包名是否合法
 *
 * 首字符必须是字母或数字，其余只允许字母、数字以及 + . : -。
 * 该规则从结构上拒绝以 '-' 开头的名称，避免被 dpkg/apt 当作命令选项。
 *
 * @param name 包名
 * @return true:合法 false:非法
 */
inline bool isValidPackageName(const QString &name)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9+.:-]{0,127}\\z"));
    return pattern.match(name).hasMatch();
}

/**
 * @brief 校验 Debian 包版本号是否合法
 *
 * @param version 版本号
 * @return true:合法 false:非法
 */
inline bool isValidPackageVersion(const QString &version)
{
    if (version.isEmpty() || version.size() > 128)
        return false;
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9.+~:_-]+\\z"));
    return pattern.match(version).hasMatch();
}

/**
 * @brief 校验路径是否为普通文件
 *
 * 拒绝目录、FIFO、设备节点、套接字等，避免 root 守护进程在解析不可信
 * 输入时被阻塞或做出意外行为。符号链接按其指向的目标判断。
 *
 * 注意：本函数与调用方随后的 open() 之间存在理论上的 TOCTOU 窗口。对 sysfs
 * 路径不可写，installDriver 场景也需要本地攻击者配合，残余风险可接受；
 * 如需彻底消除，应改为在调用方 open() 后基于 fd 做 fstat 校验。
 *
 * @param path 文件路径
 * @return true:是普通文件 false:不是普通文件
 */
inline bool isRegularFile(const QString &path)
{
    if (path.isEmpty())
        return false;
    const QFileInfo info(path);
    return info.exists() && info.isFile();
}

#endif // SECURITYUTILS_H
