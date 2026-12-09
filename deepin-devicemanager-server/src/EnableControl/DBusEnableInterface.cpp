// SPDX-FileCopyrightText: 2022 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DBusEnableInterface.h"
#include "EnableSqlManager.h"
#include "DeviceInfoManager.h"
#include "MainJob.h"
#include "EnableUtils.h"
#include "DriverDBusInterface.h"

#include <QFile>
#include <QDir>
#include <QDebug>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QFileInfo>
#include <QRegularExpression>

#include <net/if.h>
#include <polkit-qt5-1/PolkitQt1/Authority>

// 系统库文件
#include <cups.h>
#include <string>

# define HTTP_MAX_URI 1024	/* Max length of URI string */

namespace {

// 校验 D-Bus 传入的相对 /sys 设备路径：只允许 devices/class/bus 子树，
// 拒绝空路径、控制字符、.. 穿越，并在路径存在时校验证符号链接解析结果
bool isSafeSysfsPath(const QString &path)
{
    if (path.isEmpty() || path.size() > 4096 || !path.startsWith(QLatin1Char('/')))
        return false;
    if (path.contains(QLatin1String("..")))
        return false;
    for (const QChar ch : path) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            return false;
    }

    const QString cleaned = QDir::cleanPath(QStringLiteral("/sys") + path);
    if (!cleaned.startsWith(QStringLiteral("/sys/devices/"))
            && !cleaned.startsWith(QStringLiteral("/sys/class/"))
            && !cleaned.startsWith(QStringLiteral("/sys/bus/"))) {
        return false;
    }

    const QFileInfo info(QStringLiteral("/sys") + path);
    if (info.exists()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty() || !canonical.startsWith(QStringLiteral("/sys/")))
            return false;
    }
    return true;
}

// 网卡逻辑名长度必须小于 IFNAMSIZ，且只允许字母、数字和 _ . : -
bool isValidInterfaceName(const QString &name)
{
    if (name.isEmpty() || name.size() >= IFNAMSIZ)
        return false;
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9_.:-]{1,15}\\z"));
    return pattern.match(name).hasMatch();
}

} // namespace

DBusEnableInterface::DBusEnableInterface(QObject *parent)
    :QObject (parent)
{

}

QString DBusEnableInterface::getRemoveInfo()
{
    return EnableSqlManager::getInstance()->removedInfo();
}

QString DBusEnableInterface::getAuthorizedInfo()
{
    return EnableSqlManager::getInstance()->authorizedInfo();
}

bool DBusEnableInterface::enable(const QString& hclass, const QString& name, const QString& path, const QString& value, bool enable_device, const QString strDriver)
{
    if (!checkAuthorization())
        return false;

    // 网卡通过ioctl禁用
    // 先判断是否是网卡
    QRegExp reg("^[0-9a-z]{2}:[0-9a-z]{2}:[0-9a-z]{2}:[0-9a-z]{2}:[0-9a-z]{2}:[0-9a-z]{2}$");
    if(reg.exactMatch(value)){
        return ioctlEnableNetwork(hclass,name,path,value,enable_device,strDriver);
    }

    // path 来自 D-Bus，必须限定在 sysfs 设备子树内
    if (!isSafeSysfsPath(path)) {
        qWarning() << "enable rejected unsafe sysfs path:" << path;
        return false;
    }

    // 先从数据库中查找路径，防止设备更换usb接口
    QString sPath = EnableSqlManager::getInstance()->authorizedPath(value);
    if(sPath.isEmpty()){
        sPath = path;
    }
    // 数据库中的历史路径同样不可信
    if (!isSafeSysfsPath(sPath)) {
        qWarning() << "enable rejected unsafe stored sysfs path:" << sPath;
        return false;
    }

    // 判断是内置设备，还是外设，内置设备通过remove文件禁用，外设通过authorized文件禁用
    bool res = false;
    if(QFile::exists("/sys" + sPath + QString("/authorized"))){
        modifyPath(sPath);
        res = authorizedEnable(hclass, name, sPath, value, enable_device, strDriver);
    }else/* if(QFile::exists("/sys" + sPath + QString("/remove")))*/{
        res = removeEnable(hclass, name, path, value, enable_device, strDriver);
    }
    emit update();
    return res;
}

Q_SCRIPTABLE bool DBusEnableInterface::enablePrinter(const QString& hclass, const QString& name, const QString& path, bool enable_device)
{
    if (!checkAuthorization())
        return false;

    ipp_op_t op = enable_device ? IPP_OP_RESUME_PRINTER : IPP_OP_PAUSE_PRINTER;
    char uri[HTTP_MAX_URI];
    ipp_t *request = nullptr;
    ipp_t *answer = nullptr;
    request = ippNewRequest(op);
    construct_uri(uri, sizeof (uri), "ipp://localhost/printers/", name.toStdString().c_str());
    ippAddString(request,IPP_TAG_OPERATION,IPP_TAG_URI,"printer-uri",NULL,uri);
    const char* host = cupsServer();
    if(!host){
        return false;
    }
    int port = ippPort();
    int encrption = (http_encryption_t)cupsEncryption();
    int cancel = 0;
    http_t *http = httpConnect2(host,port,nullptr,AF_UNSPEC,(http_encryption_t)encrption,1,30000,&cancel);
    if(!http){
        return false;
    }
    answer = cupsDoRequest(http,request,"/admin/");
    ippDelete(answer);

    // 禁用成功后将信息保存到数据库
    if(enable_device){
        EnableSqlManager::getInstance()->removeDataFromPrinterTable(name);
    }else{
        EnableSqlManager::getInstance()->insertDataToPrinterTable(hclass, name, path);
    }

    return true;
}

Q_SCRIPTABLE bool DBusEnableInterface::isDeviceEnabled(const QString& unique_id)
{
    return EnableSqlManager::getInstance()->isUniqueIdEnabled(unique_id);
}

bool DBusEnableInterface::authorizedEnable(const QString& hclass, const QString& name, const QString& path, const QString& unique_id, bool enable_device, const QString strDriver)
{
    // path 来自 D-Bus 或数据库，必须限定在 sysfs 设备子树内
    if (!isSafeSysfsPath(path)) {
        qWarning() << "authorizedEnable rejected unsafe sysfs path:" << path;
        return false;
    }

    // 通过authorized文件启用禁用设备
    // 0:表示禁用 ，1:表示启用
    QFile file("/sys" + path+QString("/authorized"));
    if(!file.open(QIODevice::ReadWrite)){
        return false;
    }
    if(enable_device){
        /*
         启用的流程为：以 /devices/pci0000:00/0000:00:14.0/usb1/1-5/1-5:1.0 为例
         第一步: 向 /sys/devices/pci0000:00/0000:00:14.0/usb1/1-5/1-5:1.0/authorized 文件中写 1
         第二步: 向 /sys/devices/pci0000:00/0000:00:14.0/usb1/1-5/authorized 文件中写 0
         第三步: 向 /sys/devices/pci0000:00/0000:00:14.0/usb1/1-5/authorized 文件中写 1
         */
        // 第一步
        file.write("1");
        file.close();

        // 第二步
        QFileInfo fi(path);
        QString pop = fi.path();
        QFile fpop("/sys" + pop + QString("/authorized"));
        if(!fpop.open(QIODevice::ReadWrite))
            return false;
        fpop.write("0");
        fpop.close();

        // 第三步
        if(!fpop.open(QIODevice::ReadWrite))
            return false;
        fpop.write("1");
        fpop.close();

        EnableSqlManager::getInstance()->removeDataFromAuthorizedTable(unique_id);
    }else{
        file.write("0");
        file.close();
        EnableSqlManager::getInstance()->insertDataToAuthorizedTable(hclass,name,path,unique_id,true, strDriver);
    }
    return true;
}

bool DBusEnableInterface::removeEnable(const QString& hclass, const QString& name, const QString& path, const QString& unique_id, bool enable, const QString strDriver)
{
    // path 来自 D-Bus 或数据库，必须限定在 sysfs 设备子树内
    if (!isSafeSysfsPath(path)) {
        qWarning() << "removeEnable rejected unsafe sysfs path:" << path;
        return false;
    }

    if(enable){
        // 1. 先rescan 向rescan写入1,则重新加载
        QFile file("/sys/bus/pci/rescan");
        if(!file.open(QIODevice::WriteOnly)){
            return false;
        }
        file.write("1");
        file.close();

        // platform disable with reset
        if(path.contains("platform")){
            QFile filep("/sys" + path + QString("/reset"));
            if(!filep.open(QIODevice::WriteOnly)){
                return false;
            }
            filep.write("1");
            filep.close();
        }
        EnableSqlManager::getInstance()->removeDateFromRemoveTable(path);

        // 2. 通知后台更新数据
        //*先判断后台内存里面有没有该数据
        if(DeviceInfoManager::getInstance()->isPathExisted(path)){
            return true;
        }

        // 由于rescan会将所有的remove数据都回复，因此需要重新禁用其它设备
        QStringList rpList;
        EnableSqlManager::getInstance()->removePathList(rpList);
        foreach(const QString& storedPath,rpList){
            // 数据库中的历史路径同样不可信
            if (!isSafeSysfsPath(storedPath)) {
                qWarning() << "removeEnable skipped unsafe stored sysfs path:" << storedPath;
                continue;
            }
            QFile filerp("/sys" + storedPath+QString("/remove"));
            if(filerp.open(QIODevice::WriteOnly)){
                filerp.write("1");
                filerp.close();
            }
        }
    }else{
        // 1. 直接remove写入
        // 通过remove文件禁用
        // 1:表示禁用 ，0:表示启用
        qInfo() << "" << "/sys" + path + QString("/remove");
//        return false;
        QFile file("/sys" + path + QString("/remove"));
        if(!file.open(QIODevice::WriteOnly)){
            return false;
        }
        file.write("1");
        file.close();

        // 2. 持久化保存
        EnableSqlManager::getInstance()->insertDataToRemoveTable(hclass, name, path, unique_id, strDriver);
    }
    return true;
}

bool DBusEnableInterface::ioctlEnableNetwork(const QString& hclass, const QString& name, const QString& logical_name, const QString& unique_id, bool enable, const QString strDriver)
{
    // 网卡名来自 D-Bus，必须限长并限定字符集
    if (!isValidInterfaceName(logical_name)) {
        qWarning() << "ioctlEnableNetwork rejected invalid interface name:" << logical_name;
        return false;
    }

    // 1. 通过ioctl禁用
    if(!EnableUtils::ioctlOperateNetworkLogicalName(logical_name,enable))
        return false;
    // 2. 持久化保存
    if(enable){
        EnableSqlManager::getInstance()->removeDataFromAuthorizedTable(unique_id);
    }else{
        EnableSqlManager::getInstance()->insertDataToAuthorizedTable(hclass, name, logical_name, unique_id, enable, strDriver);
    }
    return true;
}

void DBusEnableInterface::construct_uri(char *buffer, size_t buflen, const char *base, const char *value)
{
    if (!buffer || buflen == 0)
        return;

    char *d = buffer;
    const unsigned char *s = (const unsigned char *)value;
    if (strlen(base) < buflen) {
        strcpy(buffer, base);
        d += strlen(base);
    } else {
        strncpy(buffer, base, buflen - 1);
        buffer[buflen - 1] = '\0';
        d += buflen;
    }

    while (*s && d < buffer + buflen) {
        if (isalpha(*s) || isdigit(*s) || *s == '-')
            *d++ = *s++;
        else if (*s == ' ') {
            *d++ = '+';
            s++;
        } else {
            if (d + 2 < buffer + buflen) {
                *d++ = '%';
                *d++ = "0123456789ABCDEF"[((*s) & 0xf0) >> 4];
                *d++ = "0123456789ABCDEF"[((*s) & 0x0f)];
                s++;
            } else {
                break;
            }
        }
    }

    if (d < buffer + buflen)
        *d = '\0';
    else
        buffer[buflen - 1] = '\0';
}

void DBusEnableInterface::modifyPath(QString& path)
{
    path.replace(QRegExp("[1-9]$"),"0");
}

bool DBusEnableInterface::checkAuthorization()
{
    // 以实际 D-Bus 调用者的总线名绑定鉴权主体；serviceUid 查询失败即拒绝，
    // 避免 QDBusReply 默认值 0 被当作 root 跳过 polkit
    auto uidReply = connection().interface()->serviceUid(message().service());
    if (!uidReply.isValid()) {
        qWarning() << "D-Bus serviceUid query failed for" << message().service()
                   << "error:" << uidReply.error().name() << ", rejecting";
        return false;
    }
    if (uidReply.value() == 0) {
        return true;
    }

    PolkitQt1::Authority::Result result = PolkitQt1::Authority::instance()->checkAuthorizationSync(
        "com.deepin.deepin-devicemanager.checkAuthentication",
        PolkitQt1::SystemBusNameSubject(message().service()),
        PolkitQt1::Authority::AllowUserInteraction);
    return result == PolkitQt1::Authority::Yes;
}
