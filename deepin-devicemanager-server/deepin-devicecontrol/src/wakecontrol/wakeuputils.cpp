// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "wakeuputils.h"
#include "enablesqlmanager.h"
#include "DDLog.h"

#include <QStringList>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QDir>
#include <QLoggingCategory>
#include <QCryptographicHash>

#define LEAST_NUM 10

using namespace DDLog;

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
    int index = syspath.lastIndexOf('/');
    if (index < 1) {
        return false;
    }

    const QString candidate = QStringLiteral("/sys") + syspath.left(index) + QStringLiteral("/power/wakeup");
    const QFileInfo info(candidate);
    if (!info.exists() || info.isSymLink())
        return false;

    // 解析真实路径，确保 ".." 或符号链接无法逃出 /sys
    const QString canonical = info.canonicalFilePath();
    if (canonical.isEmpty() || !canonical.startsWith(QStringLiteral("/sys/")))
        return false;

    wakeuppath = canonical;
    return true;
}

bool WakeupUtils::writeWakeupFile(const QString &path, bool wakeup)
{
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    if (!info.exists() || info.isSymLink()
        || canonical.isEmpty() || !canonical.startsWith(QStringLiteral("/sys/")))
        return false;

    QFile file(canonical);
    if (!file.open(QIODevice::ReadWrite)) {
        return false;
    }

    qint64 size = -1;
    if (wakeup)
        size = file.write("enabled");
    else
        size = file.write("disabled");
    file.close();

    if (size < 1)
        return false;
    return true;
}

#define UNPARSE_WOLOPTS(x) ((x & WAKE_PHY) || (x & WAKE_UCAST) || (x & WAKE_MCAST) || (x & WAKE_BCAST) || (x & WAKE_ARP) || (x & WAKE_MAGIC) || (x & WAKE_MAGICSECURE) || (x & WAKE_FILTER))
/* refer spec : ethtool.c
    https://lwn.net/Articles/931289/
    https://linuxconfig.org/introduction-to-wake-on-lan
    https://wiki.archlinux.org/title/Wake-on-LAN
*/
WakeupUtils::EthStatus WakeupUtils::wakeOnLanIsOpen(const QString &logicalName)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return ES_SOCKET_FAILED;
    }

    struct ifreq ifr;
    struct ethtool_wolinfo wolinfo;
    memset(&ifr, 0, sizeof(ifr));
    memset(&wolinfo, 0, sizeof(wolinfo));

    QByteArray nameBytes = logicalName.toLocal8Bit();
    strncpy(ifr.ifr_name, nameBytes.constData(), IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';

    wolinfo.cmd = ETHTOOL_GWOL;
    ifr.ifr_data = reinterpret_cast<char *>(&wolinfo);
    if (0 != ioctl(fd, SIOCETHTOOL, &ifr)) {
        return ES_IOCTL_ERROR;
    }
    qCInfo(appLog) << "wakeOnLan supported:" << wolinfo.supported << "wolopts:" << wolinfo.wolopts;

    if (wolinfo.supported && UNPARSE_WOLOPTS(wolinfo.supported)) {
        if (wolinfo.wolopts && UNPARSE_WOLOPTS(wolinfo.wolopts)) {
            return ES_WAKE_ON_OPEN;
        }
        else
            return ES_WAKE_ON_CLOSE;
    }
    else
        return ES_NOT_SUPPORT_WAKE_ON;

    return ES_WAKE_ON_UNKNOW;
}

bool WakeupUtils::setWakeOnLan(const QString &logicalName, bool open)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return false;

    struct ifreq ifr;
    struct ethtool_wolinfo wolinfo;
    memset(&ifr, 0, sizeof(ifr));
    memset(&wolinfo, 0, sizeof(wolinfo));

    QByteArray nameBytes = logicalName.toLocal8Bit();
    strncpy(ifr.ifr_name, nameBytes.constData(), IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';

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

const QString TLP_WOL_CONF_DIR = "/etc/tlp.d";
const QString TLP_WOL_CONF_PATH = TLP_WOL_CONF_DIR + "/99-device-manager-wol.conf";
// 写入与校验共用同一内容，避免两处不一致
const QByteArray TLP_WOL_CONF_CONTENT = "WOL_DISABLE=N\nWOL_ENABLE=g\n";

bool WakeupUtils::writeTlpWolConfig(bool wakeup)
{
    if (wakeup) {
        QDir dir(TLP_WOL_CONF_DIR);
        if (!dir.exists() && !dir.mkpath(".")) {
            qCWarning(appLog) << "Failed to create tlp config dir:" << TLP_WOL_CONF_DIR;
            return false;
        }

        // 原子写入，不跟随符号链接
        QSaveFile file(TLP_WOL_CONF_PATH);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            qCWarning(appLog) << "Failed to open tlp wol conf for writing:" << TLP_WOL_CONF_PATH;
            return false;
        }
        // 权限固定 0644，不依赖进程 umask
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                            | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        qint64 size = file.write(TLP_WOL_CONF_CONTENT);
        if (size < 1 || !file.commit()) {
            qCWarning(appLog) << "Failed to write tlp wol conf:" << TLP_WOL_CONF_PATH;
            return false;
        }
        qCInfo(appLog) << "TLP wol config written:" << TLP_WOL_CONF_PATH;
        return true;
    } else {
        if (!QFile::exists(TLP_WOL_CONF_PATH))
            return true;
        if (!QFile::remove(TLP_WOL_CONF_PATH)) {
            qCWarning(appLog) << "Failed to remove tlp wol conf:" << TLP_WOL_CONF_PATH;
            return false;
        }
        qCInfo(appLog) << "TLP wol config removed:" << TLP_WOL_CONF_PATH;
        return true;
    }
}

bool WakeupUtils::tlpWolConfigEnabled()
{
    QFile file(TLP_WOL_CONF_PATH);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray content = file.readAll();
    file.close();
    return content == TLP_WOL_CONF_CONTENT;
}

void WakeupUtils::setWakeOnLanAll(bool open)
{
    qCDebug(appLog) << "Setting Wake-on-LAN for all supported interfaces, enable:" << open;
    QDir netDir("/sys/class/net");
    const QStringList lstIf = netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    foreach (const QString &name, lstIf) {
        EthStatus st = wakeOnLanIsOpen(name);
        // 不支持 WoL 的或已处于目标状态的跳过
        if (ES_WAKE_ON_OPEN != st && ES_WAKE_ON_CLOSE != st)
            continue;
        if (open == (ES_WAKE_ON_OPEN == st))
            continue;
        setWakeOnLan(name, open);
    }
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
