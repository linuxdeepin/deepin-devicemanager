// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DBusWakeupInterface.h"
#include "EnableSqlManager.h"
#include "WakeupUtils.h"

#include <polkit-qt5-1/PolkitQt1/Authority>

#include <QDebug>
#include <QFile>
#include <QDBusConnection>
#include <QDBusConnectionInterface>

DBusWakeupInterface::DBusWakeupInterface(QObject* parent)
    : QObject (parent)
{
}

bool DBusWakeupInterface::checkAuthorization(bool readOnly)
{
    const QString sender = message().service();
    if (sender.isEmpty())
        return false;

    auto uidReply = connection().interface()->serviceUid(sender);
    if (!uidReply.isValid()) {
        qWarning() << "D-Bus serviceUid query failed for" << sender
                   << ":" << uidReply.error().message();
        return false;
    }
    if (uidReply.value() == 0)
        return true;

    const QString action = readOnly
            ? QStringLiteral("com.deepin.deepin-devicemanager.checkAuthenticationRead")
            : QStringLiteral("com.deepin.deepin-devicemanager.checkAuthentication");
    PolkitQt1::Authority::Result result = PolkitQt1::Authority::instance()->checkAuthorizationSync(
        action,
        PolkitQt1::SystemBusNameSubject(sender),
        PolkitQt1::Authority::AllowUserInteraction);
    return result == PolkitQt1::Authority::Yes;
}

bool DBusWakeupInterface::setWakeupMachine(const QString& unique_id, const QString& path, bool wakeup)
{
    if (!checkAuthorization())
        return false;

    // 读写wake文件
    QString tpath;
    if(!WakeupUtils::wakeupPath(path,tpath))
        return false;
    if(!WakeupUtils::writeWakeupFile(tpath,wakeup))
        return false;

    // 将数据写到数据库或者从数据库删除数据
    saveWakeupInfo(unique_id,path,wakeup);
    return true;
}

bool DBusWakeupInterface::setNetworkWake(const QString& logicalName, bool wakeup)
{
    if (!checkAuthorization())
        return false;

    bool res = WakeupUtils::setWakeOnLan(logicalName,wakeup);
    if(res){
        // 将数据保存到数据库
        EnableSqlManager::getInstance()->insertNetworkWakeup(logicalName,wakeup);
    }
    return res;
}

int DBusWakeupInterface::isNetworkWakeup(const QString& logicalName)
{
    if (!checkAuthorization(true))
        return 1;

    return WakeupUtils::wakeOnLanIsOpen(logicalName);
}

void DBusWakeupInterface::saveWakeupInfo(const QString& unique_id, const QString& path, bool wakeup)
{
    if(EnableSqlManager::getInstance()->isWakeupUniqueIdExisted(unique_id)){
        EnableSqlManager::getInstance()->updateWakeData(unique_id,path,wakeup);
    }else{
        EnableSqlManager::getInstance()->insertWakeupData(unique_id,path,wakeup);
    }
}

