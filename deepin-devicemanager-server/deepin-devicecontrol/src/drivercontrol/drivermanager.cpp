// SPDX-FileCopyrightText: 2019 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DISABLE_DRIVER

#include "drivermanager.h"
#include "utils.h"
#include "fdutil.h"
#include "modcore.h"
#include "securityutils.h"
#include "aptinstaller.h"
#include "driverinstallerapt.h"
//#include "DeviceInfoManager.h"
#include "httpdriverinterface.h"
#include "DDLog.h"

#include <QThread>
#include <QFile>
#include <QMimeDatabase>
#include <QMimeType>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QPair>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>
#include <QJsonDocument>
#include <QEventLoop>
#include <QTimer>
#include <QScopedPointer>
#include <QProcess>
#include <QJsonArray>
#include <QThread>
#include <QDBusInterface>
#include <QDBusUnixFileDescriptor>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)  
#include <QNetworkConfigurationManager>
#else
#include <QNetworkInformation>
#endif
#include <QDir>
#include <QFileInfoList>
#include <QLoggingCategory>

#include <fstream>
#include <string>
#include <vector>

#define DB_PATH "/var/lib/deepin-devicemanager"  //driver deb backup path
#define SD_KEY_excat    "excat"
#define SD_KEY_ver      "version"
#define SD_KEY_code     "client_code"
#define SD_KEY_mfg      "MFG"
#define SD_KEY_mdl      "MDL"
#define SD_KEY_ieeeid   "ieee1284_id"

#define SD_KEY_describe "describe"
#define SD_KEY_driver   "driver"
#define SD_KEY_excat    "excat"
#define SD_KEY_ppd      "ppd"
#define SD_KEY_sid      "sid"

#define E_FILE_NOT_EXISTED 100 // file_not_existed 文件不存在，主要比如点击下一步时拔掉优盘
#define E_NOT_DRIVER      101 // not driver 非驱动文件
#define E_NOT_SIGNED      102 // not signed 没有数字签名

#define RETURN_VALUE(flag) \
    {   \
        sigFinished(flag, errmsg);\
        return flag; \
    }
using namespace DDLog;

DriverManager::DriverManager(QObject *parent)
    : QObject(parent)
    , mp_modcore(new ModCore(this))
{
    qCDebug(appLog) << "DriverManager initialized";

    mp_deboperatethread = new QThread(this);
    mp_debinstaller = new AptInstaller;
    mp_debinstaller->moveToThread(mp_deboperatethread);
    mp_deboperatethread->start();

    mp_driverOperateThread = new QThread(this);
    mp_driverInstaller = new DriverInstallerApt;
    mp_driverInstaller->moveToThread(mp_driverOperateThread);
    mp_driverOperateThread->start();

    initConnections();
}

DriverManager::~DriverManager()
{
    mp_deboperatethread->quit();
    mp_deboperatethread->wait();

    mp_driverOperateThread->quit();
    mp_driverOperateThread->wait();
}

void DriverManager::initConnections()
{
    connect(mp_debinstaller, &AptInstaller::installFinished, [&](bool bsuccess) {
        if (bsuccess) {
            sigProgressDetail(90, tr("Install success"));
        } else {
            this->sigProgressDetail(m_installprocess, errmsg);
        }
        // fd 方式安装的桥接临时文件在安装结束后清理
        if (!m_fdBridgePath.isEmpty()) {
            FdUtil::removeBridgedTempFile(m_fdBridgePath);
            m_fdBridgePath.clear();
        }
        sigFinished(bsuccess, errmsg);
    });
    connect(mp_debinstaller, &AptInstaller::progressChanged, [&](int iprocess) {
        m_installprocess = 20 + static_cast<int>(iprocess * 0.8);
        sigProgressDetail(m_installprocess, errmsg);
    });
    connect(mp_debinstaller, &AptInstaller::errorOccurred, [&](QString errmsg) {
        qCInfo(appLog) << "signal_installFailedReason:" << errmsg;
        sigFinished(false, errmsg);
        this->errmsg = errmsg;
    });
    connect(this, &DriverManager::sigDebInstall, mp_debinstaller, &AptInstaller::installPackage);
    connect(this, &DriverManager::sigDebUnstall, mp_debinstaller, &AptInstaller::uninstallPackage);

    connect(mp_driverInstaller, &DriverInstallerApt::installProgressFinished, [&](bool bsuccess) {
        if (bsuccess) {
            sigInstallProgressFinished(bsuccess, EC_NULL);
            qCInfo(appLog) << "Driver installed successfully";
        } else {
            qCInfo(appLog) << "Driver installation failed , reason : unknow";
        }
    });

    connect(mp_driverInstaller, &DriverInstallerApt::errorOccurred, [this](int err) {
        if (EC_NETWORK != err) {
            qCInfo(appLog) << "Driver installation failed , reason : " << err;
            sigInstallProgressFinished(false, err);
            return;
        }

        // 如果错误是网络异常，则需要尝试60s
        // 先通知前台网络异常
        sigInstallProgressFinished(false, EC_NOTIFY_NETWORK);
        qCInfo(appLog) << "Network error : We are listening to the network";

        // 60s等待操作
        m_IsNetworkOnline = false;
        qint64 seconds = QDateTime::currentSecsSinceEpoch();
        while (QDateTime::currentSecsSinceEpoch() - seconds < 30) {

            if (m_StopQueryNetwork) {
                sigInstallProgressFinished(false, EC_CANCEL);
                m_StopQueryNetwork = false;
                return ;
            }

            if (isNetworkOnline()) {
                sigInstallProgressFinished(false, EC_REINSTALL);
                return ;
            } else {
                sleep(1);
            }
        }
        m_IsNetworkOnline = true;
        sigInstallProgressFinished(false, EC_NETWORK);
    });

    connect(mp_driverInstaller, &DriverInstallerApt::installProgressChanged, [&](int progress) {
        sigInstallProgressChanged(progress);
        qCInfo(appLog) << "Installing driver ,  installation progress : " << progress;
    });
}

/**
 * @brief DriverManager::unInstallDriver 卸载驱动
 * @param modulename 驱动模块名
 * @return  true:卸载成功 false:卸载失败
 */
bool DriverManager::unInstallDriver(const QString &modulename)
{
    qCDebug(appLog) << "Uninstalling driver module:" << modulename;

    bool bsuccess = false;
    sigProgressDetail(5, "");
    // 安全校验：模块名来自 D-Bus，允许可选 .ko 后缀，其余必须为合法模块名
    QString baseName = modulename;
    if (baseName.endsWith(QLatin1String(".ko")))
        baseName.chop(3);
    if (!isValidModName(baseName)) {
        qCWarning(appLog) << "unInstallDriver rejected invalid module name:" << modulename;
        errmsg = QString("Invalid module name: %1").arg(modulename);
        sigFinished(false, errmsg);
        return false;
    }
    QString modulePath = mp_modcore->modGetPath(modulename);
    //失败返回空
    QString modulePackageName = Utils::file2PackageName(modulePath);
    QString kernelRelease = Utils::kernelRelease();
    sigProgressDetail(10, "");
    //当模块包为内核模块包时不允许删除，采用卸载加黑名单禁用方式
    if (mp_modcore->modIsBuildIn(mp_modcore->modGetName(modulename)) ||
            modulePackageName.isEmpty() ||
            modulePackageName.contains(kernelRelease)) {
        sigProgressDetail(20, "");
        bsuccess = unInstallModule(modulename, errmsg);
        if (bsuccess) {
            sigProgressDetail(90, "");
        }
        sigFinished(bsuccess, errmsg);

    } else {
        sigProgressDetail(15, "");
        mp_modcore->rmModForce(modulename, errmsg);
        sigProgressDetail(20, "");
        emit sigDebUnstall(modulePackageName);
    }

    return  bsuccess;
}

static void depmod_a()
{
    QProcess process;
    process.start("depmod", QStringList() << "-a");
    process.waitForFinished(-1);
}

bool DriverManager::installDriver(const QString &filepath)
{
    qCDebug(appLog) << "Installing driver from file:" << filepath;

    /*1.检查模块是否已存在 存在报错返回，不报错返回
     *2.拷贝、安装（重复目前不处理，提供接口由前端判断，也不指定KMOD_INSERT_FORCE_MODVERSION）
     *3.检测是否在黑名单，如果在黑名单则需要先去除黑名单设置
     *4.设置开机自起
     */
    sigProgressDetail(1, "start");
    // 只接受普通文件，避免 root 进程被 FIFO/设备节点阻塞
    if (!isRegularFile(filepath)) {
        sigProgressDetail(5, "file not exist");
        errmsg = QString("%1").arg(E_FILE_NOT_EXISTED);
        sigFinished(false, errmsg);
        return  false;
    }

    // 沙箱加固（PMS: BUG-376053）：路径型接口仅服务备份还原流程，只接受守护进程
    // 备份目录下的路径；用户选择的文件由前端 open 后经 installDriverFd 以 fd 传入，
    // 内容桥接到守护进程私有目录后再走本流程，不再按路径访问前端目录。
    const QString canonicalPath = QFileInfo(filepath).canonicalFilePath();
    const QString driverRoot = QStringLiteral("%1/driver/").arg(DB_PATH);
    const QString bridgeRoot = QDir::tempPath() + QStringLiteral("/devicemanager-fdbridge-");
    if (!canonicalPath.startsWith(driverRoot) && !canonicalPath.startsWith(bridgeRoot)) {
        qCWarning(appLog) << "Refuse to install driver from disallowed path:" << filepath;
        sigProgressDetail(5, "path not allowed");
        errmsg = QString("%1").arg(E_FILE_NOT_EXISTED);
        sigFinished(false, errmsg);
        return  false;
    }

    // 判断是否是驱动包
    sigProgressDetail(5, "");
    if (!isDriverPackage(filepath)) {
        errmsg = QString("%1").arg(E_NOT_DRIVER);
        sigFinished(false, errmsg);
        return  false;
    }

    if (!isSigned(filepath)) {
        errmsg = QString("%1").arg(E_NOT_SIGNED);
        sigFinished(false, errmsg);
        return  false;
    }

    //模块已被加载
    /*
     * 下面代码由 liujun 于 2021年11月9号 注释
     * 为修复bug 101808
    */
//    if (mp_modcore->modIsLoaded(filepath)) {
//        sigProgressDetail(10, QString("could not insert module %1 :file exist").arg(filepath));
//        return  false;
//    }
    sigProgressDetail(10, "");
    QFileInfo fileinfo(filepath);
    QMimeDatabase typedb;
    QMimeType filetype = typedb.mimeTypeForFile(fileinfo);
    if (filetype.filterString().contains("deb")) {
        qCInfo(appLog) << __func__ << "deb install start";
        sigProgressDetail(15, "");
        emit sigDebInstall(filepath);
        sigProgressDetail(20, "");
    } else {
        //已判断文件是否存在所以必然存在文件名
        QString filename = fileinfo.fileName();
        QString modName = mp_modcore->modGetName(filepath);

        // 安全校验：模块名合法性 + 安装路径边界检查
        if (!validateModNameForInstall(modName, Utils::kernelRelease(), errmsg)) {
            qCWarning(appLog) << "installDriver: security validation failed:" << errmsg;
            sigFinished(false, errmsg);
            return false;
        }

        QString installdir = QString("/lib/modules/%1/custom/%2").arg(Utils::kernelRelease()).arg(modName);
        QDir installDir(installdir);
        //判断安装路径是否已存在，如果不存在先创建安装目录
        if (installDir.exists() ||
                installDir.mkpath(installdir)) {
            sigProgressDetail(30, "");
            //将文件拷贝到安装目录
            QString installpath = installDir.absoluteFilePath(filename);
            /*
             * 下面代码由 liujun 于 2021年11月10号 修改
             * 驱动可以重复安装 因此路径如果存在则删除
             */
            QFile::remove(installpath);
            if (QFile::copy(filepath, installpath)) {
                sigProgressDetail(40, "");
                //更新依赖
                Utils::updateModDeps();
                sigProgressDetail(50, "");
                QString modname = mp_modcore->modGetName(installpath);
                //处理黑名单
                mp_modcore->rmFromBlackList(modname);
                bool success = mp_modcore->modInstall(modname, errmsg);
                sigProgressDetail(60, "");
                if (success) {
                    sigProgressDetail(70, "");
                    //如果非内建模块设置开机自启动
                    if (!mp_modcore->modIsBuildIn(modname) && !mp_modcore->setModLoadedOnBoot(modname)) {
                        sigFinished(false, errmsg);
                        return  false;
                    }
                    sigProgressDetail(90, "");
                    sigFinished(true, "");
                } else {
                    //失败将文件移除,只删文件不删路径
                    QFile::remove(installpath);

                    //删除后执行depmod更新
                    depmod_a();

                    sigFinished(false, errmsg);
                    return  false;
                }
            } else {
                sigFinished(false, errmsg);
                return  false;
            }
        }
    }
    return  true;
}

void DriverManager::installDriver(const QString &pkgName, const QString &version)
{
    qCDebug(appLog) << "Installing driver package:" << pkgName << "version:" << version;

    // 包名/版本来自 D-Bus，先做白名单校验，避免异常输入被传给包管理器
    if (!isValidPackageName(pkgName)) {
        qCWarning(appLog) << "installDriver rejected invalid package name:" << pkgName;
        sigInstallProgressFinished(false, EC_NULL);
        return;
    }
    if (!version.isEmpty() && !isValidPackageVersion(version)) {
        qCWarning(appLog) << "installDriver rejected invalid package version:" << version;
        sigInstallProgressFinished(false, EC_NULL);
        return;
    }

    if (!mp_driverOperateThread->isRunning())
        mp_driverOperateThread->start();
    mp_driverInstaller->installPackage(pkgName, version);
}

void DriverManager::undoInstallDriver()
{
    qCDebug(appLog) << "Undoing driver installation";

    if (m_IsNetworkOnline) {
        mp_driverInstaller->undoInstallDriver();
    } else {
        m_StopQueryNetwork = true;
    }
}

/**
 * @brief DriverManager::checkModuleInUsed 获取依赖当前模块在使用的模块
 * @param modName 模块名 sample: hid or hid.ko /xx/xx/hid.ko
 * @return 返回当前依赖模块列表 like ['usbhid', 'hid_generic']
 */
QStringList DriverManager::checkModuleInUsed(const QString &modName)
{
    if (nullptr == mp_modcore)
        return QStringList();
    return  mp_modcore->checkModuleInUsed(modName);
}

/**
 * @brief DriverManager::isBlackListed 模块是否在黑名单中
 * @param modName 模块名 sample:hid or hid.ko /xx/xx/hid.ko
 * @return true 是 false 否
 */
bool DriverManager::isBlackListed(const QString &modName)
{
    return mp_modcore->modIsBuildIn(modName);
}

/**
 * @brief DriverManager::isModFile 判断文件是否未驱动文件
 * @param filePath 文件路径
 * @return true:是 false 否
 */
bool DriverManager::isDriverPackage(const QString &filepath)
{
    qCDebug(appLog) << "Checking if file is driver package:" << filepath;

    bool bdriver = false;
    QMimeDatabase typedb;
    QMimeType filetype = typedb.mimeTypeForFile(filepath);
    if (filetype.filterString().contains("deb")) {
        bdriver = Utils::isDriverPackage(filepath);
    } else {
        bdriver = mp_modcore->isModFile(filepath);
    }

    return  bdriver;
}
/**
 * @brief DriverManager::isModFile 判断文件是否有数字签名
 * @param filePath 文件路径
 * @return true:是 false 否
 */
bool DriverManager::isSigned(const QString &filepath)
{
    qCDebug(appLog) << "Checking file signature:" << filepath;

    // If hierarchical verification is enabled, we assume that all packages are signed.
    if (Utils::HierarchicalVerifyAvailable == Utils::hierarchicalEnabled()) {
        return true;
    }

    //如果是开发者模式，直接返回true
    QDBusInterface *dbusInterFace = new QDBusInterface("com.deepin.sync.Helper", "/com/deepin/sync/Helper",
                                                       "com.deepin.sync.Helper", QDBusConnection::systemBus());
    bool isDeveloperMode = dbusInterFace->property("DeveloperMode").toBool();                            // 判断当前是否处于开发者模式

    if (isDeveloperMode) {
        return true;
    }

    QStringList arguments;
    QString program;
    QString strSignCheckString;

    if (filepath.contains("deb")) {
        program = "deepin-deb-verify";
        arguments << filepath;
        strSignCheckString = "signature verified";
    } else {
        program = "deepin-elf-sign";
        arguments << "-f" << filepath;
        strSignCheckString = "Verified successfully";
    }

    QString outInfo = Utils::executeServerCmd(program, arguments, QString(), -1, true);
    return outInfo.contains(strSignCheckString);
}
bool DriverManager::isArchMatchedFd(const QDBusUnixFileDescriptor &fileFd)
{
    if (!fileFd.isValid()) {
        qCWarning(appLog) << "isArchMatchedFd: invalid fd";
        return false;
    }
    QString err;
    const QString bridged = FdUtil::bridgeFdToTempFile(fileFd.fileDescriptor(), QStringLiteral("check.deb"), err);
    if (bridged.isEmpty()) {
        qCWarning(appLog) << "isArchMatchedFd: bridge failed:" << err;
        return false;
    }
    QMimeDatabase typedb;
    QMimeType filetype = typedb.mimeTypeForFile(bridged);
    const bool ret = filetype.filterString().contains("deb") ? mp_debinstaller->isArchMatched(bridged) : true;
    FdUtil::removeBridgedTempFile(bridged);
    return ret;
}

bool DriverManager::isDebValidFd(const QDBusUnixFileDescriptor &fileFd)
{
    if (!fileFd.isValid()) {
        qCWarning(appLog) << "isDebValidFd: invalid fd";
        return false;
    }
    QString err;
    const QString bridged = FdUtil::bridgeFdToTempFile(fileFd.fileDescriptor(), QStringLiteral("check.deb"), err);
    if (bridged.isEmpty()) {
        qCWarning(appLog) << "isDebValidFd: bridge failed:" << err;
        return false;
    }
    QMimeDatabase typedb;
    QMimeType filetype = typedb.mimeTypeForFile(bridged);
    const bool ret = filetype.filterString().contains("deb") ? mp_debinstaller->isDebValid(bridged) : true;
    FdUtil::removeBridgedTempFile(bridged);
    return ret;
}

/**
 * @brief DriverManager::unInstallModule 驱动卸载
 * @param moduleName 模块名称 like hid or hid.ko
 * @return true: 成功 false: 失败
 */
bool DriverManager::unInstallModule(const QString &moduleName, QString &msg)
{
    bool bsuccess = true;
    sigProgressDetail(40, "");
    if (!mp_modcore->rmModForce(moduleName, msg)) {
        bsuccess = false;
    } else {
        sigProgressDetail(60, "");
        QString shortname = mp_modcore->modGetName(moduleName);
        if (!mp_modcore->addModBlackList(shortname)) {
            bsuccess = false;
        } else {
            //如果非内建模块检测去除自启动设置,不影响结果所以不以该操作结果做最终结果判断
            if (!mp_modcore->modIsBuildIn(shortname)) {
                mp_modcore->rmModLoadedOnBoot(shortname);
            }
        }
    }
    sigProgressDetail(80, "");
    return  bsuccess;
}

bool DriverManager::isNetworkOnline()
{
    qCDebug(appLog) << "Checking network connectivity";

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QNetworkConfigurationManager mgr;
    if (!mgr.isOnline()) {
        return false;
    }
#else
    if (!QNetworkInformation::instance() || 
        QNetworkInformation::instance()->reachability() == QNetworkInformation::Reachability::Disconnected) {
        return false;
    }
#endif

    // 继续执行 ping 测试以确保实际网络连接
    QProcess process;
    process.setStandardOutputFile("netlog.bat", QIODevice::WriteOnly);
    process.start("ping", QStringList() << "www.baidu.com" << "-c" << "2" << "-w" << "2");
    process.waitForFinished(-1);
    bool bRet = (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0);
    if (!bRet) {
        return false;
    }

    sleep(2);

    //把文件一行一行读取放入vector
    std::ifstream infile;
    infile.open("netlog.bat");
    std::string s;
    std::vector<std::string> v;
    while (infile) {
        getline(infile, s);
        if (infile.fail())
            break;
        v.push_back(s);
    }
    infile.close();

    //读取倒数第二行 2 packets transmitted, 2 received, 0% packet loss, time 1001ms
    if (v.size() > 1) {
        std::string data = v[v.size() - 2];
        int iPos = data.find("received,");
        if (iPos != -1) {
            data = data.substr(iPos + 10, 3); //截取字符串返回packet loss
            int  n = atoi(data.c_str());
            if (n == 0)
                return 1;
            else
                return 0 ;
        } else {
            return 0;
        }

    } else {
        return 0;
    }
}

/**
 * @brief DriverManager::uninstallPrinter 卸载打印机
 * @param name 打印机名
 * @param vendor 制造商
 * @param model 型号
 * @return true: 成功 false: 失败
 */
bool DriverManager::uninstallPrinter(const QString &vendor, const QString &model)
{
    auto archMap = QMap<QString, QString> {
        {"x86_64", "x86"},
        {"i386", "x86"},
        {"i686", "x86"},
        {"mips64", "mips64"},
        {"aarch64", "aarch64"},
        {"loongarch64", "loongarch64"}
    };
    QJsonObject obj = {
        QPair<QString, QJsonValue>(SD_KEY_ver, "1.2.0"),
        QPair<QString, QJsonValue>(SD_KEY_code, "godfather"),
        QPair<QString, QJsonValue>(SD_KEY_mfg, vendor),
        QPair<QString, QJsonValue>(SD_KEY_mdl, model),
        QPair<QString, QJsonValue>(SD_KEY_ieeeid, ""),
    };

    QString url = "http://drive-pre.uniontech.com/api/v1/drive/search?arch=" + archMap[Utils::machineArch()];
    // 厂商/型号来自 D-Bus 入参，必须按 UTF-8 编码后再拼接到 URL，避免注入额外查询参数
    url += "&desc=" + QString::fromUtf8(QUrl::toPercentEncoding(model.toUtf8()));
    url += "&deb_manufacturer=" + QString::fromUtf8(QUrl::toPercentEncoding(vendor.toUtf8()));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkAccessManager networkManager;
    QNetworkReply *reply = networkManager.get(request);
    QScopedPointer<QNetworkReply, QScopedPointerDeleteLater> replyPtr(reply);

    sigProgressDetail(0, "");
    QTimer timer;
    timer.setSingleShot(true);
    QEventLoop loop;
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(10000);
    loop.exec();

    //超时
    sigProgressDetail(10, "");
    if (!timer.isActive())
        RETURN_VALUE(false);

    //无返回数据
    sigProgressDetail(20, "");
    QByteArray data = reply->readAll();
    if (data.isEmpty())
        RETURN_VALUE(false);

    //获取packageName
    sigProgressDetail(30, "");
    QList<TDriverInfo> lstDrivers = parsePrinterInfo(data);
    if (lstDrivers.isEmpty())
        RETURN_VALUE(false);

    QString packageName = lstDrivers[0].strDriver;
    // 远端返回的包名不可信：只接受合法包名，避免被当作 dpkg 选项
    if (!isValidPackageName(packageName)) {
        qCWarning(appLog) << "uninstallPrinter rejected invalid package name from server:" << packageName;
        RETURN_VALUE(false);
    }
    //1.若驱动已经删除，但是驱动名还在，会执行孔的卸载，然后删除打印机
    //2.卸载打印机要确保联网状态
    //3.驱动不存在，直接返回false
    //未安装package
    sigProgressDetail(40, "");
    if (!printerHasInstalled(packageName)) {
        RETURN_VALUE(false);
    }

    //卸载package
    sigProgressDetail(40, "");
    if (!unInstallPrinter(packageName))
        RETURN_VALUE(false);

    //卸载成功
    sigProgressDetail(90, "");
    RETURN_VALUE(true);
}

/**
 * @brief DriverManager::parsePrinterInfo 解析打印服务器返回的数据
 * @param byteArray 服务返回的数据
 * @return list 返回打印机包的列表
 */
QList<DriverManager::TDriverInfo> DriverManager::parsePrinterInfo(const QByteArray &byteArray)
{
    QList<TDriverInfo> lstDrivers;
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(byteArray, &err);
    QJsonArray array = doc.object()["solutions"].toArray();
    if (!array.isEmpty()) {
        foreach (QJsonValue value, array) {
            QJsonObject ppdobject = value.toObject();
            TDriverInfo driver;
            driver.intSid = ppdobject.value(SD_KEY_sid).toInt();
            driver.strDescribe = ppdobject.value(SD_KEY_describe).toString();
            driver.strPpd = ppdobject.value(SD_KEY_ppd).toString();
            driver.isExcat = ppdobject.value(SD_KEY_excat).toBool();
            driver.strDriver = ppdobject.value(SD_KEY_driver).toString();

            lstDrivers.append(driver);
        }
    }
    return lstDrivers;
}

/**
 * @brief DriverManager::printerHasInstalled 打印机是否被安装
 * @param packageName 包名
 * @return true: 成功 false: 失败
 */
bool DriverManager::printerHasInstalled(const QString &packageName)
{
    // 安全校验：拒绝非法包名，并用 -- 终止选项解析
    if (!isValidPackageName(packageName))
        return false;
    QProcess p;
    p.start("sudo", QStringList() << "dpkg" << "-s" << "--" << packageName);
    p.waitForFinished(-1);

    QByteArray r = p.readAll();
    return r.contains("installed");
}

/**
 * @brief DriverManager::installPrinter 安装打印机驱动
 * @param packageName 包名
 * @return  true: 成功 false: 失败
 */
bool DriverManager::installPrinter(const QString &packageName)
{
    // 安全校验：拒绝非法包名，并用 -- 终止选项解析
    if (!isValidPackageName(packageName))
        return false;
    QProcess p;
    p.start("sudo", QStringList() << "apt" << "install" << "--" << packageName);
    p.waitForFinished(-1);

    return printerHasInstalled(packageName);
}

/**
 * @brief DriverManager::unInstallPrinter 卸载打印机驱动
 * @param packageName 包名
 * @return  true: 成功 false: 失败
 */
bool DriverManager::unInstallPrinter(const QString &packageName)
{
    // 安全校验：拒绝非法包名，并用 -- 终止选项解析
    if (!isValidPackageName(packageName))
        return false;
    QProcess p;
    p.start("sudo", QStringList() << "dpkg" << "-r" << "--" << packageName);
    p.waitForFinished(-1);

    return !printerHasInstalled(packageName);
}

static bool qdelDirectory(const QString &toDir)
{
    // 不跟随符号链接：否则会进入链接目标，删除备份目录外的数据
    if (QFileInfo(toDir).isSymLink())
        return false;

    QDir dir(toDir);

    //如果目的文件夹不存
    if (!dir.exists()) {
        return true;
    }
    //获取当前路径下的所有文件（含隐藏文件）
    const QFileInfoList fileInfoList = dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo &fileInfo : fileInfoList) {
        // 子项是符号链接时只删除链接本身
        if (fileInfo.isSymLink()) {
            if (!dir.remove(fileInfo.fileName()))
                return false;
            continue;
        }

        if (fileInfo.isDir()) {
            qCInfo(appLog) << "del isDir";
            if (!qdelDirectory(fileInfo.filePath()) || !dir.rmdir(fileInfo.fileName()))
                return false;
        } else if (!dir.remove(fileInfo.fileName())) {
            qCWarning(appLog) << "del remove failed" << fileInfo.filePath();
            return false;
        }
    }
    return true;
}

bool DriverManager::delDeb(const QString &debname)
{
    // debname 仅作目录名（非路径），须通过白名单校验，防止 "../" 路径穿越删除任意目录
    if (!FdUtil::isValidComponentName(debname)) {
        qCWarning(appLog) << "Invalid debname for delDeb:" << debname;
        return false;
    }
    QString backupPath =  QString("%1/driver/%2").arg(DB_PATH).arg(debname);
    QDir destdir(backupPath);
    if (destdir.exists()) {
        qCInfo(appLog) << "delDeb" << backupPath << destdir.absolutePath();
        // 清理失败（如项为符号链接/非目录）时直接返回失败，避免误报删除成功
        if (!qdelDirectory(backupPath))
            return false;
        if (!destdir.rmdir(destdir.absolutePath()) && destdir.exists())
            return false;
    }
    return (!destdir.exists());
}
static void cmdAptUpdate()
{
    QProcess process;
    process.start("apt", QStringList() << "update");
    process.waitForFinished(-1);
}
bool DriverManager::aptUpdate()
{
    cmdAptUpdate();
    return true;
}

/**
 * @brief DriverManager::backupDebFd backup 驱动（fd 方式）
 * @param dirFd 前端打开的暂存目录描述符（内含 apt download 下载的 *.deb）
 * @param debname 驱动包名，仅作备份目录名使用
 * @return  true:成功 false:失败
 */
bool DriverManager::backupDebFd(const QDBusUnixFileDescriptor &dirFd, const QString &debname)
{
    qCDebug(appLog) << "Backup deb via dir fd, debname:" << debname;
    // debname 仅作目录名（非路径），须通过白名单校验
    if (!FdUtil::isValidComponentName(debname)) {
        qCWarning(appLog) << "Invalid debname for backup:" << debname;
        return false;
    }
    if (!dirFd.isValid()) {
        qCWarning(appLog) << "Invalid dir fd for backup";
        return false;
    }

    QString backupPath =  QString("%1/driver/%2").arg(DB_PATH).arg(debname);
    QDir destdir(backupPath);

    if (destdir.exists()) { //检查备份路径是否存在
        // 清理旧备份失败时不再继续，避免把新文件拷进不完整/异常的旧目录
        if (!qdelDirectory(backupPath)) {
            qCWarning(appLog) << "backupDebFd failed to clean old backup:" << backupPath;
            return false;
        }
        if (!destdir.mkpath(destdir.absolutePath())) // mkdir
            return false;
    } else {
        if (!destdir.mkpath(destdir.absolutePath())) // mkdir
            return false;
    }
    qCInfo(appLog) << "copy debs from dir fd to" << backupPath;
    return FdUtil::copyDebsFromDirFd(dirFd.fileDescriptor(), backupPath);
}

/**
 * @brief DriverManager::installDriverFd 安装用户选择的驱动文件（fd 方式）
 * @param fileFd 前端打开的驱动文件描述符
 * @param filename 驱动文件原始文件名，仅用于生成桥接文件名
 * @return  true:已提交安装 false:失败
 */
bool DriverManager::installDriverFd(const QDBusUnixFileDescriptor &fileFd, const QString &filename)
{
    qCDebug(appLog) << "Install driver via fd, filename:" << filename;
    if (!fileFd.isValid()) {
        errmsg = QString("%1").arg(E_FILE_NOT_EXISTED);
        sigFinished(false, errmsg);
        return  false;
    }
    QString err;
    m_fdBridgePath = FdUtil::bridgeFdToTempFile(fileFd.fileDescriptor(), filename, err);
    if (m_fdBridgePath.isEmpty()) {
        qCWarning(appLog) << "Install driver fd: bridge failed:" << err;
        errmsg = QString("%1").arg(E_FILE_NOT_EXISTED);
        sigFinished(false, errmsg);
        return  false;
    }

    QMimeDatabase typedb;
    QMimeType filetype = typedb.mimeTypeForFile(m_fdBridgePath);
    const bool isDeb = filetype.filterString().contains("deb");

    const bool ret = installDriver(m_fdBridgePath);
    if (!isDeb || !ret) {
        // .ko 安装同步完成，桥接文件已无用途；deb 提交失败时同理。
        // deb 提交成功时由 installFinished 槽清理（安装是异步的）。
        FdUtil::removeBridgedTempFile(m_fdBridgePath);
        m_fdBridgePath.clear();
    }
    return ret;
}

#endif // DISABLE_DRIVER
