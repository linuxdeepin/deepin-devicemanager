// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
// DeviceControl 安全回归测试：
// - construct_uri 缓冲区终止
// - wakeupPath 路径穿越校验
// - writeWakeupFile 符号链接防护
// - serviceUid 查询失败时鉴权 fail-closed

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusError>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QThread>

#include <cstring>

#include "stub.h"

#define private public
#define protected public
#include "../src/EnableControl/DBusEnableInterface.h"
#include "../src/WakeControl/DBusWakeupInterface.h"
#include "../src/WakeControl/WakeupUtils.h"
#undef private
#undef protected

static int g_serviceUidCalls = 0;

// 与 QDBusConnectionInterface::serviceUid(const QString&) const 的 ABI 一致：
// 返回非平凡类型时使用隐藏返回值指针，隐含的 this 成为第一个显式参数。
static QDBusReply<uint> fakeServiceUid(const QDBusConnectionInterface *, const QString &)
{
    ++g_serviceUidCalls;
    return QDBusReply<uint>(QDBusMessage::createError(QDBusError::AccessDenied,
                                                      QStringLiteral("injected failure")));
}

static bool waitProcess(QProcess &p, int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (p.state() != QProcess::NotRunning && t.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(5);
    }
    return p.state() == QProcess::NotRunning;
}

static QString callBus(const QString &service, const QString &path,
                       const QString &iface, const QString &method,
                       const QStringList &args)
{
    QProcess p;
    QStringList cmd;
    cmd << "--session" << "--print-reply" << "--dest=" + service
        << path << iface + "." + method;
    cmd << args;
    p.start(QStringLiteral("dbus-send"), cmd);
    EXPECT_TRUE(p.waitForStarted(5000));
    EXPECT_TRUE(waitProcess(p, 8000));
    return p.readAllStandardOutput() + p.readAllStandardError();
}

TEST(DeviceControlSecurity_UT, ConstructUriTerminatesOnOverflow)
{
    DBusEnableInterface iface;
    const size_t bufLen = 1024;
    char uri[bufLen];
    memset(uri, 0x41, sizeof(uri));

    QByteArray name(999, 'A');
    iface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", name.constData());
    EXPECT_EQ(uri[bufLen - 1], '\0');
    EXPECT_LT(strlen(uri), bufLen);

    QByteArray escapedName(400, '#');
    memset(uri, 0x42, sizeof(uri));
    iface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", escapedName.constData());
    EXPECT_EQ(uri[bufLen - 1], '\0');
    EXPECT_LT(strlen(uri), bufLen);
}

TEST(DeviceControlSecurity_UT, WakeupPathRejectsTraversal)
{
    QString out;
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("/devices/platform/../etc/x"), out));
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("../../etc/passwd"), out));
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("/devices/../../etc/passwd"), out));
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("/proc/self/x"), out));
    EXPECT_TRUE(out.isEmpty());
}

TEST(DeviceControlSecurity_UT, WriteWakeupFileRejectsSymlink)
{
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString target = dir.filePath(QStringLiteral("wakeup_target"));
    QFile f(target);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write("original");
    f.close();

    const QString link = dir.filePath(QStringLiteral("wakeup_link"));
    ASSERT_TRUE(QFile::link(target, link));

    // 符号链接必须被 O_NOFOLLOW 拒绝，且不修改目标文件
    EXPECT_FALSE(WakeupUtils::writeWakeupFile(link, true));
    QFile check(target);
    ASSERT_TRUE(check.open(QIODevice::ReadOnly));
    EXPECT_EQ(check.readAll(), QByteArray("original"));
}

TEST(DeviceControlSecurity_UT, EnablePrinterDeniedWhenServiceUidQueryFails)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty())
        return; // 无会话总线时跳过（可用 dbus-run-session 执行）

    const QString service = QStringLiteral("com.test.dm.failopen.enable");
    ASSERT_TRUE(bus.registerService(service));
    DBusEnableInterface enable;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/enable"), &enable,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
                 ADDR(QDBusConnectionInterface, serviceUid),
             fakeServiceUid);

    QString out = callBus(service, QStringLiteral("/test/enable"),
                          QStringLiteral("com.deepin.enablemanager"),
                          QStringLiteral("enablePrinter"),
                          QStringList() << QStringLiteral("string:printer")
                                        << QStringLiteral("string:test")
                                        << QStringLiteral("string:/tmp/x")
                                        << QStringLiteral("boolean:false"));

    EXPECT_GE(g_serviceUidCalls, 1) << "serviceUid 桩未被调用，测试无效";
    EXPECT_TRUE(out.contains(QStringLiteral("boolean false")))
        << "UID 查询失败时未拒绝: " << out.toStdString();
}

TEST(DeviceControlSecurity_UT, WakeupDeniedWhenServiceUidQueryFails)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty())
        return;

    const QString service = QStringLiteral("com.test.dm.failopen.wakeup");
    ASSERT_TRUE(bus.registerService(service));
    DBusWakeupInterface wakeup;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/wakeup"), &wakeup,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
                 ADDR(QDBusConnectionInterface, serviceUid),
             fakeServiceUid);

    QString out = callBus(service, QStringLiteral("/test/wakeup"),
                          QStringLiteral("com.deepin.wakeupmanager"),
                          QStringLiteral("setWakeupMachine"),
                          QStringList() << QStringLiteral("string:probe")
                                        << QStringLiteral("string:/devices/platform/rtc_cmos/probe")
                                        << QStringLiteral("boolean:true"));

    EXPECT_GE(g_serviceUidCalls, 1) << "serviceUid 桩未被调用，测试无效";
    EXPECT_TRUE(out.contains(QStringLiteral("boolean false")))
        << "UID 查询失败时未拒绝: " << out.toStdString();
}
