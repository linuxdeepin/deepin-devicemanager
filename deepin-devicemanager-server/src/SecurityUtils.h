// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

/**
 * @file SecurityUtils.h
 * @brief 路径安全校验公共函数库
 *
 * 提供统一的路径穿越防护校验函数，供所有模块使用。
 * 所有涉及用户输入构造文件路径的操作都应使用这些函数进行校验。
 */

#ifndef SECURITYUTILS_H
#define SECURITYUTILS_H

#include <QString>

/**
 * @brief 校验模块名是否合法（仅允许字母、数字、下划线和连字符）
 *
 * Linux 内核模块名本身只允许字母、数字、下划线和连字符。
 * 此函数用于防止通过构造恶意模块名进行路径穿越攻击。
 *
 * @param modName 模块名称
 * @return true:合法 false:非法
 */
bool isValidModName(const QString &modName);

/**
 * @brief 校验 Debian 包名是否合法
 *
 * 包名只允许小写字母、数字以及 + . -，且必须以字母或数字开头。
 * 用于拒绝来自 D-Bus 或远端响应的异常包名，避免被当作命令选项。
 */
bool isValidPackageName(const QString &name);

/**
 * @brief 校验 Debian 包版本号是否合法
 *
 * 允许字母、数字以及 . + ~ : _ -，长度受限。
 */
bool isValidPackageVersion(const QString &version);

/**
 * @brief 校验 sysfs 路径是否安全，防止路径穿越攻击
 *
 * sysfs 虚拟文件系统中的路径通常以 /sys 开头。
 * 此函数用于防止通过构造恶意路径访问 /sys 外部的系统文件。
 *
 * @param relativePath 相对于 /sys 的设备路径（不应包含 .. 或绝对路径成分）
 * @return true:安全 false:不安全
 */
bool isSafeSysfsPath(const QString &relativePath);

/**
 * @brief 校验待解析的文件是否为普通文件
 *
 * 拒绝目录、FIFO、设备节点等，避免 root 进程在解析不可信输入时被阻塞。
 * 符号链接会跟随到目标判断。
 */
bool isRegularFile(const QString &path);

/**
 * @brief 校验网卡逻辑名称是否合法
 *
 * 名称必须非空、长度小于 IFNAMSIZ，且只包含字母、数字和 _ . : -
 * 用于避免把超长名称 strcpy 进 16 字节的 ifreq.ifr_name。
 */
bool isValidInterfaceName(const QString &name);

/**
 * @brief 校验已打开文件描述符的真实路径是否在 /sys 之下
 *
 * 通过 readlink(/proc/self/fd/<fd>) 读取内核解析后的实际路径，
 * 用于消除“先校验字符串、后按字符串打开”的检查/使用时间窗口。
 */
bool isSafeOpenedFd(int fd);

#endif // SECURITYUTILS_H
