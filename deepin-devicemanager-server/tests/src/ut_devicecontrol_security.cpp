// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>

#include <cstring>
#include <iostream>

#include <cups.h>

#include "stub.h"
#include "DriverDBusInterface.h"
#include "../src/EnableControl/EnableSqlManager.h"

#define private public
#include "../src/EnableControl/DBusEnableInterface.h"
#include "../src/WakeControl/WakeupUtils.h"
#undef private

static int g_serviceUidCalls = 0;
static int g_cupsCalls = 0;
static int g_authorizedPathCalls = 0;

static QDBusReply<uint> fakeServiceUidFailure(const QDBusConnectionInterface *, const QString &)
{
    ++g_serviceUidCalls;
    return QDBusReply<uint>(QDBusError(QDBusError::AccessDenied, QStringLiteral("injected failure")));
}

static bool fakeAuthorityFalse()
{
    return false;
}

static QString fakeAuthorizedPath(EnableSqlManager *, const QString &)
{
    ++g_authorizedPathCalls;
    return QStringLiteral("/devices/platform/test");
}

static const char *fakeCupsServer()
{
    ++g_cupsCalls;
    return nullptr;
}

static bool waitProcess(QProcess &process)
{
    QElapsedTimer timer;
    timer.start();
    while (process.state() != QProcess::NotRunning && timer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(5);
    }
    return process.state() == QProcess::NotRunning;
}

static QString callBus(const QString &service, const QString &path,
                       const QString &interface, const QString &method,
                       const QStringList &arguments)
{
    QProcess process;
    QStringList command;
    command << "--session" << "--print-reply" << "--dest=" + service
            << path << interface + "." + method << arguments;
    process.start(QStringLiteral("dbus-send"), command);
    EXPECT_TRUE(process.waitForStarted(5000));
    EXPECT_TRUE(waitProcess(process));
    return process.readAllStandardOutput() + process.readAllStandardError();
}

TEST(DeviceControlSecurity_UT, ConstructUriTerminatesLongPrinterName)
{
    DBusEnableInterface interface;
    char uri[1024];
    // base 为 25 字节，1000 字节 value 会超出缓冲区
    QByteArray name(1000, 'A');
    memset(uri, 0x41, sizeof(uri));

    interface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", name.constData());
    EXPECT_EQ(uri[sizeof(uri) - 1], '\0');
    EXPECT_LT(strlen(uri), sizeof(uri));

    char smallUri[8];
    interface.construct_uri(smallUri, sizeof(smallUri), "12345678", "ignored");
    EXPECT_EQ(smallUri[sizeof(smallUri) - 1], '\0');
}

TEST(DeviceControlSecurity_UT, ConstructUriReservesNulForEncodedTail)
{
    DBusEnableInterface interface;
    char uri[1024];
    memset(uri, 0x41, sizeof(uri));

    // 25 字节 base + 333 * "%23"(999 字节) = 1024，编码末位不能是半截 %X
    QByteArray name(333, '#');
    interface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", name.constData());

    EXPECT_LT(strlen(uri), sizeof(uri));
    const QByteArray result(uri);
    EXPECT_TRUE(result.endsWith("%23")) << result.right(8).constData();
}

TEST(DeviceControlSecurity_UT, ConstructUriHandlesNullInputs)
{
    DBusEnableInterface interface;
    char uri[8];

    memset(uri, 0x41, sizeof(uri));
    interface.construct_uri(uri, sizeof(uri), nullptr, "x");
    EXPECT_EQ(uri[0], '\0');

    memset(uri, 0x41, sizeof(uri));
    interface.construct_uri(uri, sizeof(uri), "x", nullptr);
    EXPECT_EQ(uri[0], '\0');
}

TEST(DeviceControlSecurity_UT, ConstructUriKeepsNormalPrinterName)
{
    DBusEnableInterface interface;
    char uri[1024];
    QByteArray expected("ipp://localhost/printers/My+Printer%23A");

    interface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", "My Printer#A");

    EXPECT_STREQ(uri, expected.constData());
}

TEST(DeviceControlSecurity_UT, WakeupPathRejectsTraversal)
{
    QString path;
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("/devices/platform/../../etc/shadow"), path));
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("../../etc/shadow"), path));
}

TEST(DeviceControlSecurity_UT, WakeupCanonicalPathMustStayInSysfs)
{
    EXPECT_TRUE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/sys/devices/pnp0/00:03/power/wakeup")));
    EXPECT_TRUE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/sys/class/input/input3/power/wakeup")));
    EXPECT_TRUE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/sys/bus/usb/devices/1-1/power/wakeup")));

    EXPECT_FALSE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/etc/passwd/power/wakeup")));
    EXPECT_FALSE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/tmp/evil/power/wakeup")));
    EXPECT_FALSE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/sys/devices/../../etc/power/wakeup")));
    EXPECT_FALSE(WakeupUtils::isSafeWakeupPath(QStringLiteral("/sys/devices/pnp0/00:03/power/wakeup2")));
    EXPECT_FALSE(WakeupUtils::isSafeWakeupPath(QString()));
}

TEST(DeviceControlSecurity_UT, WriteWakeupFileAcceptsRegularFile)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString target = directory.filePath(QStringLiteral("wakeup"));
    QFile targetFile(target);
    ASSERT_TRUE(targetFile.open(QIODevice::WriteOnly));
    ASSERT_EQ(targetFile.write("enabled"), 7);
    targetFile.close();

    EXPECT_TRUE(WakeupUtils::writeWakeupFile(target, false));
    ASSERT_TRUE(targetFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(targetFile.readAll(), QByteArray("disabled"));
}

TEST(DeviceControlSecurity_UT, WriteWakeupFileRejectsSymlink)
{
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString target = directory.filePath(QStringLiteral("target"));
    QFile targetFile(target);
    ASSERT_TRUE(targetFile.open(QIODevice::WriteOnly));
    ASSERT_EQ(targetFile.write("original"), 8);
    targetFile.close();

    const QString link = directory.filePath(QStringLiteral("wakeup"));
    ASSERT_TRUE(QFile::link(target, link));
    EXPECT_FALSE(WakeupUtils::writeWakeupFile(link, true));

    ASSERT_TRUE(targetFile.open(QIODevice::ReadOnly));
    EXPECT_EQ(targetFile.readAll(), QByteArray("original"));
}

TEST(DeviceControlSecurity_UT, EnablePrinterDeniedWhenServiceUidFails)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty()) {
#if defined(GTEST_SKIP)
        GTEST_SKIP() << "Run with dbus-run-session to test D-Bus authorization";
#else
        RecordProperty("skipped", "true");
        std::cerr << "[ WARN ] skipped: run with dbus-run-session to test D-Bus authorization"
                  << std::endl;
        return;
#endif
    }

    const QString service = QStringLiteral("com.test.devicemanager.enable");
    ASSERT_TRUE(bus.registerService(service));
    DBusEnableInterface interface;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/enable"), &interface,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    g_cupsCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
             ADDR(QDBusConnectionInterface, serviceUid), fakeServiceUidFailure);
    stub.set(static_cast<bool (*)()>(ADDR(DriverDBusInterface, authority)), fakeAuthorityFalse);
    stub.set(static_cast<const char *(*)()>(cupsServer), fakeCupsServer);

    const QString output = callBus(service, QStringLiteral("/test/enable"),
                                   QStringLiteral("com.deepin.enablemanager"),
                                   QStringLiteral("enablePrinter"),
                                   QStringList() << QStringLiteral("string:printer")
                                                 << QStringLiteral("string:test")
                                                 << QStringLiteral("string:/tmp/test")
                                                 << QStringLiteral("boolean:false"));

    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_cupsCalls, 0);
    EXPECT_TRUE(output.contains(QStringLiteral("boolean false"))) << output.toStdString();
    bus.unregisterObject(QStringLiteral("/test/enable"));
    bus.unregisterService(service);
}

TEST(DeviceControlSecurity_UT, EnableDeniedWhenServiceUidFails)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty()) {
#if defined(GTEST_SKIP)
        GTEST_SKIP() << "Run with dbus-run-session to test D-Bus authorization";
#else
        RecordProperty("skipped", "true");
        std::cerr << "[ WARN ] skipped: run with dbus-run-session to test D-Bus authorization"
                  << std::endl;
        return;
#endif
    }

    const QString service = QStringLiteral("com.test.devicemanager.enable.device");
    ASSERT_TRUE(bus.registerService(service));
    DBusEnableInterface interface;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/enable/device"), &interface,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    g_authorizedPathCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
             ADDR(QDBusConnectionInterface, serviceUid), fakeServiceUidFailure);
    stub.set(static_cast<bool (*)()>(ADDR(DriverDBusInterface, authority)), fakeAuthorityFalse);
    stub.set(static_cast<QString (EnableSqlManager::*)(const QString &)>(
                 ADDR(EnableSqlManager, authorizedPath)), fakeAuthorizedPath);

    const QString output = callBus(service, QStringLiteral("/test/enable/device"),
                                   QStringLiteral("com.deepin.enablemanager"),
                                   QStringLiteral("enable"),
                                   QStringList() << QStringLiteral("string:usb")
                                                 << QStringLiteral("string:device")
                                                 << QStringLiteral("string:/tmp/test")
                                                 << QStringLiteral("string:unique")
                                                 << QStringLiteral("boolean:true")
                                                 << QStringLiteral("string:"));

    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_authorizedPathCalls, 0);
    EXPECT_TRUE(output.contains(QStringLiteral("boolean false"))) << output.toStdString();
    bus.unregisterObject(QStringLiteral("/test/enable/device"));
    bus.unregisterService(service);
}
