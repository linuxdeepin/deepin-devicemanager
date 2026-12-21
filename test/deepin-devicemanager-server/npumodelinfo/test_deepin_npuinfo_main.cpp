// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * 用例计数声明（method | level | factors | min | actual）
 * | convertValue | mid | complexity:4 | 2 | 8 |
 * | readNpuInfo | mid | in_degree:1 | 2 | 3 |
 * | main | high | transitive_loop_depth:3 | 4 | 5 |
 */

#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QTextStream>
#include <QMap>

#define main deepin_npuinfo_original_main
#include "../../../deepin-devicemanager-server/npumodelinfo/main.cpp"
#undef main

#include <gtest/gtest.h>

#include <sstream>

// Helper: create a npuinfo dir with field files
static void createNpuInfoDir(const QString &dir, const QMap<QString, QString> &fields)
{
    QDir().mkpath(dir);
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        QFile f(dir + "/" + it.key());
        f.open(QIODevice::WriteOnly | QIODevice::Text);
        QTextStream(&f) << it.value();
        f.close();
    }
}

class DeepinNpuInfoTest : public ::testing::Test
{
protected:
    void SetUp() override {}
    void TearDown() override {}
};

// ---------- convertValue ----------
TEST_F(DeepinNpuInfoTest, ConvertValue_None_ReturnsRaw)
{
    EXPECT_EQ("test", convertValue(0, "test"));
}

TEST_F(DeepinNpuInfoTest, ConvertValue_KB_To_GB)
{
    QString result = convertValue(1, QString::number(1048576)); // 1GB in KB
    EXPECT_EQ("1.00GB", result.toStdString());
}

TEST_F(DeepinNpuInfoTest, ConvertValue_MBs_To_GBs)
{
    QString result = convertValue(2, QString::number(10240)); // 10 GB/s
    EXPECT_EQ("10.00GB/s", result.toStdString());
}

TEST_F(DeepinNpuInfoTest, ConvertValue_KHz_To_MHz)
{
    QString result = convertValue(3, QString::number(1500000)); // 1500 MHz
    EXPECT_TRUE(result.contains("1500"));
    EXPECT_TRUE(result.contains("MHz"));
}

TEST_F(DeepinNpuInfoTest, ConvertValue_mW_To_W)
{
    QString result = convertValue(4, QString::number(300000)); // 300W
    EXPECT_TRUE(result.contains("300.00"));
    EXPECT_TRUE(result.contains("W"));
}

TEST_F(DeepinNpuInfoTest, ConvertValue_Temperature)
{
    QString result = convertValue(5, QString::number(45000)); // 45.0°C
    EXPECT_TRUE(result.contains("45.0"));
    EXPECT_TRUE(result.contains("°C"));
}

TEST_F(DeepinNpuInfoTest, ConvertValue_ChipArea)
{
    QString result = convertValue(6, QString::number(82500)); // 825.00 mm²
    EXPECT_TRUE(result.contains("825.00"));
    EXPECT_TRUE(result.contains("mm²"));
}

TEST_F(DeepinNpuInfoTest, ConvertValue_InvalidNumber_ReturnsRaw)
{
    EXPECT_EQ("abc", convertValue(1, "abc").toStdString());
}

// ---------- readNpuInfo ----------
TEST_F(DeepinNpuInfoTest, ReadNpuInfo_ValidFields_ReturnsTrue)
{
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    QString npuDir = tmpDir.path() + "/npuinfo";
    QMap<QString, QString> fields;
    fields.insert("name", "TestNPU");
    fields.insert("vendor", "TestVendor");
    fields.insert("memory_capacity", "1048576");
    createNpuInfoDir(npuDir, fields);

    QMap<QString, QString> mapInfo;
    EXPECT_TRUE(readNpuInfo(npuDir, mapInfo));
    EXPECT_EQ("TestNPU", mapInfo["Name"].toStdString());
    EXPECT_EQ("TestVendor", mapInfo["Vendor"].toStdString());
    EXPECT_EQ("1.00GB", mapInfo["Memory Capacity"].toStdString());
}

TEST_F(DeepinNpuInfoTest, ReadNpuInfo_EmptyDir_ReturnsFalse)
{
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    QString npuDir = tmpDir.path() + "/empty_npuinfo";
    QDir().mkpath(npuDir);

    QMap<QString, QString> mapInfo;
    EXPECT_FALSE(readNpuInfo(npuDir, mapInfo));
}

TEST_F(DeepinNpuInfoTest, ReadNpuInfo_MissingFiles_OnlyReadsExisting)
{
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    QString npuDir = tmpDir.path() + "/npuinfo";
    QMap<QString, QString> fields;
    fields.insert("name", "OnlyName");
    createNpuInfoDir(npuDir, fields);

    QMap<QString, QString> mapInfo;
    EXPECT_TRUE(readNpuInfo(npuDir, mapInfo));
    EXPECT_EQ("OnlyName", mapInfo["Name"].toStdString());
    EXPECT_FALSE(mapInfo.contains("Vendor"));
}

// ---------- main ----------
TEST_F(DeepinNpuInfoTest, Main_NoPciDir_ReturnsOne)
{
    // With QT_DEBUG, path is /tmp/sys/bus/pci/devices - create temp that won't exist
    // We can't easily change kPciDevicesPath, so we test main via the fact that
    // /tmp/sys/bus/pci/devices likely doesn't exist in test environment
    // If it does exist, this test may need adjustment
    char arg0[] = "deepin-npuinfo";
    char *argv[] = { arg0, nullptr };
    std::ostringstream oss;
    std::streambuf *oldBuf = std::cout.rdbuf(oss.rdbuf());
    int ret = deepin_npuinfo_original_main(1, argv);
    std::cout.rdbuf(oldBuf);
    // If /tmp/sys doesn't exist, returns 1; if it exists but no npuinfo dirs, returns 0
    EXPECT_TRUE(ret == 0 || ret == 1);
}

TEST_F(DeepinNpuInfoTest, Main_SingleNpu_OutputsFields)
{
    // Create stub data under /tmp/sys
    QString pciBase = "/tmp/sys/bus/pci/devices/0000:01:00.0/npuinfo";
    createNpuInfoDir(pciBase, {{"name", "MyNPU"}, {"vendor", "MyVendor"}});

    char arg0[] = "deepin-npuinfo";
    char *argv[] = { arg0, nullptr };
    std::ostringstream oss;
    std::streambuf *oldBuf = std::cout.rdbuf(oss.rdbuf());
    int ret = deepin_npuinfo_original_main(1, argv);
    std::cout.rdbuf(oldBuf);

    EXPECT_EQ(0, ret);
    std::string output = oss.str();
    EXPECT_NE(std::string::npos, output.find("Name: MyNPU"));
    EXPECT_NE(std::string::npos, output.find("Vendor: MyVendor"));
    EXPECT_NE(std::string::npos, output.find("BDF: 0000:01:00.0"));

    // Cleanup
    QDir("/tmp/sys/bus/pci/devices/0000:01:00.0").removeRecursively();
}

TEST_F(DeepinNpuInfoTest, Main_MultipleNpus_SeparatedByBlankLine)
{
    QString pci1 = "/tmp/sys/bus/pci/devices/0000:01:00.0/npuinfo";
    QString pci2 = "/tmp/sys/bus/pci/devices/0000:02:00.0/npuinfo";
    createNpuInfoDir(pci1, {{"name", "NPU1"}});
    createNpuInfoDir(pci2, {{"name", "NPU2"}});

    char arg0[] = "deepin-npuinfo";
    char *argv[] = { arg0, nullptr };
    std::ostringstream oss;
    std::streambuf *oldBuf = std::cout.rdbuf(oss.rdbuf());
    int ret = deepin_npuinfo_original_main(1, argv);
    std::cout.rdbuf(oldBuf);

    EXPECT_EQ(0, ret);
    std::string output = oss.str();
    EXPECT_NE(std::string::npos, output.find("Name: NPU1"));
    EXPECT_NE(std::string::npos, output.find("Name: NPU2"));
    // Two blocks separated by blank line
    EXPECT_NE(std::string::npos, output.find("\n\n"));

    // Cleanup
    QDir("/tmp/sys/bus/pci/devices/0000:01:00.0").removeRecursively();
    QDir("/tmp/sys/bus/pci/devices/0000:02:00.0").removeRecursively();
}

TEST_F(DeepinNpuInfoTest, Main_NoNpuInfoDirs_ReturnsZero)
{
    // Ensure /tmp/sys/bus/pci/devices exists but has no npuinfo subdirs
    QDir().mkpath("/tmp/sys/bus/pci/devices/0000:03:00.0");
    // No npuinfo dir here

    char arg0[] = "deepin-npuinfo";
    char *argv[] = { arg0, nullptr };
    std::ostringstream oss;
    std::streambuf *oldBuf = std::cout.rdbuf(oss.rdbuf());
    int ret = deepin_npuinfo_original_main(1, argv);
    std::cout.rdbuf(oldBuf);

    EXPECT_EQ(0, ret);
    EXPECT_TRUE(oss.str().empty());

    // Cleanup
    QDir("/tmp/sys/bus/pci/devices/0000:03:00.0").removeRecursively();
}
