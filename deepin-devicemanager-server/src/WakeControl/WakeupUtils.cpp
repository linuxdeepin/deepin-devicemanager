// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "WakeupUtils.h"
#include "EnableSqlManager.h"

#include <QStringList>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QDebug>
#include <QCryptographicHash>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>

#define LEAST_NUM 10

namespace {

// 网卡逻辑名必须小于 IFNAMSIZ，且只允许字母、数字和 _ . : -
bool isValidInterfaceName(const QString &name)
{
    if (name.isEmpty() || name.size() >= IFNAMSIZ)
        return false;
    for (const QChar ch : name) {
        if (!ch.isLetterOrNumber() && ch != QLatin1Char('_') && ch != QLatin1Char('.')
                && ch != QLatin1Char(':') && ch != QLatin1Char('-')) {
            return false;
        }
    }
    return true;
}

void setInterfaceName(struct ifreq &ifr, const QString &name)
{
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, name.toLatin1().constData(), IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';
}

} // namespace

WakeupUtils::WakeupUtils()
{

}

void WakeupUtils::updateWakeupDeviceInfo(const QString &info)
{
    QStringList items = info.split("\n\n");
    foreach (const QString &item, items) {
        QMap<QString, QString> mapItem;
        if (!getMapInfo(item, mapItem))
            continue;

        QString uniqueID;
        if (mapItem.contains("Unique ID"))
            uniqueID = mapItem["Unique ID"];
        if (mapItem.contains("Vendor") && mapItem.contains("Device") && (mapItem.contains("SysFS ID") || mapItem.contains("SysFS Device Link"))
                && mapItem["Vendor"].contains("0x") && mapItem["Device"].contains("0x")) {
            QStringList vendorlist = mapItem["Vendor"].split(" ");
            QStringList devicelist = mapItem["Device"].split(" ");
            if (vendorlist.size() > 1 && devicelist.size() > 1  && ((mapItem.contains("SysFS ID") && !mapItem["SysFS ID"].isEmpty())
                                                                    || (mapItem.contains("SysFS Device Link") && !mapItem["SysFS Device Link"].isEmpty()))) {
                QString valueStr = vendorlist[1].trimmed() + devicelist[1].remove("0x", Qt::CaseSensitive).trimmed();
                QCryptographicHash Hash(QCryptographicHash::Md5);
                QByteArray buf;
                buf.append(valueStr);
                if (mapItem.contains("SysFS Device Link") && !mapItem["SysFS Device Link"].isEmpty()) {
                    buf.append(mapItem["SysFS Device Link"].trimmed());
                } else {
                    buf.append(mapItem["SysFS ID"].trimmed());
                }
                Hash.addData(buf);
                uniqueID = QString::fromStdString(Hash.result().toBase64().toStdString());
            }
        }

        // Unique ID
        if (uniqueID.isEmpty())
            continue;

        // 查找数据库，判断是否存在相同 Unique ID
        if (!EnableSqlManager::getInstance()->isWakeupUniqueIdExisted(uniqueID))
            continue;

        // 判断数据库里面的记录状态更新信息
        QString wp;
        if (wakeupPath(mapItem["SysFS ID"].isEmpty() ? getPS2Syspath(mapItem["Device Files"]) : mapItem["SysFS ID"], wp)) {
            bool wakeup = EnableSqlManager::getInstance()->isWakeup(uniqueID);
            writeWakeupFile(wp, wakeup);
        }
    }
}

bool WakeupUtils::wakeupPath(const QString &syspath, QString &wakeuppath)
{
    // syspath 来自 D-Bus，拒绝 .. 穿越
    if (syspath.contains(QLatin1String(".."))) {
        qWarning() << "Invalid syspath contains '..':" << syspath;
        return false;
    }

    int index = syspath.lastIndexOf('/');
    if (index < 1) {
        return false;
    }

    const QString candidate = QString("/sys") + syspath.left(index) + QString("/power/wakeup");
    const QString canonical = QFileInfo(candidate).canonicalFilePath();
    // 符号链接解析后必须仍位于 /sys 且节点存在
    if (canonical.isEmpty() || !canonical.startsWith(QStringLiteral("/sys/"))) {
        qWarning() << "Wakeup path escapes /sys:" << candidate;
        return false;
    }

    wakeuppath = canonical;
    return true;
}

bool WakeupUtils::writeWakeupFile(const QString &path, bool wakeup)
{
    // O_NOFOLLOW + fstat：只允许打开 /sys 下的普通文件，防止符号链接逃逸
    int fd = ::open(path.toUtf8().constData(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        qWarning() << "open wakeup file failed:" << path;
        return false;
    }

    struct stat st;
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        qWarning() << "wakeup file is not a regular file:" << path;
        ::close(fd);
        return false;
    }

    const char *value = wakeup ? "enabled" : "disabled";
    const ssize_t size = ::write(fd, value, strlen(value));
    ::close(fd);

    if (size < 1)
        return false;
    return true;
}

WakeupUtils::EthStatus WakeupUtils::wakeOnLanIsOpen(const QString &logicalName)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return ES_SOCKET_FAILED;
    }

    struct ifreq ifr;
    struct ethtool_wolinfo wolinfo;
    if (!isValidInterfaceName(logicalName))
        return ES_IOCTL_ERROR;
    setInterfaceName(ifr, logicalName);
    wolinfo.cmd = ETHTOOL_GWOL;
    ifr.ifr_data = reinterpret_cast<char *>(&wolinfo);
    if (0 != ioctl(fd, SIOCETHTOOL, &ifr)) {
        return ES_IOCTL_ERROR;
    }

    if (47 != wolinfo.supported) {
        return ES_NOT_SUPPORT_WAKE_ON;
    }

    if (0 == wolinfo.wolopts) {
        return ES_WAKE_ON_CLOSE;
    } else if (32 == wolinfo.wolopts) {
        return ES_WAKE_ON_OPEN;
    } else {
        return ES_WAKE_ON_UNKNOW;
    }
}

bool WakeupUtils::setWakeOnLan(const QString &logicalName, bool open)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return false;

    struct ifreq ifr;
    struct ethtool_wolinfo wolinfo;
    if (!isValidInterfaceName(logicalName))
        return false;
    setInterfaceName(ifr, logicalName);
    wolinfo.cmd = ETHTOOL_SWOL;
    if (open)
        wolinfo.wolopts = 0 | WAKE_MAGIC;
    else
        wolinfo.wolopts = 0;
    ifr.ifr_data = reinterpret_cast<char *>(&wolinfo);

    if (0 == ioctl(fd, SIOCETHTOOL, &ifr))
        return true;
    return false;
}

bool WakeupUtils::getMapInfo(const QString &item, QMap<QString, QString> &mapInfo)
{
    QStringList lines = item.split("\n");
    // 行数太少则为无用信息
    if (lines.size() <= LEAST_NUM) {
        return false;
    }

    foreach (const QString &line, lines) {
        QStringList words = line.split(": ");
        if (words.size() != 2)
            continue;
        mapInfo.insert(words[0].trimmed(), words[1].replace("\"", "").trimmed());
    }

    if (mapInfo["Hardware Class"] != "keyboard" && mapInfo["Hardware Class"] != "mouse")
        return false;

    return true;
}

QString WakeupUtils::getPS2Syspath(const QString &dfs)
{
    // 获取 dfs 中的 event
    QRegExp regdfs = QRegExp(".*(event[0-9]{1,2}).*");
    if (!regdfs.exactMatch(dfs)) {
        return "";
    }
    QString eventdfs = regdfs.cap(1);

    QFile file("/proc/bus/input/devices");
    if (!file.open(QIODevice::ReadOnly))
        return "";

    QString info = file.readAll();
    QStringList lstDevices = info.split("\n\n");
    foreach (const QString &item, lstDevices) {
        QStringList lines = item.split("\n");
        QString sysfs = "";
        QString event = "";
        foreach (const QString &line, lines) {
            if (line.startsWith("S:")) {
                sysfs = line;
                continue;
            }
            QRegExp reg = QRegExp("H: Handlers=.*(event[0-9]{1,2}).*");
            if (reg.exactMatch(line)) {
                event = reg.cap(1);
            }
        }

        if (!event.isEmpty() && !sysfs.isEmpty()) {
            if (event == eventdfs) {
                QRegExp regfs;
                if (sysfs.contains("i2c_designware"))
                    regfs = QRegExp("S: Sysfs=(.*)/input/input[0-9]{1,2}");
                else
                    regfs = QRegExp("S: Sysfs=(.*)/input[0-9]{1,2}");
                if (regfs.exactMatch(sysfs)) {
                    return regfs.cap(1);
                }
            }
        }
    }

    return "";
}
