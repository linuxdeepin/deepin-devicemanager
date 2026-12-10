// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SYSFSUTILS_H
#define SYSFSUTILS_H

#include <QString>

namespace SysfsUtils {

QString canonicalDevicePath(const QString &path);
bool writeDeviceAttribute(const QString &devicePath, const QString &attribute,
                          const char *value);

} // namespace SysfsUtils

#endif // SYSFSUTILS_H
