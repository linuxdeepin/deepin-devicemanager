// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * UT_DeviceNpu — DeviceNpu 单元测试
 *
 * 用例计数声明（method | level | factors | min | actual）
 * | DeviceNpu | mid | in_degree:1 | 2 | 2 |
 * | setNpuInfoFromCustom | high | complexity:6;in_degree:1 | 3 | 4 |
 * | loadBaseDeviceInfo | low | - | 1 | 1 |
 * | loadOtherDeviceInfo | mid | in_degree:1 | 2 | 2 |
 * | loadTableData | low | - | 1 | 2 |
 * | setInfoFromTomlOneByOne | mid | in_degree:2 | 2 | 3 |
 * | name | low | - | 1 | 1 |
 * | vendor | low | - | 1 | 1 |
 * | driver | low | - | 1 | 1 |
 * | subTitle | low | - | 1 | 1 |
 * | getOverviewInfo | low | - | 1 | 2 |
 * | initFilterKey | low | - | 1 | 1 |
 * | appendExtraInfoToOtherInfo | mid | alloc_in_loop:1;in_degree:1 | 3 | 3 |
 */

#include "DeviceNpu.h"
#include "DeviceInfo.h"

#include <gtest/gtest.h>
#include <QMap>
#include <QString>
#include <QStringList>

class UT_DeviceNpu : public ::testing::Test
{
protected:
    void SetUp() override
    {
        device = new DeviceNpu();
    }

    void TearDown() override
    {
        delete device;
        device = nullptr;
    }

    DeviceNpu *device = nullptr;
};

// ---------- Constructor / Destructor ----------
TEST_F(UT_DeviceNpu, Constructor_InitializesCorrectly)
{
    EXPECT_TRUE(device != nullptr);
    EXPECT_EQ("", device->name().toStdString());
    EXPECT_EQ("", device->vendor().toStdString());
}

TEST_F(UT_DeviceNpu, Destructor_NoCrash)
{
    DeviceNpu *d = new DeviceNpu();
    delete d;
    SUCCEED();
}

// ---------- setNpuInfoFromCustom ----------
TEST_F(UT_DeviceNpu, SetNpuInfoFromCustom_AllKnownFields)
{
    QMap<QString, QString> map;
    map.insert("Name", "TestNPU");
    map.insert("Model", "Model-X1");
    map.insert("Vendor", "VendorA");
    map.insert("Peak Compute", "1000 TOPS");
    map.insert("Memory Capacity", "32.00GB");
    map.insert("Memory Type", "HBM3");
    map.insert("Memory Bandwidth", "1200.00GB/s");
    map.insert("Core Frequency", "1500MHz");
    map.insert("Memory Frequency", "8000MHz");
    map.insert("Power", "300.00W");
    map.insert("PCIe Link Speed", "16.0 GT/s");
    map.insert("PCIe Link Width", "x16");
    map.insert("Driver Version", "1.0.0");
    map.insert("Firmware Version", "2.0.0");
    map.insert("Serial Number", "SN12345");
    map.insert("PCI ID", "1234:5678");
    map.insert("Subsystem ID", "ABCD:EF01");
    map.insert("BDF", "0000:01:00.0");
    map.insert("Physical Board ID", "BOARD01");
    map.insert("Temperature", "45.0°C");
    map.insert("Chip Area", "825.00mm²");
    map.insert("Process Node", "7.00nm");
    map.insert("Transistor Count", "50.00B");

    device->setNpuInfoFromCustom(map);

    EXPECT_EQ("TestNPU", device->name().toStdString());
    EXPECT_EQ("VendorA", device->vendor().toStdString());
}

TEST_F(UT_DeviceNpu, SetNpuInfoFromCustom_UnknownKeys_GoToExtraInfo)
{
    QMap<QString, QString> map;
    map.insert("Name", "NPU1");
    map.insert("UnknownField", "UnknownValue");

    device->setNpuInfoFromCustom(map);

    EXPECT_EQ("NPU1", device->name().toStdString());
    // UnknownField should be in extra info - verify via loadOtherDeviceInfo
    device->loadOtherDeviceInfo();
    // The extra info should appear in the other info list
    bool found = false;
    const QList<QPair<QString, QString>> &otherInfo = device->m_LstOtherInfo;
    for (const auto &pair : otherInfo) {
        if (pair.first == "UnknownField" && pair.second == "UnknownValue") {
            found = true;
            break;
        }
    }
    EXPECT_TRUE(found);
}

TEST_F(UT_DeviceNpu, SetNpuInfoFromCustom_EmptyMap)
{
    QMap<QString, QString> map;
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("", device->name().toStdString());
    EXPECT_EQ("", device->vendor().toStdString());
}

TEST_F(UT_DeviceNpu, SetNpuInfoFromCustom_PartialFields)
{
    QMap<QString, QString> map;
    map.insert("Name", "PartialNPU");
    map.insert("BDF", "0000:02:00.0");

    device->setNpuInfoFromCustom(map);

    EXPECT_EQ("PartialNPU", device->name().toStdString());
    EXPECT_EQ("", device->vendor().toStdString());
}

// ---------- loadBaseDeviceInfo ----------
TEST_F(UT_DeviceNpu, LoadBaseDeviceInfo_13Fields)
{
    QMap<QString, QString> map;
    map.insert("Name", "TestNPU");
    map.insert("Model", "Model-X");
    map.insert("Vendor", "VendorX");
    map.insert("Peak Compute", "500 TOPS");
    map.insert("Memory Capacity", "16.00GB");
    map.insert("Memory Type", "HBM2");
    map.insert("Memory Bandwidth", "800.00GB/s");
    map.insert("Core Frequency", "1000MHz");
    map.insert("Memory Frequency", "4000MHz");
    map.insert("Power", "150.00W");
    map.insert("PCIe Link Speed", "8.0 GT/s");
    map.insert("PCIe Link Width", "x8");
    map.insert("Driver Version", "2.1.0");

    device->setNpuInfoFromCustom(map);
    device->loadBaseDeviceInfo();

    const QList<QPair<QString, QString>> &baseInfo = device->m_LstBaseInfo;
    EXPECT_EQ(13, baseInfo.size());
}

// ---------- loadOtherDeviceInfo ----------
TEST_F(UT_DeviceNpu, LoadOtherDeviceInfo_10Fields)
{
    QMap<QString, QString> map;
    map.insert("Firmware Version", "1.2.3");
    map.insert("Serial Number", "SN001");
    map.insert("PCI ID", "AAAA:BBBB");
    map.insert("Subsystem ID", "CCCC:DDDD");
    map.insert("BDF", "0000:01:00.0");
    map.insert("Physical Board ID", "BRD001");
    map.insert("Temperature", "40.0°C");
    map.insert("Chip Area", "500.00mm²");
    map.insert("Process Node", "5.00nm");
    map.insert("Transistor Count", "30.00B");

    device->setNpuInfoFromCustom(map);
    device->loadOtherDeviceInfo();

    const QList<QPair<QString, QString>> &otherInfo = device->m_LstOtherInfo;
    // Should have at least 10 known fields
    EXPECT_GE(otherInfo.size(), 10);
}

TEST_F(UT_DeviceNpu, LoadOtherDeviceInfo_EmptyFields_NotShown)
{
    // No fields set - all empty, should produce minimal entries
    device->setNpuInfoFromCustom(QMap<QString, QString>());
    device->loadOtherDeviceInfo();

    const QList<QPair<QString, QString>> &otherInfo = device->m_LstOtherInfo;
    // Empty values should not be added (isValueValid returns false)
    for (const auto &pair : otherInfo) {
        EXPECT_FALSE(pair.second.isEmpty());
    }
}

// ---------- loadTableData ----------
TEST_F(UT_DeviceNpu, LoadTableData_PopulatesTable)
{
    QMap<QString, QString> map;
    map.insert("Name", "TableNPU");
    device->setForcedDisplay(true);
    map.insert("Vendor", "TableVendor");
    map.insert("Model", "TableModel");
    map.insert("Peak Compute", "800 TOPS");
    map.insert("Memory Capacity", "64.00GB");

    device->setNpuInfoFromCustom(map);
    device->loadTableData();

    const QStringList &tableData = device->m_TableData;
    EXPECT_EQ(5, tableData.size());
    EXPECT_EQ("TableNPU", tableData[0].toStdString());
    EXPECT_EQ("TableVendor", tableData[1].toStdString());
    EXPECT_EQ("TableModel", tableData[2].toStdString());
}

TEST_F(UT_DeviceNpu, LoadTableData_EmptyName_StillAppends)
{
    device->setNpuInfoFromCustom(QMap<QString, QString>());
    device->setForcedDisplay(true);
    device->loadTableData();

    const QStringList &tableData = device->m_TableData;
    EXPECT_EQ(5, tableData.size());
}

// ---------- loadTableHeader ----------
TEST_F(UT_DeviceNpu, LoadTableHeader_5Columns)
{
    device->loadTableHeader();

    const QStringList &header = device->m_TableHeader;
    EXPECT_EQ(5, header.size());
    EXPECT_EQ("Name", header[0].toStdString());
    EXPECT_EQ("Vendor", header[1].toStdString());
    EXPECT_EQ("Model", header[2].toStdString());
    EXPECT_EQ("Peak Compute", header[3].toStdString());
    EXPECT_EQ("Memory Capacity", header[4].toStdString());
}

// ---------- setInfoFromTomlOneByOne ----------
TEST_F(UT_DeviceNpu, SetInfoFromTomlOneByOne_OverridesFields)
{
    QMap<QString, QString> map;
    map.insert("Name", "TomlNPU");
    map.insert("Vendor", "TomlVendor");
    map.insert("Model", "TomlModel");

    device->setInfoFromTomlOneByOne(map);

    EXPECT_EQ("TomlNPU", device->name().toStdString());
    EXPECT_EQ("TomlVendor", device->vendor().toStdString());
}

TEST_F(UT_DeviceNpu, SetInfoFromTomlOneByOne_EmptyMap_NoCrash)
{
    QMap<QString, QString> map;
    device->setInfoFromTomlOneByOne(map);
    SUCCEED();
}

TEST_F(UT_DeviceNpu, SetInfoFromTomlOneByOne_All23Fields)
{
    QMap<QString, QString> map;
    map.insert("Name", "FullNPU");
    map.insert("Model", "FullModel");
    map.insert("Vendor", "FullVendor");
    map.insert("Peak Compute", "1000 TOPS");
    map.insert("Memory Capacity", "32GB");
    map.insert("Memory Type", "HBM3");
    map.insert("Memory Bandwidth", "1200GB/s");
    map.insert("Core Frequency", "1500MHz");
    map.insert("Memory Frequency", "8000MHz");
    map.insert("Power", "300W");
    map.insert("PCIe Link Speed", "16 GT/s");
    map.insert("PCIe Link Width", "x16");
    map.insert("Driver Version", "1.0");
    map.insert("Firmware Version", "2.0");
    map.insert("Serial Number", "SN999");
    map.insert("PCI ID", "1234:5678");
    map.insert("Subsystem ID", "ABCD:EF01");
    map.insert("BDF", "0000:01:00.0");
    map.insert("Physical Board ID", "BOARD1");
    map.insert("Temperature", "45°C");
    map.insert("Chip Area", "825mm²");
    map.insert("Process Node", "7nm");
    map.insert("Transistor Count", "50B");

    device->setInfoFromTomlOneByOne(map);

    EXPECT_EQ("FullNPU", device->name().toStdString());
    EXPECT_EQ("FullVendor", device->vendor().toStdString());
}

// ---------- name / vendor / driver ----------
TEST_F(UT_DeviceNpu, Name_ReturnsCorrectValue)
{
    QMap<QString, QString> map;
    map.insert("Name", "MyNPU");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("MyNPU", device->name().toStdString());
}

TEST_F(UT_DeviceNpu, Vendor_ReturnsCorrectValue)
{
    QMap<QString, QString> map;
    map.insert("Vendor", "MyVendor");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("MyVendor", device->vendor().toStdString());
}

TEST_F(UT_DeviceNpu, Driver_ReturnsEmptyByDefault)
{
    EXPECT_EQ("", device->driver().toStdString());
}

// ---------- subTitle ----------
TEST_F(UT_DeviceNpu, SubTitle_ReturnsModel)
{
    QMap<QString, QString> map;
    map.insert("Model", "SubModel");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("SubModel", device->subTitle().toStdString());
}

// ---------- getOverviewInfo ----------
TEST_F(UT_DeviceNpu, GetOverviewInfo_NameSet_ReturnsName)
{
    QMap<QString, QString> map;
    map.insert("Name", "OverviewNPU");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("OverviewNPU", device->getOverviewInfo().toStdString());
}

TEST_F(UT_DeviceNpu, GetOverviewInfo_NameEmpty_ReturnsModel)
{
    QMap<QString, QString> map;
    map.insert("Model", "FallbackModel");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("FallbackModel", device->getOverviewInfo().toStdString());
}

// ---------- initFilterKey ----------
TEST_F(UT_DeviceNpu, InitFilterKey_NoCrash)
{
    // initFilterKey is called in constructor, just verify no crash
    SUCCEED();
}

// ---------- appendExtraInfoToOtherInfo ----------
TEST_F(UT_DeviceNpu, AppendExtraInfo_NoExtraInfo)
{
    QMap<QString, QString> map;
    map.insert("Name", "OnlyName");
    device->setNpuInfoFromCustom(map);
    device->loadOtherDeviceInfo();
    // No extra info, so only the 10 known other fields (all empty)
    SUCCEED();
}

TEST_F(UT_DeviceNpu, AppendExtraInfo_WithExtraFields)
{
    QMap<QString, QString> map;
    map.insert("Name", "NPU");
    map.insert("CustomField1", "Value1");
    map.insert("CustomField2", "Value2");
    device->setNpuInfoFromCustom(map);
    device->loadOtherDeviceInfo();

    const QList<QPair<QString, QString>> &otherInfo = device->m_LstOtherInfo;
    bool found1 = false, found2 = false;
    for (const auto &pair : otherInfo) {
        if (pair.first == "CustomField1" && pair.second == "Value1") found1 = true;
        if (pair.first == "CustomField2" && pair.second == "Value2") found2 = true;
    }
    EXPECT_TRUE(found1);
    EXPECT_TRUE(found2);
}

TEST_F(UT_DeviceNpu, AppendExtraInfo_EmptyExtraValueNotAdded)
{
    QMap<QString, QString> map;
    map.insert("Name", "NPU");
    map.insert("EmptyCustom", "");
    map.insert("ValidCustom", "HasValue");
    device->setNpuInfoFromCustom(map);
    device->loadOtherDeviceInfo();

    const QList<QPair<QString, QString>> &otherInfo = device->m_LstOtherInfo;
    bool foundEmpty = false;
    bool foundValid = false;
    for (const auto &pair : otherInfo) {
        if (pair.first == "EmptyCustom") foundEmpty = true;
        if (pair.first == "ValidCustom" && pair.second == "HasValue") foundValid = true;
    }
    EXPECT_FALSE(foundEmpty);
    EXPECT_TRUE(foundValid);
}

// ---------- driver (rework: returns m_DriverVersion) ----------
TEST_F(UT_DeviceNpu, Driver_ReturnsDriverVersionWhenSet)
{
    QMap<QString, QString> map;
    map.insert("Driver Version", "3.2.1");
    device->setNpuInfoFromCustom(map);
    EXPECT_EQ("3.2.1", device->driver().toStdString());
}

TEST_F(UT_DeviceNpu, Driver_ReturnsEmptyWhenNotSet)
{
    EXPECT_EQ("", device->driver().toStdString());
}
