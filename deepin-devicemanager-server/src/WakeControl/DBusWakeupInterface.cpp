// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DBusWakeupInterface.h"
#include "EnableSqlManager.h"
#include "WakeupUtils.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDebug>
#include <QFile>

#include <polkit-qt5-1/PolkitQt1/Authority>

using namespace PolkitQt1;

DBusWakeupInterface::DBusWakeupInterface(QObject* parent)
    : QObject (parent)
{
}

bool DBusWakeupInterface::checkAuthorization()
{
    // 查询失败时必须拒绝：QDBusReply 无效时 value() 返回默认值 0，
    // 直接取值会把未认证调用误判为 root
    auto uidReply = connection().interface()->serviceUid(message().service());
    if (!uidReply.isValid()) {
        qWarning() << "D-Bus serviceUid query failed for" << message().service()
                   << "error:" << uidReply.error().name() << ", rejecting";
        return false;
    }
    if (uidReply.value() == 0) {
        return true;
    }

    Authority::Result result = Authority::instance()->checkAuthorizationSync(
        "com.deepin.deepin-devicemanager.checkAuthentication",
        SystemBusNameSubject(message().service()),
        Authority::AllowUserInteraction);
    return result == Authority::Yes;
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
    if (!checkAuthorization())
        return -1;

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

