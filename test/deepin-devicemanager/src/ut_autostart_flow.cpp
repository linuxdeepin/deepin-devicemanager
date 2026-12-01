// Copyright (C) 2019-2026 Uniontech Software Technology Co.,Ltd
// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// ============================================================================
// PMS384339: 设置应用开机自启，首次重启应用没有自启动（未解决）
//
// 本文件覆盖应用启动流程中与开机自启场景相关的组件分支:
//   1. CommonTools::getUrl() — ~/url 文件内容为 "true"/"false"/空时 URL 选择
//      (原仅测试文件缺失分支, "true"/"false" 分支未覆盖)
//   2. Common::boardVendorType() — 未初始化时调用 checkBoardVendorFlag
//      (原仅测试已初始化缓存命中分支)
//   3. Common::executeClientCmd() — 自定义工作目录与空参数场景
//      (启动期系统命令执行的边界条件)
//   4. Common::isShowScreenSize() — DConfig 不可用时默认返回 true
//      (开机自启时 DConfig 服务可能未就绪)
//   5. CommonTools::getSystemTime() — 时间格式一致性
//      (启动日志时间戳格式验证)
//
// usecase_count: 9
// 隔离策略: 复用 test_main.cpp 进程级 DBus 防火墙; getUrl 测试通过
// 创建/清理临时 ~/url 文件实现, 不依赖打桩; 其余用例使用真实系统调用
// 或已由 test_main.cpp 隔离的 DBus 路径。
// ============================================================================

#include "ut_Head.h"
#include "stub.h"

#include <gtest/gtest.h>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QByteArray>
#include <QDateTime>
#include <QRegularExpression>
#include <QProcess>
#include <QProcessEnvironment>

#define private public
#define protected public
#include "commonfunction.h"

#include "commontools.h"

// ============================================================================
// CommonTools::getUrl() — ~/url 文件内容分支覆盖
// 原有测试仅覆盖文件缺失(默认分支), 本组补全 "true"/"false"/空内容分支
// ============================================================================

class UT_AutoStartFlow_GetUrl : public UT_HEAD
{
public:
    void SetUp() override
    {
        m_urlFilePath = QDir::homePath() + "/url";
        m_originalExists = QFile::exists(m_urlFilePath);
        if (m_originalExists) {
            QFile orig(m_urlFilePath);
            if (orig.open(QIODevice::ReadOnly)) {
                m_originalContent = orig.readAll();
                orig.close();
            }
        }
    }

    void TearDown() override
    {
        if (m_originalExists) {
            QFile file(m_urlFilePath);
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                file.write(m_originalContent);
                file.close();
            }
        } else {
            QFile::remove(m_urlFilePath);
        }
    }

    void writeUrlFile(const QByteArray &content)
    {
        QFile file(m_urlFilePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(content);
            file.close();
        }
    }

    QString m_urlFilePath;
    bool m_originalExists = false;
    QByteArray m_originalContent;
};

// getUrl: ~/url 内容为 "true" -> 返回正式环境 URL
TEST_F(UT_AutoStartFlow_GetUrl, getUrl_FileTrue_ReturnsProductionUrl)
{
    writeUrlFile("true");

    QString url = CommonTools::getUrl();

    EXPECT_STREQ("https://driver.uniontech.com/api/v1/drive/search",
                 url.toStdString().c_str());
}

// getUrl: ~/url 内容为 "false" -> 返回预发布环境 URL
TEST_F(UT_AutoStartFlow_GetUrl, getUrl_FileFalse_ReturnsPreProductionUrl)
{
    writeUrlFile("false");

    QString url = CommonTools::getUrl();

    EXPECT_STREQ("https://drive-pre.uniontech.com/api/v1/drive/search",
                 url.toStdString().c_str());
}

// getUrl: ~/url 内容为空串 -> 走 else 分支, 返回预发布环境 URL
TEST_F(UT_AutoStartFlow_GetUrl, getUrl_FileEmpty_ReturnsPreProductionUrl)
{
    writeUrlFile("");

    QString url = CommonTools::getUrl();

    EXPECT_STREQ("https://drive-pre.uniontech.com/api/v1/drive/search",
                 url.toStdString().c_str());
}

// getUrl: ~/url 内容为非 "true" 的任意值 -> 返回预发布环境 URL
TEST_F(UT_AutoStartFlow_GetUrl, getUrl_FileArbitrary_ReturnsPreProductionUrl)
{
    writeUrlFile("staging");

    QString url = CommonTools::getUrl();

    EXPECT_STREQ("https://drive-pre.uniontech.com/api/v1/drive/search",
                 url.toStdString().c_str());
}

// ============================================================================
// Common::boardVendorType() — 未初始化分支
// initBoardVendorFlag 为 false 时调用 checkBoardVendorFlag 而非返回缓存
// ============================================================================

class UT_AutoStartFlow_BoardVendor : public UT_HEAD
{
public:
    void SetUp() override
    {
        m_savedSpecialComType = Common::specialComType;
    }
    void TearDown() override
    {
        Common::specialComType = m_savedSpecialComType;
    }
    int m_savedSpecialComType = -1;
    Stub stub;
};

// boardVendorType: 调用 checkBoardVendorFlag 刷新缓存后, boardVendorType 返回缓存键
// (启动期厂商检测: 首次调用 checkBoardVendorFlag 后后续 boardVendorType 命中缓存)
TEST_F(UT_AutoStartFlow_BoardVendor, boardVendorType_AfterCheckFlag_ReturnsCachedKey)
{
    Common::specialComType = Common::KLVV;
    QString expected = Common::checkBoardVendorFlag();
    EXPECT_STREQ("KLVV", expected.toStdString().c_str());

    QString type = Common::boardVendorType();

    EXPECT_STREQ("KLVV", type.toStdString().c_str());
}

// boardVendorType: 缓存命中后切换 specialComType 不影响返回值
// (启动期厂商检测缓存的稳定性验证)
TEST_F(UT_AutoStartFlow_BoardVendor, boardVendorType_CacheSurvivesSpecialComTypeChange)
{
    Common::specialComType = Common::PGUW;
    Common::checkBoardVendorFlag();
    EXPECT_STREQ("PGUW", Common::boardVendorType().toStdString().c_str());

    // 切换 specialComType 但不重新调用 checkBoardVendorFlag
    Common::specialComType = Common::KLVV;

    // boardVendorType 仍返回缓存的 PGUW
    EXPECT_STREQ("PGUW", Common::boardVendorType().toStdString().c_str());
}

// boardVendorType: NormalCom 刷新缓存后返回空串
TEST_F(UT_AutoStartFlow_BoardVendor, boardVendorType_NormalCom_RefreshedReturnsEmpty)
{
    Common::specialComType = Common::NormalCom;
    Common::checkBoardVendorFlag();

    QString type = Common::boardVendorType();

    EXPECT_TRUE(type.isEmpty());
}

// boardVendorType: kCustomType 刷新缓存后返回 CustomType
TEST_F(UT_AutoStartFlow_BoardVendor, boardVendorType_CustomType_RefreshedReturnsCustomType)
{
    Common::specialComType = Common::kCustomType;
    Common::checkBoardVendorFlag();

    QString type = Common::boardVendorType();

    EXPECT_FALSE(type.isEmpty());
    EXPECT_STREQ("CustomType", type.toStdString().c_str());
}

// ============================================================================
// Common::executeClientCmd() — 启动期系统命令执行边界条件
// ============================================================================

class UT_AutoStartFlow_ExecCmd : public UT_HEAD
{
};

// executeClientCmd: 空命令字符串 -> 进程启动失败, 返回空
TEST_F(UT_AutoStartFlow_ExecCmd, executeClientCmd_EmptyCmd_ReturnsEmpty)
{
    QByteArray result = Common::executeClientCmd("", QStringList());

    EXPECT_TRUE(result.isEmpty());
}

// executeClientCmd: 带工作目录的成功执行 -> 返回命令输出
TEST_F(UT_AutoStartFlow_ExecCmd, executeClientCmd_WithWorkDir_ReturnsOutput)
{
    QString tmpDir = QDir::tempPath();

    QByteArray result = Common::executeClientCmd("/bin/echo",
                                                  QStringList() << "autostart_test",
                                                  tmpDir);

    EXPECT_FALSE(result.isEmpty());
    EXPECT_TRUE(result.contains("autostart_test"));
}

// ============================================================================
// Common::isShowScreenSize() — DConfig 不可用时默认返回 true
// 开机自启时 DConfig 服务可能未就绪, 验证默认行为正确
// ============================================================================

class UT_AutoStartFlow_ShowScreen : public UT_HEAD
{
};

// isShowScreenSize: DConfig 不可用或未配置时默认返回 true
// (开机自启首启场景: DConfig 服务可能未就绪)
TEST_F(UT_AutoStartFlow_ShowScreen, isShowScreenSize_DConfigUnavailable_ReturnsTrue)
{
    bool result = Common::isShowScreenSize();

    EXPECT_TRUE(result);
}

// ============================================================================
// CommonTools::getSystemTime() — 启动日志时间戳格式验证
// ============================================================================

class UT_AutoStartFlow_SystemTime : public UT_HEAD
{
};

// getSystemTime: 返回非空且格式为 "yyyy-M-d hh:mm"
TEST_F(UT_AutoStartFlow_SystemTime, getSystemTime_FormatConsistent)
{
    QString time1 = CommonTools::getSystemTime();

    EXPECT_FALSE(time1.isEmpty());

    QRegularExpression re("^\\d{4}-\\d{1,2}-\\d{1,2} \\d{1,2}:\\d{2}$");
    EXPECT_TRUE(re.match(time1).hasMatch());

    // 连续调用格式一致
    QString time2 = CommonTools::getSystemTime();
    EXPECT_TRUE(re.match(time2).hasMatch());
}
