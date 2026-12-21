// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DEVICEGENERATOR_H
#define DEVICEGENERATOR_H

#include "DeviceManager/DeviceInfo.h"

#include <DApplication>
#include <DSysInfo>

#include <QObject>
#include <QMutex>

DWIDGET_USE_NAMESPACE
DCORE_USE_NAMESPACE

/**
 * @brief The DeviceGenerator class
 * 将获取的设备信息生成设备对象
 */
class DeviceGenerator : public QObject
{
    Q_OBJECT
public:
    explicit DeviceGenerator(QObject *parent = nullptr);
    virtual ~DeviceGenerator();

    /**
     * @brief generatorComputerDevice:生成计算机概况
     */
    virtual void generatorComputerDevice();

    /**
     * @brief generatorCpuDevice:生成CPU设备
     */
    virtual void generatorCpuDevice();

    /**
     * @brief generatorBiosDevice:生成主板
     */
    virtual void generatorBiosDevice();

    /**
     * @brief generatorMemoryDevice:生成内存设备
     */
    virtual void generatorMemoryDevice();

    /**
     * @brief generatorDiskDevice生成存储设备信息
     */
    virtual void generatorDiskDevice();

    /**
     * @brief generatorGpuDevice:生成显卡信息
     */
    virtual void generatorGpuDevice();

    /**
     * @brief generatorMonitorDevice:生成显示设备
     */
    virtual void generatorMonitorDevice();

    /**
     * @brief generatorNetworkDevice:生成网卡
     */
    virtual void generatorNetworkDevice();

    /**
     * @brief generatorAudioDevice:生成音频适配器
     */
    virtual void generatorAudioDevice();

    /**
     * @brief generatorBluetoothDevice:生成蓝牙设备
     */
    virtual void generatorBluetoothDevice();

    /**
     * @brief generatorKeyboardDevice:生成键盘设备
     */
    virtual void generatorKeyboardDevice();

    /**
     * @brief generatorMouseDevice:生成鼠标设备
     */
    virtual void generatorMouseDevice();

    /**
     * @brief generatorPrinterDevice:生成打印机设备
     */
    virtual void generatorPrinterDevice();

    /**
     * @brief generatorCameraDevice:生成图像设备
     */
    virtual void generatorCameraDevice();

    /**
     * @brief generatorCdromDevice:生成CDrom设备
     */
    virtual void generatorCdromDevice();

    /**
     * @brief generatorOthersDevice:生成其他设备
     */
    virtual void generatorOthersDevice();

    /**
     * @brief generatorPowerDevice:生成电池设备
     */
    virtual void generatorPowerDevice();

    /**
     * @brief generatorNpuDevice:生成 NPU 设备
     */
    virtual void generatorNpuDevice();

    /**
     * @brief addBusIDFromHwinfo:添加从hwinfo中获取的BusID
     * @param sysfsBusID:被添加的BusID
     */
    void addBusIDFromHwinfo(const QString &sysfsBusID);

    /**
     * @brief getBusIDFromHwinfo:获取所有从hwinfo中添加的BusID
     * @return 所有BusID组成的StringList
     */
    const QStringList &getBusIDFromHwinfo();

    /**
     * @brief getProductName: 获取系统产品名称
     * @return QString 系统产品名称
     */
    static const QString getProductName();

    /**
     * @brief InfoFromToml:从toml获取信息
     */
    void generatorInfoFromToml(DeviceType deviceType);

protected:

    /**
     * @brief getBiosInfo:获取BIOS信息
     */
    virtual void getBiosInfo();

    /**
     * @brief getSystemInfo:获取系统信息
     */
    virtual void getSystemInfo();

    /**
     * @brief getBaseBoardInfo:获取主板信息
     */
    virtual void getBaseBoardInfo();

    /**
     * @brief getChassisInfo:获取机箱信息
     */
    virtual void getChassisInfo();

    /**
     * @brief getBiosMemoryInfo:获取内存插槽信息
     */
    virtual void getBiosMemoryInfo();

    /**
     * @brief getMemoryInfoFromLshw:从lshw获取内存信息
     */
    virtual void getMemoryInfoFromLshw();

    /**
     * @brief getMemoryInfoFromDmidecode:从dmidecode获取内存信息
     */
    virtual void getMemoryInfoFromDmidecode();

    /**
     * @brief getDiskInfoFromHwinfo:从hwinfo获取存储设备信息
     */
    virtual void getDiskInfoFromHwinfo();

    /**
     * @brief getDiskInfoFromLshw:从lshw获取存储设备信息
     */
    virtual void getDiskInfoFromLshw();

    /**
     * @brief getDiskInfoFromLsblk:从lsblk获取存储设备信息
     */
    virtual void getDiskInfoFromLsblk();

    /**
     * @brief getDiskInfoFromSmartCtl:从smartctl获取存储设备信息
     */
    virtual void getDiskInfoFromSmartCtl();

    /**@brief:generator gpu info*/
    /**
     * @brief getGpuInfoFromHwinfo:从hwinfo获取显卡信息
     */
    virtual void getGpuInfoFromHwinfo();

    /**
     * @brief getGpuInfoFromLshw:从lshw获取显卡信息
     */
    virtual void getGpuInfoFromLshw();

    /**
     * @brief getGpuInfoFromXrandr:从xrandr获取显卡信息
     */
    virtual void getGpuInfoFromXrandr();

    /**
     * @brief getGpuSizeFromDmesg:从Dmesg获取显存信息
     */
    virtual void getGpuSizeFromDmesg();

    /**
     * @brief getGpuInfoFromCustom:兜底方案，通过 glxinfo/定制接口获取显卡信息（与 CustomGenerator 一致）。
     * 仅当 hwinfo/lshw 均未识别到任何显卡时调用，用于 hwinfo/lshw 无法识别显卡的 ACPI 平台机型，
     * 正常机能识别到显卡时不会触发，不影响既有行为
     */
    virtual void getGpuInfoFromCustom();

    /**@brief:generator monitor info*/
    /**
     * @brief getMonitorInfoFromHwinfo:从hwinfo获取显示设备信息
     */
    virtual void getMonitorInfoFromHwinfo();

    /**
     * @brief getMonitorInfoFromXrandrVerbose:从xrandr --verbose获取显示设备信息
     */
    virtual void getMonitorInfoFromXrandrVerbose();

    /**
     * @brief getMonitorWithoutEdidFromXrandr:直接执行xrandr --verbose获取无EDID的已连接显示器信息
     * 解析所有已连接但缺少 EDID 的显示接口（不限于 LVDS，也包括 VGA/DVI/HDMI/DP/eDP 等），
     * 补充 hwinfo / xrandr(EDID) 未识别的显示器
     */
    virtual void getMonitorWithoutEdidFromXrandr();

    /**
     * @brief getMonitorInfoFromSysfsEdid:兜底方案，直接解析 /sys/class/drm 下的 EDID 生成显示设备。
     * 仅当 hwinfo/xrandr 均未识别到任何显示器时调用，用于 hwinfo/xrandr 无法识别的 ACPI 平台机型，
     * 正常机能识别到显示器时不会触发，不影响既有行为
     */
    virtual void getMonitorInfoFromSysfsEdid();

    /**@brief:generator audio info*/
    /**
     * @brief getAudioInfoFromHwinfo:从hwinfo获取声卡信息
     */
    virtual void getAudioInfoFromHwinfo();

    /**
     * @brief getAudioInfoFromLshw:从lshw获取声卡信息
     */
    virtual void getAudioInfoFromLshw();

    /**
     * @brief getAudioInfoFromCatInput:从cat /proc/bus/input/devices获取音频设备信息
     */
    virtual void getAudioInfoFromCatInput();

    // /**
    //  * @brief getAudioChipInfoFromDmesg:从dmesg获取声卡芯片信息
    //  */
    // virtual void getAudioChipInfoFromDmesg();

    /**
     * @brief getAudioInfoFrom_sysFS:从sysfs获取声卡芯片信息
     */
    virtual void getAudioInfoFrom_sysFS();
    virtual void getAudioChipInfoFromDmesg();

    /**
     * @brief getBluetoothInfoFromHciconfig:hciconfig获取蓝牙信息
     */
    virtual void getBluetoothInfoFromHciconfig();

    /**
     * @brief getBlueToothInfoFromHwinfo:从hwinfo获取蓝牙信息
     */
    virtual void getBlueToothInfoFromHwinfo();

    /**
     * @brief getBluetoothInfoFromLshw:从lshw获取蓝牙信息
     */
    virtual void getBluetoothInfoFromLshw();

    /**
     * @brief getKeyboardInfoFromHwinfo:从hwinfo获取键盘信息
     */
    virtual void getKeyboardInfoFromHwinfo();

    /**
     * @brief getKeyboardInfoFromLshw:从lshw获取键盘信息
     */
    virtual void getKeyboardInfoFromLshw();

    /**
     * @brief getMouseInfoFromHwinfo:从hwinfo中获取鼠标信息
     */
    virtual void getMouseInfoFromHwinfo();

    /**
     * @brief getMouseInfoFromLshw:从lshw中获取鼠标信息
     */
    virtual void getMouseInfoFromLshw();

    /**
     * @brief getMouseInfoFromCatDevices
     */
    virtual void getMouseInfoFromCatDevices();

    /**
     * @brief getImageInfoFromHwinfo:从hwinfo中获取图像设备信息
     */
    virtual void getImageInfoFromHwinfo();

    /**
     * @brief getImageInfoFromLshw:从lshw中获取图像设备信息
     */
    virtual void getImageInfoFromLshw();

    /**
     * @brief getCdromInfoFromHwinfo:从hwinfo中获取CDrom信息
     */
    virtual void getCdromInfoFromHwinfo();

    /**
     * @brief getCdromInfoFromLshw:从lshw中获取CDRom信息
     */
    virtual void getCdromInfoFromLshw();

    /**
     * @brief getOthersInfoFromHwinfo:从hwinfo中获取其他设备信息
     */
    virtual void getOthersInfoFromHwinfo();

    /**
     * @brief getOthersInfoFromLshw:从lshw中获取其他设备信息
     */
    virtual void getOthersInfoFromLshw();

    /**
     * @brief pciPath 获取路径
     * @param mapInfo
     * @return
     */
    QString pciPath(const QMap<QString, QString> &mapInfo);

    /**
     * @brief uniqueID
     * @param mapInfo
     * @return
     */
    QString uniqueID(const QMap<QString, QString> &mapInfo);

protected:
    QStringList m_ListBusID;

private:
    void calAndSetCpuHeaderInfo(const QMap<QString, QString> &firstProcessorInfo,
                                int coreNum, int logicalNum);
};

#endif // DEVICEGENERATOR_H
