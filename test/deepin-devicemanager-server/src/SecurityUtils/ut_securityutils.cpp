// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#define private public
#define protected public

#include "securityutils.h"

#undef private
#undef protected

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

class SecurityUtilsTest : public ::testing::Test
{
public:
    void SetUp() override {}
    void TearDown() override {}
};

// isValidModName

TEST_F(SecurityUtilsTest, isValidModName_validName_returnsTrue)
{
    // Arrange
    QString modName = "e1000e";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_TRUE(result);
    EXPECT_EQ(result, true);
}

TEST_F(SecurityUtilsTest, isValidModName_validWithUnderscoreDash_returnsTrue)
{
    // Arrange
    QString modName = "my_module-1";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_TRUE(result);
    EXPECT_EQ(result, true);
}

TEST_F(SecurityUtilsTest, isValidModName_emptyInput_returnsFalse)
{
    // Arrange
    QString modName = "";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_NE(result, true);
}

TEST_F(SecurityUtilsTest, isValidModName_withSlash_returnsFalse)
{
    // Arrange
    QString modName = "evil/../module";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(modName.contains("/"), true);
}

TEST_F(SecurityUtilsTest, isValidModName_withDot_returnsFalse)
{
    // Arrange
    QString modName = "module.ko";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(modName.contains("."), true);
}

TEST_F(SecurityUtilsTest, isValidModName_withSpace_returnsFalse)
{
    // Arrange
    QString modName = "my module";

    // Act
    bool result = isValidModName(modName);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(modName.contains(" "), true);
}

// isPathWithinDirectory

TEST_F(SecurityUtilsTest, isPathWithinDirectory_insideDir_returnsTrue)
{
    // Arrange
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    QString filePath = tmpDir.path() + "/subdir/file.txt";
    QDir().mkpath(tmpDir.path() + "/subdir");
    QFile f(filePath);
    f.open(QIODevice::WriteOnly);
    f.close();

    // Act
    bool result = isPathWithinDirectory(filePath, tmpDir.path());

    // Assert
    EXPECT_TRUE(result);
    EXPECT_EQ(result, true);
}

TEST_F(SecurityUtilsTest, isPathWithinDirectory_outsideDir_returnsFalse)
{
    // Arrange
    QTemporaryDir tmpDir1;
    QTemporaryDir tmpDir2;
    ASSERT_TRUE(tmpDir1.isValid() && tmpDir2.isValid());
    QString filePath = tmpDir2.path() + "/file.txt";
    QFile f(filePath);
    f.open(QIODevice::WriteOnly);
    f.close();

    // Act
    bool result = isPathWithinDirectory(filePath, tmpDir1.path());

    // Assert
    EXPECT_FALSE(result);
    EXPECT_NE(result, true);
}

TEST_F(SecurityUtilsTest, isPathWithinDirectory_emptyPath_returnsFalse)
{
    // Arrange
    QString filePath = "";
    QString baseDir = QDir::tempPath();

    // Act
    bool result = isPathWithinDirectory(filePath, baseDir);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(filePath.isEmpty(), true);
}

TEST_F(SecurityUtilsTest, isPathWithinDirectory_emptyBaseDir_returnsFalse)
{
    // Arrange
    QString filePath = QDir::tempPath() + "/file.txt";
    QString baseDir = "";

    // Act
    bool result = isPathWithinDirectory(filePath, baseDir);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(baseDir.isEmpty(), true);
}

TEST_F(SecurityUtilsTest, isPathWithinDirectory_nonexistentPath_returnsFalse)
{
    // Arrange
    QString filePath = "/nonexistent/path/file.txt";
    QString baseDir = QDir::tempPath();

    // Act
    bool result = isPathWithinDirectory(filePath, baseDir);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_NE(result, true);
}

// isSafeSysfsPath

TEST_F(SecurityUtilsTest, isSafeSysfsPath_validDevicesPath_returnsTrue)
{
    // Arrange
    QString path = "/devices/pci0000:00/0000:00:01.0";

    // Act
    bool result = isSafeSysfsPath(path);

    // Assert
    EXPECT_TRUE(result);
    EXPECT_EQ(path.contains(".."), false);
}

TEST_F(SecurityUtilsTest, isSafeSysfsPath_withDotDot_returnsFalse)
{
    // Arrange
    QString path = "/devices/../../etc/passwd";

    // Act
    bool result = isSafeSysfsPath(path);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(path.contains(".."), true);
}

TEST_F(SecurityUtilsTest, isSafeSysfsPath_emptyInput_returnsFalse)
{
    // Arrange
    QString path = "";

    // Act
    bool result = isSafeSysfsPath(path);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(path.isEmpty(), true);
}

/*
 * 禁用设备会被内核从 sysfs 移除，目录不存在；
 * 启用操作正是针对这类不存在的路径恢复设备，必须校验通过。
 * 回归：BUG - canonicalFilePath() 对不存在的路径返回空，
 * 导致 removeEnable 启用分支永远被 "unsafe sysfs path rejected" 拒绝。
 */
TEST_F(SecurityUtilsTest, isSafeSysfsPath_disabledDevicePathNotExists_returnsTrue)
{
    // Arrange：一个格式合法但当前不存在的 PCI 设备路径
    QString path = "/devices/pci0000:00/0000:00:1f.99";

    // Precondition：确保该路径确实不存在，测试才有意义
    ASSERT_FALSE(QFileInfo::exists(QStringLiteral("/sys") + path));

    // Act
    bool result = isSafeSysfsPath(path);

    // Assert
    EXPECT_TRUE(result);
}

TEST_F(SecurityUtilsTest, isSafeSysfsPath_relativePath_returnsFalse)
{
    // Arrange：不以 / 开头的相对路径，拼接后会逃逸出 /sys 语义
    QString path = "devices/pci0000:00/0000:00:1f.3";

    // Act
    bool result = isSafeSysfsPath(path);

    // Assert
    EXPECT_FALSE(result);
}

// validateModNameForInstall

TEST_F(SecurityUtilsTest, validateModNameForInstall_validName_returnsTrueNoError)
{
    // Arrange
    QString modName = "e1000e";
    QString kernelRelease = "5.10.0-amd64-desktop";
    QString errMsg;

    // Act
    bool result = validateModNameForInstall(modName, kernelRelease, errMsg);

    // Assert
    EXPECT_TRUE(result);
    EXPECT_EQ(errMsg.isEmpty(), true);
}

TEST_F(SecurityUtilsTest, validateModNameForInstall_invalidModName_returnsFalseWithError)
{
    // Arrange
    QString modName = "../evil";
    QString kernelRelease = "5.10.0-amd64-desktop";
    QString errMsg;

    // Act
    bool result = validateModNameForInstall(modName, kernelRelease, errMsg);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(errMsg.isEmpty(), false);
}

TEST_F(SecurityUtilsTest, validateModNameForInstall_traversalModName_returnsFalse)
{
    // Arrange
    QString modName = "mod/../../../etc";
    QString kernelRelease = "5.10.0-amd64-desktop";
    QString errMsg;

    // Act
    bool result = validateModNameForInstall(modName, kernelRelease, errMsg);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(modName.contains("/"), true);
}

TEST_F(SecurityUtilsTest, validateModNameForInstall_emptyModName_returnsFalseWithError)
{
    // Arrange
    QString modName = "";
    QString kernelRelease = "5.10.0-amd64-desktop";
    QString errMsg;

    // Act
    bool result = validateModNameForInstall(modName, kernelRelease, errMsg);

    // Assert
    EXPECT_FALSE(result);
    EXPECT_EQ(errMsg.isEmpty(), false);
    EXPECT_EQ(modName.isEmpty(), true);
}

// isValidPackageName

TEST_F(SecurityUtilsTest, isValidPackageName_validName_returnsTrue)
{
    EXPECT_TRUE(isValidPackageName("bash"));
    EXPECT_TRUE(isValidPackageName("libc6"));
    EXPECT_TRUE(isValidPackageName("pkg:amd64"));
    EXPECT_TRUE(isValidPackageName("a+b.c-d"));
}

TEST_F(SecurityUtilsTest, isValidPackageName_leadingDash_returnsFalse)
{
    // 前导 '-' 会被 dpkg/apt 当作命令选项，必须拒绝
    EXPECT_FALSE(isValidPackageName("-rf"));
    EXPECT_FALSE(isValidPackageName("--help"));
}

TEST_F(SecurityUtilsTest, isValidPackageName_injectionChars_returnsFalse)
{
    EXPECT_FALSE(isValidPackageName("a;rm -rf /"));
    EXPECT_FALSE(isValidPackageName("a|b"));
    EXPECT_FALSE(isValidPackageName("a b"));
}

TEST_F(SecurityUtilsTest, isValidPackageName_trailingNewline_returnsFalse)
{
    // ^...$ 会放过结尾换行，\A...\z 必须拒绝
    EXPECT_FALSE(isValidPackageName("bash\n"));
}

TEST_F(SecurityUtilsTest, isValidPackageName_emptyInput_returnsFalse)
{
    EXPECT_FALSE(isValidPackageName(""));
}

// isValidPackageVersion

TEST_F(SecurityUtilsTest, isValidPackageVersion_validVersion_returnsTrue)
{
    EXPECT_TRUE(isValidPackageVersion("1.0.2"));
    EXPECT_TRUE(isValidPackageVersion("1:2.0~rc1-1"));
}

TEST_F(SecurityUtilsTest, isValidPackageVersion_leadingDash_returnsFalse)
{
    // 版本号不允许以 '-' 开头，避免未来改为独立参数时被当作选项
    EXPECT_FALSE(isValidPackageVersion("-1.0"));
    EXPECT_FALSE(isValidPackageVersion("-rf"));
}

TEST_F(SecurityUtilsTest, isValidPackageVersion_invalidChars_returnsFalse)
{
    EXPECT_FALSE(isValidPackageVersion("1.0 beta"));
    EXPECT_FALSE(isValidPackageVersion("1.0\n"));
    EXPECT_FALSE(isValidPackageVersion(""));
}

TEST_F(SecurityUtilsTest, isValidPackageVersion_tooLong_returnsFalse)
{
    EXPECT_FALSE(isValidPackageVersion(QString(129, QLatin1Char('1'))));
}

// isRegularFile

TEST_F(SecurityUtilsTest, isRegularFile_regularFile_returnsTrue)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString path = dir.filePath("test.deb");
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write("x");
    f.close();

    EXPECT_TRUE(isRegularFile(path));
}

TEST_F(SecurityUtilsTest, isRegularFile_directory_returnsFalse)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());

    EXPECT_FALSE(isRegularFile(dir.path()));
}

TEST_F(SecurityUtilsTest, isRegularFile_nonexistent_returnsFalse)
{
    EXPECT_FALSE(isRegularFile("/tmp/definitely-not-exists-9f3a2b"));
}

TEST_F(SecurityUtilsTest, isRegularFile_emptyInput_returnsFalse)
{
    EXPECT_FALSE(isRegularFile(""));
}

// isSafeSysfsPath — 设备子树白名单

TEST_F(SecurityUtilsTest, isSafeSysfsPath_nonDeviceSubtree_returnsFalse)
{
    // /sys/kernel、/sys/fs 等非设备子树必须拒绝
    EXPECT_FALSE(isSafeSysfsPath("/kernel/notes"));
    EXPECT_FALSE(isSafeSysfsPath("/fs/cgroup"));
    EXPECT_FALSE(isSafeSysfsPath("/firmware/dmi"));
}

TEST_F(SecurityUtilsTest, isSafeSysfsPath_controlChar_returnsFalse)
{
    EXPECT_FALSE(isSafeSysfsPath("/devices/a\nb"));
    EXPECT_FALSE(isSafeSysfsPath("/devices/a\tb"));
}

TEST_F(SecurityUtilsTest, isSafeSysfsPath_tooLong_returnsFalse)
{
    EXPECT_FALSE(isSafeSysfsPath("/devices/" + QString(5000, QLatin1Char('a'))));
}
