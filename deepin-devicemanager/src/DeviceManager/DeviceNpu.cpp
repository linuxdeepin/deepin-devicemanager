// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DeviceNpu.h"
#include "commondefine.h"
#include "DDLog.h"

#include <QLoggingCategory>

using namespace DDLog;

DeviceNpu::DeviceNpu()
    : DeviceBaseInfo()
{
    qCDebug(appLog) << "Device NPU created";
    initFilterKey();
    m_CanUninstall = false;
}

void DeviceNpu::initFilterKey()
{
    qCDebug(appLog) << "DeviceNpu::initFilterKey called.";
    // NPU fields are sourced exclusively from deepin-npuinfo output,
    // not from hwinfo/lshw, so there are no redundant hwinfo keys to filter.
}

void DeviceNpu::loadBaseDeviceInfo()
{
    qCDebug(appLog) << "Loading NPU base device info";

    // 13 项核心字段 (DM-F01 ~ DM-F13)
    addBaseDeviceInfo("Name", m_Name);
    addBaseDeviceInfo("Model", m_Model);
    addBaseDeviceInfo("Vendor", m_Vendor);
    addBaseDeviceInfo("Peak Compute", m_PeakCompute);
    addBaseDeviceInfo("Memory Capacity", m_MemoryCapacity);
    addBaseDeviceInfo("Memory Type", m_MemoryType);
    addBaseDeviceInfo("Memory Bandwidth", m_MemoryBandwidth);
    addBaseDeviceInfo("Core Frequency", m_CoreFrequency);
    addBaseDeviceInfo("Memory Frequency", m_MemoryFrequency);
    addBaseDeviceInfo("Power", m_Power);
    addBaseDeviceInfo("PCIe Link Speed", m_PcieLinkSpeed);
    addBaseDeviceInfo("PCIe Link Width", m_PcieLinkWidth);
    addBaseDeviceInfo("Driver Version", m_DriverVersion);
    qCDebug(appLog) << "NPU base device info loaded.";
}

void DeviceNpu::setNpuInfoFromCustom(const QMap<QString, QString> &mapInfo)
{
    qCDebug(appLog) << "Setting NPU info from custom";
    m_extraInfo.clear();

    QMap<QString, QString>::const_iterator it = mapInfo.constBegin();
    for (; it != mapInfo.constEnd(); ++it) {
        const QString &key = it.key();
        const QString &val = it.value();

        if (key == "Name") {
            m_Name = val;
        } else if (key == "Model") {
            m_Model = val;
        } else if (key == "Vendor") {
            m_Vendor = val;
        } else if (key == "Peak Compute") {
            m_PeakCompute = val;
        } else if (key == "Memory Capacity") {
            m_MemoryCapacity = val;
        } else if (key == "Memory Type") {
            m_MemoryType = val;
        } else if (key == "Memory Bandwidth") {
            m_MemoryBandwidth = val;
        } else if (key == "Core Frequency") {
            m_CoreFrequency = val;
        } else if (key == "Memory Frequency") {
            m_MemoryFrequency = val;
        } else if (key == "Power") {
            m_Power = val;
        } else if (key == "PCIe Link Speed") {
            m_PcieLinkSpeed = val;
        } else if (key == "PCIe Link Width") {
            m_PcieLinkWidth = val;
        } else if (key == "Driver Version") {
            m_DriverVersion = val;
        } else if (key == "Firmware Version") {
            m_FirmwareVersion = val;
        } else if (key == "Serial Number") {
            m_SerialNumber = val;
        } else if (key == "PCI ID") {
            m_PciId = val;
        } else if (key == "Subsystem ID") {
            m_SubsystemId = val;
        } else if (key == "BDF") {
            m_Bdf = val;
        } else if (key == "Physical Board ID") {
            m_PhysicalBoardId = val;
        } else if (key == "Temperature") {
            m_Temperature = val;
        } else if (key == "Chip Area") {
            m_ChipArea = val;
        } else if (key == "Process Node") {
            m_ProcessNode = val;
        } else if (key == "Transistor Count") {
            m_TransistorCount = val;
        } else {
            m_extraInfo.insert(key, val);
        }
    }
    qCDebug(appLog) << "NPU info from custom set.";
}

TomlFixMethod DeviceNpu::setInfoFromTomlOneByOne(const QMap<QString, QString> &mapInfo)
{
    qCDebug(appLog) << "DeviceNpu::setInfoFromTomlOneByOne started.";
    TomlFixMethod ret = TOML_None;
    setTomlAttribute(mapInfo, "Name", m_Name);
    setTomlAttribute(mapInfo, "Model", m_Model);
    setTomlAttribute(mapInfo, "Vendor", m_Vendor);
    setTomlAttribute(mapInfo, "Peak Compute", m_PeakCompute);
    setTomlAttribute(mapInfo, "Memory Capacity", m_MemoryCapacity);
    setTomlAttribute(mapInfo, "Memory Type", m_MemoryType);
    setTomlAttribute(mapInfo, "Memory Bandwidth", m_MemoryBandwidth);
    setTomlAttribute(mapInfo, "Core Frequency", m_CoreFrequency);
    setTomlAttribute(mapInfo, "Memory Frequency", m_MemoryFrequency);
    setTomlAttribute(mapInfo, "Power", m_Power);
    setTomlAttribute(mapInfo, "PCIe Link Speed", m_PcieLinkSpeed);
    setTomlAttribute(mapInfo, "PCIe Link Width", m_PcieLinkWidth);
    setTomlAttribute(mapInfo, "Driver Version", m_DriverVersion);
    setTomlAttribute(mapInfo, "Firmware Version", m_FirmwareVersion);
    setTomlAttribute(mapInfo, "Serial Number", m_SerialNumber);
    setTomlAttribute(mapInfo, "PCI ID", m_PciId);
    setTomlAttribute(mapInfo, "Subsystem ID", m_SubsystemId);
    setTomlAttribute(mapInfo, "BDF", m_Bdf);
    setTomlAttribute(mapInfo, "Physical Board ID", m_PhysicalBoardId);
    setTomlAttribute(mapInfo, "Temperature", m_Temperature);
    setTomlAttribute(mapInfo, "Chip Area", m_ChipArea);
    setTomlAttribute(mapInfo, "Process Node", m_ProcessNode);
    setTomlAttribute(mapInfo, "Transistor Count", m_TransistorCount);

    getOtherMapInfo(mapInfo);
    qCDebug(appLog) << "NPU toml attributes set.";
    return ret;
}

const QString &DeviceNpu::name() const
{
    return m_Name;
}

const QString &DeviceNpu::vendor() const
{
    return m_Vendor;
}

const QString &DeviceNpu::driver() const
{
    return m_DriverVersion;
}

QString DeviceNpu::subTitle()
{
    return m_Model;
}

const QString DeviceNpu::getOverviewInfo()
{
    return m_Name.isEmpty() ? m_Model : m_Name;
}

void DeviceNpu::loadOtherDeviceInfo()
{
    qCDebug(appLog) << "Loading NPU other device info";

    // 10 项扩展字段 (DM-F14 ~ DM-F23)
    addOtherDeviceInfo("Firmware Version", m_FirmwareVersion);
    addOtherDeviceInfo("Serial Number", m_SerialNumber);
    addOtherDeviceInfo("PCI ID", m_PciId);
    addOtherDeviceInfo("Subsystem ID", m_SubsystemId);
    addOtherDeviceInfo("BDF", m_Bdf);
    addOtherDeviceInfo("Physical Board ID", m_PhysicalBoardId);
    addOtherDeviceInfo("Temperature", m_Temperature);
    addOtherDeviceInfo("Chip Area", m_ChipArea);
    addOtherDeviceInfo("Process Node", m_ProcessNode);
    addOtherDeviceInfo("Transistor Count", m_TransistorCount);

    mapInfoToList();
    appendExtraInfoToOtherInfo();
}

void DeviceNpu::loadTableData()
{
    qCDebug(appLog) << "Loading NPU table data";
    QString tName = m_Name;
    if (!available()) {
        tName = "(" + translateStr("Unavailable") + ") " + m_Name;
    }
    m_TableData.append(tName);
    m_TableData.append(m_Vendor);
    m_TableData.append(m_Model);
    m_TableData.append(m_PeakCompute);
    m_TableData.append(m_MemoryCapacity);
}

void DeviceNpu::loadTableHeader()
{
    qCDebug(appLog) << "Loading NPU table header";
    m_TableHeader.append("Name");
    m_TableHeader.append("Vendor");
    m_TableHeader.append("Model");
    m_TableHeader.append("Peak Compute");
    m_TableHeader.append("Memory Capacity");
}

void DeviceNpu::appendExtraInfoToOtherInfo()
{
    QMap<QString, QString>::const_iterator iter = m_extraInfo.constBegin();
    for (; iter != m_extraInfo.constEnd(); ++iter) {
        if (isValueValid(iter.value()))
            m_LstOtherInfo.append(QPair<QString, QString>(iter.key(), iter.value()));
    }
}
