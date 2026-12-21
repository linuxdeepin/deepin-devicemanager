// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICENPU_H
#define DEVICENPU_H

#include "DeviceInfo.h"

/**
 * @brief The DeviceNpu class
 * 用来描述神经网络处理器（NPU）的类
 */
class DeviceNpu : public DeviceBaseInfo
{
    Q_OBJECT
    Q_DISABLE_COPY(DeviceNpu)
public:
    DeviceNpu();

    /**
     * @brief setNpuInfoFromCustom:设置从 deepin-npuinfo 获取的信息
     * @param mapInfo:由 deepin-npuinfo 输出的键值对 map
     */
    void setNpuInfoFromCustom(const QMap<QString, QString> &mapInfo);

    /**
     * @brief setInfoFromTomlOneByOne:设置从 toml 里面获取的信息
     * @param mapInfo:由 toml 获取的信息 map
     * @return 枚举值
     */
    TomlFixMethod setInfoFromTomlOneByOne(const QMap<QString, QString> &mapInfo);

    /**
     * @brief name:获取名称属性值
     * @return QString 名称属性值
     */
    const QString &name() const override;

    /**
     * @brief vendor:获取制造商属性值
     * @return QString 制造商属性值
     */
    const QString &vendor() const override;

    /**
     * @brief driver:获取驱动属性值
     * @return QString 驱动属性值
     */
    const QString &driver() const override;

    /**
     * @brief subTitle:获取子标题
     * @return 子标题
     */
    QString subTitle() override;

    /**
     * @brief getOverviewInfo:获取概况信息
     * @return 概况信息
     */
    const QString getOverviewInfo() override;

protected:
    /**
     * @brief initFilterKey:初始化可显示的属性 m_FilterKey
     */
    void initFilterKey() override;

    /**
     * @brief loadBaseDeviceInfo:加载基本信息（13 项核心字段）
     */
    void loadBaseDeviceInfo() override;

    /**
     * @brief loadOtherDeviceInfo:加载其他信息（10 项扩展字段）
     */
    void loadOtherDeviceInfo() override;

    /**
     * @brief loadTableData:加载表头信息
     */
    void loadTableData() override;

    /**
     * @brief loadTableHeader:加载多卡表格表头（5 列）
     */
    void loadTableHeader() override;

private:
    void appendExtraInfoToOtherInfo();

private:
    QString m_Model;              //<! 【型号】
    QString m_PeakCompute;        //<! 【理论峰值算力】
    QString m_MemoryCapacity;     //<! 【内存容量】
    QString m_MemoryType;         //<! 【内存类型】
    QString m_MemoryBandwidth;    //<! 【内存带宽】
    QString m_CoreFrequency;      //<! 【核心频率】
    QString m_MemoryFrequency;    //<! 【内存频率】
    QString m_Power;              //<! 【功率】
    QString m_PcieLinkSpeed;      //<! 【PCIe 链路速率】
    QString m_PcieLinkWidth;      //<! 【PCIe 链路宽度】
    QString m_DriverVersion;      //<! 【驱动版本】
    QString m_FirmwareVersion;    //<! 【固件版本】
    QString m_SerialNumber;       //<! 【序列号】
    QString m_PciId;              //<! 【PCI 标识】
    QString m_SubsystemId;        //<! 【子系统标识】
    QString m_Bdf;                //<! 【BDF 地址】
    QString m_PhysicalBoardId;    //<! 【物理板 ID】
    QString m_Temperature;        //<! 【温度】
    QString m_ChipArea;           //<! 【芯片面积】
    QString m_ProcessNode;        //<! 【制程工艺】
    QString m_TransistorCount;    //<! 【晶体管数量】

    QMap<QString, QString> m_extraInfo;
};

#endif // DEVICENPU_H
