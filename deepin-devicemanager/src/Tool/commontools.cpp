// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "commontools.h"
#include "DDLog.h"
#include "EDIDParser.h"
#include "DeviceMonitor.h"
#include "commondefine.h"

#include <QLoggingCategory>
#include <QDateTime>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QStandardPaths>
#include <DConfig>

DWIDGET_USE_NAMESPACE
using namespace DDLog;
#define ICON_SIZE_WIDTH 36
#define ICON_SIZE_HEIGHT 36

//  名称("Name") 厂商("Vendor") 型号("Model") 版本(Version) 显存("Graphics Memory")

constexpr char kName[] { "Name" };
constexpr char kVendor[] { "Vendor" };
constexpr char kModel[] { "Model" };
constexpr char kVersion[] { "Version" };
constexpr char kGraphicsMemory[] { "Graphics Memory" };

QMap<DriverType, QString> CommonTools::m_MapDriverIcon = {
    {DR_Bluetooth, QString(":/icons/deepin/builtin/icons/bluetooth.svg")}
    , {DR_Camera, QString(":/icons/deepin/builtin/icons/image.svg")}
    , {DR_Gpu, QString(":/icons/deepin/builtin/icons/GPU.svg")}
    , {DR_Keyboard, QString(":/icons/deepin/builtin/icons/keyboard.svg")}
    , {DR_Sound, QString(":/icons/deepin/builtin/icons/voice.svg")}
    , {DR_Mouse, QString(":/icons/deepin/builtin/icons/mouse.svg")}
    , {DR_Network, QString(":/icons/deepin/builtin/icons/network.svg")}
    , {DR_Printer, QString(":/icons/deepin/builtin/icons/printer.svg")}
    , {DR_Scaner, QString(":/icons/deepin/builtin/icons/scaner.svg")}
    , {DR_Tablet, QString(":/icons/deepin/builtin/icons/tablet.svg")}
    , {DR_WiFi, QString(":/icons/deepin/builtin/icons/Wi-Fi.svg")}
    , {DR_OtherDevice, QString(":/icons/deepin/builtin/icons/scaner.svg")}
};

QMap<DriverType, QString> CommonTools::m_MapDriverType = {
    {DR_Bluetooth, QObject::tr("Bluetooth adapter")}
    , {DR_Camera, QObject::tr("Imaging device")}
    , {DR_Gpu, QObject::tr("Display adapter")}
    , {DR_Keyboard, QObject::tr("Keyboard")}
    , {DR_Sound, QObject::tr("Sound card")}
    , {DR_Mouse, QObject::tr("Mouse")}
    , {DR_Network, QObject::tr("Network adapter")}
    , {DR_Printer, QObject::tr("Printer")}
    , {DR_Scaner, QObject::tr("Imaging device")}
    , {DR_Tablet, QObject::tr("Other Devices")}
    , {DR_WiFi, QObject::tr("Wireless network adapter")}
    , {DR_OtherDevice, QObject::tr("Other Devices")}
};

QMap<Status, QString> CommonTools::m_MapStatusIcon = {
    {ST_SUCESS, QString(":/icons/deepin/builtin/icons/ok.svg")}
    , {ST_FAILED, QString(":/icons/deepin/builtin/icons/warning.svg")}
    , {ST_DOWNLOADING, QString("")}
    , {ST_INSTALL, QString("")}
    , {ST_NOT_INSTALL, QString(":/icons/deepin/builtin/icons/alert.svg")}
    , {ST_CAN_UPDATE, QString(":/icons/deepin/builtin/icons/alert.svg")}
    , {ST_WAITING, QString(":/icons/deepin/builtin/icons/waiting.svg")}
    , {ST_DRIVER_NOT_BACKUP, QString(":/icons/deepin/builtin/icons/alert.svg")}
    , {ST_DRIVER_BACKING_UP, QString("")}
    , {ST_DRIVER_BACKUP_FAILED, QString(":/icons/deepin/builtin/icons/warning.svg")}
    , {ST_DRIVER_BACKUP_SUCCESS, QString(":/icons/deepin/builtin/icons/ok.svg")}
    , {ST_DRIVER_RESTORING, QString("")}
};

QMap<Status, QString> CommonTools::m_MapStatusType = {
    {ST_SUCESS, QObject::tr("Installation successful")}
    , {ST_FAILED, QObject::tr("Installation failed")}
    , {ST_DOWNLOADING, QObject::tr("Downloading")}
    , {ST_INSTALL, QObject::tr("Installing")}
    , {ST_NOT_INSTALL, QObject::tr("Not installed")}
    , {ST_CAN_UPDATE, QObject::tr("Out-of-date")}
    , {ST_WAITING, QObject::tr("Waiting")}
    , {ST_DRIVER_NOT_BACKUP, QObject::tr("Not backed up")}
    , {ST_DRIVER_BACKING_UP, QObject::tr("Backing up")}
    , {ST_DRIVER_BACKUP_FAILED, QObject::tr("Backup failed")}
    , {ST_DRIVER_BACKUP_SUCCESS, QObject::tr("Backup successful")}
    , {ST_DRIVER_RESTORING, QObject::tr("Restoring")}
};

QMap<int, QString> CommonTools::m_MapErrorString = {
    {EC_NULL, QObject::tr("Unknown error")}
    , {EC_NETWORK, QObject::tr("Network error")}
    , {EC_CANCEL, QObject::tr("Canceled")}
    , {EC_NOTFOUND, QObject::tr("Failed to get driver files")}
    , {EC_NOTIFY_NETWORK, tr("EC_NOTIFY_NETWORK")}
    , {EC_REINSTALL, tr("EC_REINSTALL")}
    , {EC_6, tr("EC_6")}
};

CommonTools::CommonTools(QObject *parent)
    : QObject(parent)
{

}

QString CommonTools::getDriverType(DriverType type)
{
    return m_MapDriverType[type];
}

QString CommonTools::getDriverPixmap(DriverType type)
{
    return m_MapDriverIcon[type];
}

QString CommonTools::getStausType(Status type)
{
    return m_MapStatusType[type];
}

QString CommonTools::getStatusPixmap(Status type)
{
    return m_MapStatusIcon[type];
}

QString CommonTools::getSystemTime()
{
    QDateTime time = QDateTime::currentDateTime();
    QString date = time.toString("yyyy-M-d hh:mm");
    return date;
}

QString CommonTools::getErrorString(int err)
{
    return m_MapErrorString[err];
}

void CommonTools::feedback()
{
    QDBusInterface interface("com.deepin.dde.ServiceAndSupport",
                              "/com/deepin/dde/ServiceAndSupport",
                              "com.deepin.dde.ServiceAndSupport");

     //    selfSupport         = 0, //自助支持
     //    messageConsultation = 1, //留言咨询
     //    customerChat        = 2, //在线客服
     //    contentUs           = 3  //联系我们
     uint8_t supporttype = 1;
     QDBusReply<void> reply = interface.call("ServiceSession", supporttype);
     if (reply.isValid()) {
         qCDebug(appLog) << "call com.deepin.dde.ServiceAndSupport success";
     } else {
         qCDebug(appLog) << "call com.deepin.dde.ServiceAndSupport failed";
     }
}

QString CommonTools::getUrl()
{
    QFile file(QDir::homePath() + "/url");
    if(!file.open(QIODevice::ReadOnly)){
        return "https://driver.uniontech.com/api/v1/drive/search";
    }
    QString info = file.readAll();
    if("true" == info){
        return "https://driver.uniontech.com/api/v1/drive/search";
    }else{
        return "https://drive-pre.uniontech.com/api/v1/drive/search";
    }
}

QString CommonTools::getBackupPath()
{
    return "/usr/share/deepin-devicemanager/";
}

void CommonTools::parseEDID(const QStringList &allEDIDS, const QString &input, bool isHW)
{
    for (auto edid:allEDIDS) {
        QString edidStr;
        if (isHW) {
            QProcess process;
            process.start("hexdump", QStringList() << edid);
            if (!process.waitForFinished(3000)) {
                qCritical() << "Failed to hexdump edid file!";
                continue;
            }

            QString deviceInfo = QString::fromLocal8Bit(process.readAllStandardOutput());
            if (deviceInfo.isEmpty()) {
                qWarning() << "The edid file is empty! " << edid;
                continue;
            }

            QStringList lines = deviceInfo.split("\n");
            for (auto line:lines) {
                QStringList words = line.trimmed().split(" ");
                if (words.size() != 9)
                    continue;

                words.removeAt(0);
                QString l = words.join("");
                l.append("\n");
                edidStr.append(l);
            }
        } else {
            QProcess process;
            process.start("hexdump", QStringList() << "-C" << edid);
            if (!process.waitForFinished(3000)) {
                qCritical() << "Failed to hexdump edid file!";
                continue;
            }

            QString deviceInfo = QString::fromLocal8Bit(process.readAllStandardOutput());
            if (deviceInfo.isEmpty()) {
                qWarning() << "The edid file is empty! " << edid;
                continue;
            }

            QStringList lines = deviceInfo.split("\n");
            for (auto line: lines) {
                if (line.trimmed().isEmpty())
                    continue;
                int firstSpace = line.indexOf(" ");
                int lastPipe = line.indexOf("|");

                if (firstSpace == -1 || lastPipe == -1 || firstSpace >= lastPipe)
                    continue;

                QString hexPart = line.mid(firstSpace + 2, lastPipe - firstSpace -3).trimmed();

                QStringList hexBytes = hexPart.split(QRegExp("\\s+"));

                QString lineData;
                for (const QString &hexByte : hexBytes) {
                    if (hexByte.length() == 2 && hexByte != "")
                        lineData.append(hexByte);
                }

                if (lineData.length() == 32)
                    edidStr.append(lineData + "\n");
            }
        }

        QStringList lines = edidStr.split("\n");
        if (lines.size() > 3){
            EDIDParser edidParser;
            QString errorMsg;
            if (!edidParser.setEdid(edidStr,errorMsg,"\n", isHW ? false : true)) {
                qCritical() << errorMsg;
                continue;
            }

            QMap<QString, QString> mapInfo;
            mapInfo.insert("Vendor",edidParser.vendor());
            if (isHW) {
                mapInfo.insert("Model",edidParser.model());
            } else {
                mapInfo.insert("Model",edidParser.monitorName());
                if (getBoardName() == kSpecialBoardName) {
                    const QString monitorName = getMonitorNameFromEdidFile(edid);
                    if (!monitorName.isEmpty())
                        mapInfo.insert("Name", monitorName);
                }
            }
            mapInfo.insert("Size",edidParser.screenSize());
            mapInfo.insert("Display Input",input);

            DeviceMonitor *device = new DeviceMonitor();
            if (isHW)
                device->setInfoFromEdid(mapInfo);
            else
                device->setInfoFromEdidForCustom(mapInfo);
            DeviceManager::instance()->addMonitor(device);
        }
    }
}

QString CommonTools::parseMonitorNameFromEdidDecode(const QString &decodeOutput)
{
    // 兼容两种输出风格：
    //   旧版(xorg edid-decode)：Monitor name: XXX / ASCII string: XXX
    //   新版(linuxtv edid-decode)：Display Product Name: 'XXX' / Alphanumeric Data String: 'XXX'
    static const QStringList nameKeys = {QStringLiteral("Monitor name"),
                                         QStringLiteral("Display Product Name")};
    static const QStringList asciiKeys = {QStringLiteral("ASCII string"),
                                          QStringLiteral("Alphanumeric Data String")};

    auto extractValue = [](const QString &line) {
        int pos = line.indexOf(":");
        if (pos < 0)
            return QString();

        // 新版输出会把字符串放在单引号中，如 "Display Product Name: 'XXX'"
        static const QRegExp reQuoted("^'(.*)'$");
        const QString value = line.mid(pos + 1).trimmed();
        return reQuoted.exactMatch(value) ? reQuoted.cap(1).trimmed() : value;
    };

    QString monitorName;
    QString lastAsciiString;

    const QStringList lines = decodeOutput.split("\n", QString::SkipEmptyParts);
    for (const QString &line : lines) {
        const QString content = line.trimmed();

        for (const QString &key : nameKeys) {
            if (content.startsWith(key + ":", Qt::CaseInsensitive)) {
                // 0xFC(Display Product Name)描述符，优先使用
                if (monitorName.isEmpty())
                    monitorName = extractValue(content);
                break;
            }
        }

        for (const QString &key : asciiKeys) {
            if (content.startsWith(key + ":", Qt::CaseInsensitive)) {
                // 0xFE 描述符，存在多项时取最后一项
                lastAsciiString = extractValue(content);
                break;
            }
        }
    }

    return monitorName.isEmpty() ? lastAsciiString : monitorName;
}

QString CommonTools::getMonitorNameFromEdidData(const QByteArray &edidData)
{
    if (edidData.isEmpty())
        return QString();

    // 先确认 edid-decode 存在，避免逐台显示器重复尝试启动失败
    const QString edidDecodePath = QStandardPaths::findExecutable("edid-decode");
    if (edidDecodePath.isEmpty()) {
        qCWarning(appLog) << "edid-decode not found, skip parsing edid";
        return QString();
    }

    QProcess process;
    process.start(edidDecodePath, QStringList() << "-");
    if (!process.waitForStarted(3000)) {
        qCWarning(appLog) << "edid-decode start failed:" << process.errorString();
        return QString();
    }

    process.write(edidData);
    process.closeWriteChannel();

    if (!process.waitForFinished(3000)) {
        process.kill();
        process.waitForFinished();
        qCWarning(appLog) << "edid-decode timeout";
        return QString();
    }

    // 新版 edid-decode 在 EDID 不符合规范时也会返回非 0，因此不以退出码判断解析是否成功，
    // 只要输出了可用的名称就采用
    return parseMonitorNameFromEdidDecode(QString::fromLocal8Bit(process.readAllStandardOutput()));
}

QString CommonTools::getMonitorNameFromEdidFile(const QString &edidPath)
{
    // edid 是 sysfs 虚拟文件，stat() 报告的大小恒为 0，不能用 size() 判断是否为空，
    // 只能实际读取内容判断；读到的数据直接作为 edid-decode 的标准输入
    QFile edidFile(edidPath);
    if (!edidFile.open(QIODevice::ReadOnly))
        return QString();

    const QByteArray edidData = edidFile.readAll();
    edidFile.close();

    const QString name = getMonitorNameFromEdidData(edidData);
    if (name.isEmpty())
        qCWarning(appLog) << "no monitor name from edid:" << edidPath;

    return name;
}

QString CommonTools::getBoardName()
{
    // DMIInfo 在系统服务中是 (ssssssssssss) 结构体，第 4 个字段(索引 3)为 board name
    static constexpr int kBoardNameIndex = 3;
    static constexpr int kDmiInfoTimeoutMs = 3000;

    QDBusMessage msg = QDBusMessage::createMethodCall("com.deepin.system.SystemInfo",
                                                      "/com/deepin/system/SystemInfo",
                                                      "org.freedesktop.DBus.Properties",
                                                      "Get");
    msg << QString("com.deepin.system.SystemInfo") << QString("DMIInfo");

    const QDBusMessage reply = QDBusConnection::systemBus().call(msg, QDBus::Block, kDmiInfoTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qCWarning(appLog) << "get DMIInfo failed:" << reply.errorName() << reply.errorMessage();
        return QString();
    }

    const QVariant variant = qvariant_cast<QDBusVariant>(reply.arguments().first()).variant();
    if (variant.userType() != qMetaTypeId<QDBusArgument>()) {
        qCWarning(appLog) << "unexpected DMIInfo type:" << variant.typeName();
        return QString();
    }

    const QDBusArgument arg = variant.value<QDBusArgument>();
    if (arg.currentType() != QDBusArgument::StructureType) {
        qCWarning(appLog) << "DMIInfo is not a structure:" << arg.currentSignature();
        return QString();
    }

    QStringList dmiInfo;
    arg.beginStructure();
    while (!arg.atEnd()) {
        QString item;
        arg >> item;
        dmiInfo << item;
    }
    arg.endStructure();

    if (dmiInfo.size() <= kBoardNameIndex) {
        qCWarning(appLog) << "DMIInfo has too few fields:" << dmiInfo.size();
        return QString();
    }

    return dmiInfo.at(kBoardNameIndex);
}

QString CommonTools::preGenerateGpuInfo()
{
    static QString gpuBaseInfo { "" };
    static QString gpuMemInfo { "" };

    if (gpuBaseInfo.isEmpty()) {
        QMap<QString, QString> mapInfo;
        if (getGpuBaseInfo(mapInfo)) {
            for (auto it = mapInfo.begin(); it != mapInfo.end(); ++it) {
                QString tmpInfo = it.key() + ": " + it.value() + "\n";
                gpuBaseInfo.append(tmpInfo);
            }
        }
    }

    if (gpuBaseInfo.isEmpty()) {
        qCritical() << "Error: failed to get gpu base info!";
        return "";
    }

    if (gpuMemInfo.isEmpty()) {
        QDBusInterface iface("org.deepin.DeviceInfo",
                             "/org/deepin/DeviceInfo",
                             "org.deepin.DeviceInfo",
                             QDBusConnection::systemBus());
        if (iface.isValid()) {
            QDBusReply<QString> replyList = iface.call("getGpuInfoForFTDTM");
            if (replyList.isValid()) {
                gpuMemInfo = replyList.value();
            } else {
                qCritical() << "Error: failed to call dbus to get gpu memery info! ";
            }
        }
    }

    return (gpuBaseInfo + gpuMemInfo);
}

bool CommonTools::hasPciGraphicsCard()
{
    static bool result = false;
    static bool initialized = false;
    static QMutex mutex;

    QMutexLocker locker(&mutex);

    if (!initialized) {
        QProcess process;
        process.setProgram("lspci");
        process.setArguments(QStringList() << "-v" << "-d" << "::0300");
        process.start();
        if (!process.waitForFinished(5000)) {
            qCritical() << "Exec lspci time out!";
            result = false;
        } else if (process.exitCode() != 0) {
            qCritical() << "Failed to exec lspci, code : " << process.exitCode();
            result = false;
        } else {
            QString output = process.readAllStandardOutput();
            result = !output.trimmed().isEmpty();
        }
        initialized = true;
    }

    return result;
}

bool CommonTools::getGpuBaseInfo(QMap<QString, QString> &mapInfo)
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    process.setProcessEnvironment(env);
    process.start("/usr/bin/glxinfo", QStringList() << "-B");
    if (!process.waitForFinished()) {
        qCritical() << "Error executing glxinfo:" << process.errorString();
        return false;
    }

    QString output = QString::fromLocal8Bit(process.readAllStandardOutput());
    QStringList lines = output.split('\n');
    QRegularExpression regex("^([^:]+):\\s*(.+)$");
    for (const QString &line : lines) {
        QRegularExpressionMatch match = regex.match(line);
        if (match.hasMatch()) {
            QString key = match.captured(1).trimmed();
            QString value = match.captured(2).trimmed();
            if (key == "OpenGL renderer string") {
                mapInfo.insert(kName, value);
                mapInfo.insert(kModel, value);
            } else if (key == "OpenGL vendor string") {
                mapInfo.insert(kVendor, value);
            }
        }
    }

    return true;
}
