// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DBUSWAKEUPINTERFACE_H
#define DBUSWAKEUPINTERFACE_H

#include <QObject>
#include <QDBusContext>
#include <QDBusMessage>

class DBusWakeupInterface : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.deepin.wakeupmanager")
public:
    explicit DBusWakeupInterface(QObject* parent = nullptr);

public slots:
    /**
     * @brief setWakeupMachine
     * @param unique_id
     * @param path
     * @param wakeup
     * @return
     */
    Q_SCRIPTABLE bool setWakeupMachine(const QString& unique_id, const QString& path, bool wakeup);

    /**
     * @brief setNetworkWake 设置网卡唤醒
     * @param logicalName 网卡的逻辑名称
     * @param wakeup 是否允许唤醒
     * @return
     */
    Q_SCRIPTABLE bool setNetworkWake(const QString& logicalName, bool wakeup);

    /**
     * @brief isNetworkWakeup 判断网卡是否禁用
     * @param logicalName 网卡的逻辑名称
     * @return
     */
    Q_SCRIPTABLE int isNetworkWakeup(const QString& logicalName);

private:

    /**
     * @brief checkAuthorization 校验调用方是否有权限执行唤醒相关操作
     *
     * 调用方 UID 查询失败时必须拒绝（fail-closed），避免默认值 0 被当作 root。
     * 非 root 调用方需要通过与其它设备管理接口一致的 polkit 认证。
     *
     * @return true:允许 false:拒绝
     */
    bool checkAuthorization();

    /**
     * @brief saveWakeupInfo 保存数据到数据库
     * @param unique_id 唯一标识
     * @param path 节点路径
     * @param wakeup 是否唤醒
     */
    void saveWakeupInfo(const QString& unique_id, const QString& path, bool wakeup);
};

#endif // DBUSWAKEUPINTERFACE_H
