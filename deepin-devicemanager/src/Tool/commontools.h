// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef COMMONTOOLS_H
#define COMMONTOOLS_H

#include "MacroDefinition.h"

#include <QObject>
#include <QMap>
#include <QPixmap>
#include <QIcon>
#include <QByteArray>

#include <DWidget>

class CommonTools : public QObject
{
    Q_OBJECT
public:
    explicit CommonTools(QObject *parent = nullptr);

    /**
     * @brief getDriverType: 获取驱动类型对应的字符串
     * @param type 驱动类型
     * @return QString
     */
    static QString getDriverType(DriverType type);

    /**
     * @brief getDriverPixmap: 获取驱动类型对应的图标
     * @param type 驱动类型
     * @return
     */
    static QString getDriverPixmap(DriverType type);

    /**
     * @brief getStausType: 获取状态类型对应的字符串
     * @param type 状态类型
     * @return QString
     */
    static QString getStausType(Status type);

    /**
     * @brief getStatusPixmap: 获取状态类型类型对应的图标
     * @param type 状态类型
     * @return
     */
    static QString getStatusPixmap(Status type);

    /**
     * @brief getSystemTime: 获取系统时间
     * @return
     */
    static QString getSystemTime();

    /**
     * @brief getErrorString
     * @param err
     * @return
     */
    static QString getErrorString(int err);

    /**
     * @brief feedback
     */
    static void feedback();

    /**
     * @brief getUrl
     * @return
     */
    static QString getUrl();

    /**
     * @brief getBackupPath 备份路径
     */
    static QString getBackupPath();

    static void parseEDID(const QStringList &allEDIDS, const QString &input, bool isHW = true);
    /**
     * @brief parseMonitorNameFromEdidDecode:从 edid-decode 的输出中提取监视器名称
     * @param decodeOutput edid-decode 的输出内容
     * @return 监视器名称；优先取 Monitor name 字段，没有则取最后一个 ASCII string 字段
     */
    static QString parseMonitorNameFromEdidDecode(const QString &decodeOutput);

    /**
     * @brief getMonitorNameFromEdidData:通过 edid-decode 从 EDID 原始数据中解析监视器名称
     * @param edidData EDID 原始数据
     * @return 监视器名称，解析失败返回空
     */
    static QString getMonitorNameFromEdidData(const QByteArray &edidData);

    /**
     * @brief getMonitorNameFromEdidFile:通过 edid-decode 解析 edid 文件获取监视器名称
     * @param edidPath edid 文件路径
     * @return 监视器名称，解析失败返回空
     */
    static QString getMonitorNameFromEdidFile(const QString &edidPath);

    /**
     * @brief getBoardName:通过系统 D-Bus 服务获取主板名称
     * @return 主板名称，获取失败返回空
     */
    static QString getBoardName();

    static QString preGenerateGpuInfo();
    static bool hasPciGraphicsCard();

private:
    static bool getGpuBaseInfo(QMap<QString, QString> &mapInfo);

signals:

public slots:

public:
    static QMap<DriverType, QString> m_MapDriverIcon;
    static QMap<DriverType, QString> m_MapDriverType;
    static QMap<Status, QString>     m_MapStatusIcon;
    static QMap<Status, QString>     m_MapStatusType;
    static QMap<int, QString>        m_MapErrorString;
};

#endif // COMMONTOOLS_H
