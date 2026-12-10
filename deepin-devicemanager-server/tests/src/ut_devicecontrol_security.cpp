// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>

#include <cstring>

#include <cups.h>
#include <polkit-qt5-1/PolkitQt1/Authority>

#include "stub.h"

#define private public
#include "../src/EnableControl/DBusEnableInterface.h"
#include "../src/WakeControl/DBusWakeupInterface.h"
#include "../src/WakeControl/WakeupUtils.h"
#include "../src/EnableControl/SysfsUtils.h"
#include "../src/EnableControl/EnableSqlManager.h"
#include "../src/LoadInfo/DeviceInfoManager.h"
#undef private

static int g_serviceUidCalls = 0;
static int g_polkitCalls = 0;
static int g_cupsCalls = 0;
static int g_wakeupPathCalls = 0;
static int g_networkCalls = 0;
static QString g_polkitSubject;
static QString g_polkitAction;
static QStringList g_sysfsWrites;
static QString g_storedPath;
static bool g_authorizedExists = true;
static bool g_deviceExists = false;

static QString fakeCanonicalDevicePath(const QString &path)
{
    return QStringLiteral("/sys") + path;
}

static bool fakeWriteDeviceAttribute(const QString &path, const QString &attribute,
                                     const char *value)
{
    g_sysfsWrites.append(path + QLatin1Char('/') + attribute + QLatin1Char('=') + value);
    return true;
}

static QString fakeAuthorizedPath(EnableSqlManager *, const QString &)
{
    return g_storedPath;
}

static bool fakeFileExists(const QString &path)
{
    return path.endsWith(QStringLiteral("/authorized")) && g_authorizedExists;
}

static void fakeInsertAuthorized(EnableSqlManager *, const QString &,
                                 const QString &, const QString &, const QString &, bool,
                                 const QString &)
{
}

static void fakeRemoveAuthorized(EnableSqlManager *, const QString &)
{
}

static void fakeInsertRemove(EnableSqlManager *, const QString &,
                             const QString &, const QString &, const QString &, const QString &)
{
}

static void fakeRemoveFromRemoveTable(EnableSqlManager *, const QString &)
{
}

static void fakeRemovePathList(EnableSqlManager *, QStringList &paths)
{
    paths.clear();
}

static bool fakeIsPathExisted(DeviceInfoManager *, const QString &)
{
    return g_deviceExists;
}

static bool fakeCheckAuthorization(DBusEnableInterface *)
{
    return true;
}

static QDBusReply<uint> fakeServiceUidFailure(const QDBusConnectionInterface *, const QString &)
{
    ++g_serviceUidCalls;
    return QDBusReply<uint>(QDBusError(QDBusError::AccessDenied, QStringLiteral("injected failure")));
}

static PolkitQt1::Authority::Result fakePolkitCheck(PolkitQt1::Authority *,
        const QString &action, const PolkitQt1::Subject &subject, PolkitQt1::Authority::AuthorizationFlags)
{
    ++g_polkitCalls;
    g_polkitAction = action;
    g_polkitSubject = subject.toString();
    return PolkitQt1::Authority::No;
}

static QDBusReply<uint> fakeServiceUidUser(const QDBusConnectionInterface *, const QString &sender)
{
    ++g_serviceUidCalls;
    QDBusInterface daemon(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/"),
                          QStringLiteral("org.freedesktop.DBus"),
                          QDBusConnection::sessionBus());
    return daemon.call(QStringLiteral("GetConnectionUnixUser"), sender);
}

static const char *fakeCupsServer()
{
    ++g_cupsCalls;
    return nullptr;
}

static bool fakeWakeupPath(const QString &, QString &)
{
    ++g_wakeupPathCalls;
    return false;
}

static bool fakeSetWakeOnLan(const QString &, bool)
{
    ++g_networkCalls;
    return false;
}

static WakeupUtils::EthStatus fakeWakeOnLanIsOpen(const QString &)
{
    ++g_networkCalls;
    return WakeupUtils::ES_IOCTL_ERROR;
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
    QByteArray name(999, 'A');
    memset(uri, 0x41, sizeof(uri));

    interface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", name.constData());
    EXPECT_EQ(uri[sizeof(uri) - 1], '\0');
    EXPECT_LT(strlen(uri), sizeof(uri));

    char smallUri[8];
    interface.construct_uri(smallUri, sizeof(smallUri), "12345678", "ignored");
    EXPECT_EQ(smallUri[sizeof(smallUri) - 1], '\0');
}

TEST(DeviceControlSecurity_UT, ConstructUriKeepsNormalPrinterName)
{
    DBusEnableInterface interface;
    char uri[1024];
    QByteArray expected("ipp://localhost/printers/My+Printer%23A");

    interface.construct_uri(uri, sizeof(uri), "ipp://localhost/printers/", "My Printer#A");

    EXPECT_STREQ(uri, expected.constData());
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

TEST(DeviceControlSecurity_UT, SysfsRejectsTraversalAndAttributeEscape)
{
    DBusEnableInterface interface;
    EXPECT_FALSE(interface.isSafeSysfsPath(QStringLiteral("/devices/platform/../../etc")));
    EXPECT_FALSE(interface.writeSysfs(QStringLiteral("/sys/devices/../../etc/shadow"), "1"));
    EXPECT_FALSE(SysfsUtils::writeDeviceAttribute(QStringLiteral("/devices/platform"),
                                                  QStringLiteral("../authorized"), "1"));
    EXPECT_FALSE(SysfsUtils::writeDeviceAttribute(QStringLiteral("/tmp"), QStringLiteral("authorized"), "1"));
}

TEST(DeviceControlSecurity_UT, EnableKeepsRelativeSysfsPathForAuthorizedWrite)
{
    DBusEnableInterface interface;
    g_storedPath = QStringLiteral("/devices/platform/usb1/1-1");
    g_authorizedExists = true;
    g_sysfsWrites.clear();

    Stub stub;
    stub.set((bool (DBusEnableInterface::*)())ADDR(DBusEnableInterface, checkAuthorization),
             fakeCheckAuthorization);
    stub.set(static_cast<QString (*)(const QString &)>(SysfsUtils::canonicalDevicePath),
             fakeCanonicalDevicePath);
    stub.set(static_cast<bool (*)(const QString &, const QString &, const char *)>(
                 SysfsUtils::writeDeviceAttribute), fakeWriteDeviceAttribute);
    stub.set(static_cast<QString (EnableSqlManager::*)(const QString &)>(
                 ADDR(EnableSqlManager, authorizedPath)), fakeAuthorizedPath);
    stub.set(static_cast<bool (*)(const QString &)>(QFile::exists), fakeFileExists);
    stub.set((void (EnableSqlManager::*)(const QString &, const QString &, const QString &,
              const QString &, bool, const QString &))ADDR(EnableSqlManager, insertDataToAuthorizedTable),
             fakeInsertAuthorized);
    stub.set((void (EnableSqlManager::*)(const QString &))ADDR(EnableSqlManager, removeDataFromAuthorizedTable),
             fakeRemoveAuthorized);

    EXPECT_TRUE(interface.enable(QStringLiteral("usb"), QStringLiteral("device"),
                                 g_storedPath, QStringLiteral("unique"), true));

    const QString device = QStringLiteral("/devices/platform/usb1/1-0");
    const QString parent = QStringLiteral("/devices/platform/usb1");
    ASSERT_EQ(g_sysfsWrites.size(), 3);
    EXPECT_EQ(g_sysfsWrites.at(0), device + QStringLiteral("/authorized=1"));
    EXPECT_EQ(g_sysfsWrites.at(1), parent + QStringLiteral("/authorized=0"));
    EXPECT_EQ(g_sysfsWrites.at(2), parent + QStringLiteral("/authorized=1"));
    for (const QString &write : g_sysfsWrites)
        EXPECT_FALSE(write.startsWith(QStringLiteral("/sys/"))) << write.toStdString();
}

TEST(DeviceControlSecurity_UT, EnableKeepsRelativeSysfsPathForRemoveWrite)
{
    DBusEnableInterface interface;
    g_storedPath = QStringLiteral("/devices/platform/test");
    g_authorizedExists = false;
    g_deviceExists = true;
    g_sysfsWrites.clear();

    Stub stub;
    stub.set((bool (DBusEnableInterface::*)())ADDR(DBusEnableInterface, checkAuthorization),
             fakeCheckAuthorization);
    stub.set(static_cast<QString (*)(const QString &)>(SysfsUtils::canonicalDevicePath),
             fakeCanonicalDevicePath);
    stub.set(static_cast<bool (*)(const QString &, const QString &, const char *)>(
                 SysfsUtils::writeDeviceAttribute), fakeWriteDeviceAttribute);
    stub.set(static_cast<QString (EnableSqlManager::*)(const QString &)>(
                 ADDR(EnableSqlManager, authorizedPath)), fakeAuthorizedPath);
    stub.set(static_cast<bool (*)(const QString &)>(QFile::exists), fakeFileExists);
    stub.set((void (EnableSqlManager::*)(const QString &))ADDR(EnableSqlManager, removeDateFromRemoveTable),
             fakeRemoveFromRemoveTable);
    stub.set((void (EnableSqlManager::*)(QStringList &))ADDR(EnableSqlManager, removePathList),
             fakeRemovePathList);
    stub.set((void (EnableSqlManager::*)(const QString &, const QString &, const QString &,
              const QString &, const QString &))ADDR(EnableSqlManager, insertDataToRemoveTable),
             fakeInsertRemove);
    stub.set((bool (DeviceInfoManager::*)(const QString &))ADDR(DeviceInfoManager, isPathExisted),
             fakeIsPathExisted);

    EXPECT_TRUE(interface.enable(QStringLiteral("usb"), QStringLiteral("device"),
                                 g_storedPath, QStringLiteral("unique"), false));
    ASSERT_EQ(g_sysfsWrites.size(), 1);
    EXPECT_EQ(g_sysfsWrites.at(0), QStringLiteral("/devices/platform/test/remove=1"));

    g_deviceExists = true;
    EXPECT_TRUE(interface.enable(QStringLiteral("usb"), QStringLiteral("device"),
                                 g_storedPath, QStringLiteral("unique"), true));
    ASSERT_EQ(g_sysfsWrites.size(), 3);
    EXPECT_EQ(g_sysfsWrites.at(1), QStringLiteral("/bus/pci/rescan=1"));
    EXPECT_EQ(g_sysfsWrites.at(2), QStringLiteral("/devices/platform/test/reset=1"));
}

TEST(DeviceControlSecurity_UT, WakeupPathRejectsTraversal)
{
    QString path;
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("/devices/platform/../../etc/shadow"), path));
    EXPECT_FALSE(WakeupUtils::wakeupPath(QStringLiteral("../../etc/shadow"), path));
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
    g_polkitCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
             ADDR(QDBusConnectionInterface, serviceUid), fakeServiceUidFailure);
    stub.set((PolkitQt1::Authority::Result (PolkitQt1::Authority::*)(const QString &,
              const PolkitQt1::Subject &, PolkitQt1::Authority::AuthorizationFlags))
             ADDR(PolkitQt1::Authority, checkAuthorizationSync), fakePolkitCheck);
    g_cupsCalls = 0;
    stub.set(static_cast<const char *(*)()>(cupsServer), fakeCupsServer);

    const QString output = callBus(service, QStringLiteral("/test/enable"),
                                   QStringLiteral("com.deepin.enablemanager"),
                                   QStringLiteral("enablePrinter"),
                                   QStringList() << QStringLiteral("string:printer")
                                                 << QStringLiteral("string:test")
                                                 << QStringLiteral("string:/tmp/test")
                                                 << QStringLiteral("boolean:false"));

    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_polkitCalls, 0);
    EXPECT_EQ(g_cupsCalls, 0);
    EXPECT_TRUE(output.contains(QStringLiteral("boolean false"))) << output.toStdString();
    bus.unregisterObject(QStringLiteral("/test/enable"));
    bus.unregisterService(service);
}

TEST(DeviceControlSecurity_UT, PolkitUsesActualCallerAndReadAction)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty()) {
#if defined(GTEST_SKIP)
        GTEST_SKIP() << "Run with dbus-run-session to test D-Bus authorization";
#else
        return;
#endif
    }

    const QString service = QStringLiteral("com.test.devicemanager.wakeup");
    ASSERT_TRUE(bus.registerService(service));
    DBusWakeupInterface interface;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/wakeup"), &interface,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    g_polkitCalls = 0;
    g_polkitSubject.clear();
    g_polkitAction.clear();
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
             ADDR(QDBusConnectionInterface, serviceUid), fakeServiceUidUser);
    stub.set((PolkitQt1::Authority::Result (PolkitQt1::Authority::*)(const QString &,
              const PolkitQt1::Subject &, PolkitQt1::Authority::AuthorizationFlags))
             ADDR(PolkitQt1::Authority, checkAuthorizationSync), fakePolkitCheck);
    g_networkCalls = 0;
    stub.set(static_cast<WakeupUtils::EthStatus (*)(const QString &)>(WakeupUtils::wakeOnLanIsOpen),
             fakeWakeOnLanIsOpen);

    const QString output = callBus(service, QStringLiteral("/test/wakeup"),
                                   QStringLiteral("com.deepin.wakeupmanager"),
                                   QStringLiteral("isNetworkWakeup"),
                                   QStringList() << QStringLiteral("string:test"));

    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_polkitCalls, 1);
    EXPECT_TRUE(g_polkitSubject.startsWith(QStringLiteral("system-bus-name::1."))) << g_polkitSubject.toStdString();
    EXPECT_EQ(g_polkitAction, QStringLiteral("com.deepin.deepin-devicemanager.checkAuthenticationRead"));
    EXPECT_EQ(g_networkCalls, 0);
    EXPECT_TRUE(output.contains(QStringLiteral("int32 1"))) << output.toStdString();
    bus.unregisterObject(QStringLiteral("/test/wakeup"));
    bus.unregisterService(service);
}

TEST(DeviceControlSecurity_UT, WakeupDeniedWhenServiceUidFails)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || QStandardPaths::findExecutable(QStringLiteral("dbus-send")).isEmpty()) {
#if defined(GTEST_SKIP)
        GTEST_SKIP() << "Run with dbus-run-session to test D-Bus authorization";
#else
        return;
#endif
    }

    const QString service = QStringLiteral("com.test.devicemanager.wakeup");
    ASSERT_TRUE(bus.registerService(service));
    DBusWakeupInterface interface;
    ASSERT_TRUE(bus.registerObject(QStringLiteral("/test/wakeup"), &interface,
                                   QDBusConnection::ExportAllSlots));

    Stub stub;
    g_serviceUidCalls = 0;
    g_polkitCalls = 0;
    stub.set((QDBusReply<uint> (QDBusConnectionInterface::*)(const QString &) const)
             ADDR(QDBusConnectionInterface, serviceUid), fakeServiceUidFailure);
    stub.set((PolkitQt1::Authority::Result (PolkitQt1::Authority::*)(const QString &,
              const PolkitQt1::Subject &, PolkitQt1::Authority::AuthorizationFlags))
             ADDR(PolkitQt1::Authority, checkAuthorizationSync), fakePolkitCheck);
    g_wakeupPathCalls = 0;
    g_networkCalls = 0;
    stub.set(static_cast<bool (*)(const QString &, QString &)>(WakeupUtils::wakeupPath), fakeWakeupPath);
    stub.set(static_cast<bool (*)(const QString &, bool)>(WakeupUtils::setWakeOnLan), fakeSetWakeOnLan);
    stub.set(static_cast<WakeupUtils::EthStatus (*)(const QString &)>(WakeupUtils::wakeOnLanIsOpen),
             fakeWakeOnLanIsOpen);

    const QString output = callBus(service, QStringLiteral("/test/wakeup"),
                                   QStringLiteral("com.deepin.wakeupmanager"),
                                   QStringLiteral("setWakeupMachine"),
                                   QStringList() << QStringLiteral("string:test")
                                                 << QStringLiteral("string:/devices/test/input")
                                                 << QStringLiteral("boolean:true"));

    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_polkitCalls, 0);
    EXPECT_EQ(g_wakeupPathCalls, 0);
    EXPECT_TRUE(output.contains(QStringLiteral("boolean false"))) << output.toStdString();

    g_serviceUidCalls = 0;
    g_polkitCalls = 0;
    const QString setNetworkOutput = callBus(service, QStringLiteral("/test/wakeup"),
                                             QStringLiteral("com.deepin.wakeupmanager"),
                                             QStringLiteral("setNetworkWake"),
                                             QStringList() << QStringLiteral("string:test")
                                                           << QStringLiteral("boolean:true"));
    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_polkitCalls, 0);
    EXPECT_EQ(g_networkCalls, 0);
    EXPECT_TRUE(setNetworkOutput.contains(QStringLiteral("boolean false"))) << setNetworkOutput.toStdString();

    g_serviceUidCalls = 0;
    g_polkitCalls = 0;
    const QString queryOutput = callBus(service, QStringLiteral("/test/wakeup"),
                                        QStringLiteral("com.deepin.wakeupmanager"),
                                        QStringLiteral("isNetworkWakeup"),
                                        QStringList() << QStringLiteral("string:test"));
    EXPECT_EQ(g_serviceUidCalls, 1);
    EXPECT_EQ(g_polkitCalls, 0);
    EXPECT_EQ(g_networkCalls, 0);
    EXPECT_TRUE(queryOutput.contains(QStringLiteral("int32 1"))) << queryOutput.toStdString();
    bus.unregisterObject(QStringLiteral("/test/wakeup"));
    bus.unregisterService(service);
}
