// SPDX-FileCopyrightText: 2022 - 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

// 项目自身文件
#include "DeviceMonitor.h"
#include "EDIDParser.h"
#include "commonfunction.h"

#include <DApplication>

// Qt库文件
#include <QLoggingCategory>
#include <QDate>
#include <QSize>

// 其它头文件
#include <math.h>
#include <QProcess>

#include <algorithm>
#include <limits>

DWIDGET_USE_NAMESPACE
DCORE_USE_NAMESPACE

DeviceMonitor::DeviceMonitor()
    : DeviceBaseInfo()
    , m_Model("")
    , m_DisplayInput("")
    , m_VGA("Disable")
    , m_HDMI("Disable")
    , m_DVI("Disable")
    , m_Interface("")
    , m_ScreenSize("")
    , m_AspectRatio("")
    , m_MainScreen("")
    , m_CurrentResolution("")
    , m_SerialNumber("")
    , m_ProductionWeek("")
    , m_RefreshRate("")
    , m_Width(0)
    , m_Height(0)
    , m_IsTomlSet(false)
{
    // 初始化可显示属性
    initFilterKey();
}

// 获得显示屏的大小
QString DeviceMonitor::parseMonitorSize(const QString &sizeDescription, double &inch, QSize &retSize)
{
    inch = 0.0;

    // 根据不同的正则表达式解析屏幕大小字符串
    QString res = sizeDescription;
    QRegExp re("^([\\d]*)x([\\d]*) mm$");
    if (re.exactMatch(sizeDescription)) {

        // 获取屏幕宽高 int
        m_Width = re.cap(1).toInt();
        m_Height = re.cap(2).toInt();
        retSize = QSize(m_Width, m_Height);

        // 获取屏幕尺寸大小 inch
        double width = m_Width / 2.54;
        double height = m_Height / 2.54;
        inch = std::sqrt(width * width + height * height) / 10.0;
        res = QString::number(inch, 10, 1) + " " + translateStr("inch") + " (";
        res += sizeDescription;
        res += ")";
    }

    re.setPattern("([0-9]\\d*)mm x ([0-9]\\d*)mm");
    if (re.exactMatch(sizeDescription)) {

        // 获取屏幕宽高 int
        m_Width = re.cap(1).toInt();
        m_Height = re.cap(2).toInt();
        retSize = QSize(m_Width, m_Height);

        // 获取屏幕尺寸大小 inch
        double width = m_Width / 2.54;
        double height = m_Height / 2.54;
        inch = std::sqrt(width * width + height * height) / 10.0;
        res = QString::number(inch, 10, 1) + " " + translateStr("inch") + " (";
        res += sizeDescription;
        res += ")";
    }

    return res;
}

void DeviceMonitor::setInfoFromHwinfo(const QMap<QString, QString> &mapInfo)
{
    //设置由hwinfo --monitor获取信息
    setAttribute(mapInfo, "Model", m_Name);
    setAttribute(mapInfo, "Vendor", m_Vendor);
    setAttribute(mapInfo, "Model", m_Model);
    setAttribute(mapInfo, "", m_DisplayInput);
    setAttribute(mapInfo, "Size", m_ScreenSize);
    setAttribute(mapInfo, "", m_MainScreen);
    if (Common::isHwPlatform()){
        setAttribute(mapInfo, "Resolution", m_SupportResolution);
    }

    double inch = 0.0;
    QSize size(0, 0);
    QString inchValue = parseMonitorSize(m_ScreenSize, inch, size);
    m_ScreenSize = inchValue;

    // 获取当前分辨率 和 当前支持分辨率
    if (Common::isHwPlatform()){
        QStringList listResolution = m_SupportResolution.split(" ");
        m_SupportResolution = "";
        foreach (const QString &word, listResolution) {
            if (word.contains("@")) {
                m_SupportResolution.append(word);
                m_SupportResolution.append(", ");
            }
        }
    }

    // 计算显示比例
    caculateScreenRatio();
    if (Common::isHwPlatform()){
        m_SupportResolution.replace(QRegExp(", $"), "");
    }

    m_ProductionWeek  = transWeekToDate(mapInfo["Year of Manufacture"], mapInfo["Week of Manufacture"]);
    setAttribute(mapInfo, "Serial ID", m_SerialNumber);

    // 加载其他属性
    getOtherMapInfo(mapInfo);
}

void DeviceMonitor::setInfoFromXrandrWithoutEdid(const QString &connectorName, const QString &interfaceType,
                                     bool isPrimary, const QString &currentResolution,
                                     const QString &refreshRate, const QStringList &supportResolutions)
{
    // 设置 LVDS 显示器信息
    m_DisplayInput = connectorName;             // 显示输入，如 LVDS-0
    m_Interface = interfaceType;                // 接口类型，如 LVDS
    m_RawInterface = connectorName;             // 原始接口名
    m_Name = connectorName;                     // 名称
    m_Model = connectorName;                    // 型号
    m_Vendor = "Unknown";                       // 厂商
    m_MainScreen = isPrimary ? "Yes" : "NO";    // 是否主显示器

    // 当前分辨率（先用原始格式计算比例，再转为显示格式）
    m_CurrentResolution = currentResolution;
    caculateScreenRatio();
    m_CurrentResolution.replace("x", "×", Qt::CaseInsensitive);
    if (!refreshRate.isEmpty()) {
        m_CurrentResolution += " @" + refreshRate;
        m_RefreshRate = refreshRate;
    }

    // 支持的分辨率
    m_SupportResolution = supportResolutions.join(", ");
}

TomlFixMethod DeviceMonitor::setInfoFromTomlOneByOne(const QMap<QString, QString> &mapInfo)
{
    if (Common::specialComType == Common::kSpecialType2)
        m_IsTomlSet = true;
    TomlFixMethod ret = TOML_None;
    // 添加基本信息
    setTomlAttribute(mapInfo, "Type", m_Model);
    setTomlAttribute(mapInfo, "Display Input", m_DisplayInput);
    setTomlAttribute(mapInfo, "Interface Type", m_Interface);
    // 添加其他信息,成员变量
    setTomlAttribute(mapInfo, "Support Resolution", m_SupportResolution);
    setTomlAttribute(mapInfo, "Current Resolution", m_CurrentResolution);
    setTomlAttribute(mapInfo, "Display Ratio", m_AspectRatio);
    setTomlAttribute(mapInfo, "Primary Monitor", m_MainScreen);
    setTomlAttribute(mapInfo, "Size", m_ScreenSize);
    setTomlAttribute(mapInfo, "Serial Number", m_SerialNumber);
    setTomlAttribute(mapInfo, "Product Date", m_ProductionWeek);
    ret = setTomlAttribute(mapInfo, "Refresh Rate", m_RefreshRate);
//3. 获取设备的其它信息
    getOtherMapInfo(mapInfo);
    return ret;
}

void DeviceMonitor::setInfoFromEdid(const QMap<QString, QString> &mapInfo)
{
    m_Name = "Monitor " + mapInfo["Vendor"];
    setAttribute(mapInfo, "Size", m_ScreenSize);
    setAttribute(mapInfo, "Vendor", m_Vendor);
    setAttribute(mapInfo, "Date", m_ProductionWeek);
    setAttribute(mapInfo, "Display Input", m_DisplayInput);
    setAttribute(mapInfo, "Model", m_Model);
    getOtherMapInfo(mapInfo);
}

void DeviceMonitor::setInfoFromEdidForCustom(const QMap<QString, QString> &mapInfo)
{
    setAttribute(mapInfo, "Size", m_ScreenSize);
    setAttribute(mapInfo, "Vendor", m_Vendor);
    setAttribute(mapInfo, "Date", m_ProductionWeek);
    setAttribute(mapInfo, "Display Input", m_DisplayInput);
    setAttribute(mapInfo, "Model", m_Model);
    // 名称优先使用 edid-decode 解析出的结果，未提供时回落到内置解析器的产品名
    setAttribute(mapInfo, "Name", m_Name);
    if (m_Name.isEmpty())
        m_Name = m_Model;

    getOtherMapInfo(mapInfo);
}

void DeviceMonitor::setInfoFromDbus(const QMap<QString, QString> &mapInfo)
{
    if (mapInfo["Name"].toLower().contains(m_DisplayInput.toLower(), Qt::CaseInsensitive)) {
        QRegExp reInput("^([a-zA-Z]*)-[\\s\\S]*");
        if (m_Interface.isEmpty() && reInput.exactMatch(mapInfo["Name"])) {
            m_Interface = reInput.cap(1);
        }

        setAttribute(mapInfo, "CurResolution", m_CurrentResolution);

        if (Common::specialComType == Common::kSpecialType10) {
            QRegExp reResolution("^([0-9]{1,5})×([0-9]{1,5})@([0-9.]+)Hz$");
            if (reResolution.exactMatch(m_CurrentResolution)) {
                m_CurrentResolution = QString("%1×%2").arg(reResolution.cap(1)).arg(reResolution.cap(2));
                m_RefreshRate = QString::number(ceil(reResolution.cap(3).toDouble())) + "Hz";
            }
        }
    }
}

QString DeviceMonitor::transWeekToDate(const QString &year, const QString &week)
{
    int y = year.toInt();
    int w = week.toInt();
    QDate date(y, 1, 1);
    date = date.addDays(w * 7 - 1);
    return date.toString("yyyy-MM");
}

bool DeviceMonitor::setInfoFromXradr(const QString &main, const QString &edid, const QString &rate, const QString &xrandr)
{
    if(m_IsTomlSet)
        return false;

    for(auto it: m_LstBaseInfo){
        if (it.first.contains("Display Input")){
            if (!main.contains(it.second, Qt::CaseInsensitive)) {
                return false;
            }
        }
    }

    if (!Common::isHwPlatform()) {
        QString monitorName = getMonitorNameFromEdid(edid);
        if (!m_Model.isEmpty() && !monitorName.isEmpty() && monitorName != "Unknown Monitor") {
            if (!m_Model.contains(monitorName))
                return false;
        }
    }

    // 判断该显示器设备是否已经设置过从xrandr获取的消息
    if (!m_Interface.isEmpty()) {
        // 设置当前分辨率
        if (m_CurrentResolution.isEmpty()) {
            QRegExp reScreenSize(".*([0-9]{1,5}x[0-9]{1,5}).*");
            if (reScreenSize.exactMatch(main)) {
                if (!rate.isEmpty()) {
                    QString curRate = rate;
                    QRegExp rateStart("[a-zA-Z]");
                    int pos = curRate.indexOf(rateStart);
                    if (pos > 0 && curRate.size() > pos && !Common::boardVendorType().isEmpty()) {
                        curRate = QString::number(ceil(curRate.left(pos).toDouble())) + curRate.right(curRate.size() - pos);
                    }
                    m_CurrentResolution = QString("%1@%2").arg(reScreenSize.cap(1)).arg(curRate).replace("x", "×", Qt::CaseInsensitive);
                } else
                    m_CurrentResolution = QString("%1").arg(reScreenSize.cap(1)).replace("x", "×", Qt::CaseInsensitive);
            }
        }

        if (!Common::isHwPlatform()) {
            QMap<QString, QStringList> monitorResolutionMap = getMonitorResolutionMap(xrandr, m_RawInterface);

            if (monitorResolutionMap.size() == 1) {
                m_SupportResolution.clear();
                foreach (const QString &word, monitorResolutionMap.value(m_RawInterface)) {
                    if (word.contains("@")) {
                        m_SupportResolution.append(word);
                        m_SupportResolution.append(", ");
                    }
                }
                m_SupportResolution.replace(QRegExp(", $"), "");
            }
        }
        return false;
    }

    if (main.contains("disconnected"))
        return false;

    // wayland xrandr --verbose无法获取edid信息
    if (qApp->isDXcbPlatform()) {
        // 根据edid计算屏幕大小
        if (edid.isEmpty())
            return false;
        if (!caculateScreenSize(edid))
            return false;
    }

    // 获取屏幕的主要信息，包括借口(HDMI VGA)/是否主显示器和屏幕大小，
    // 但是这里计算的屏幕大小仅仅用来匹配是否是同一个显示器,真正的屏幕大小计算是根据edid计算的
    if (!setMainInfoFromXrandr(main, rate))
        return false;

    return true;
}

const QString &DeviceMonitor::name()const
{
    return m_Name;
}

const QString &DeviceMonitor::vendor() const
{
    return m_Vendor;
}

const QString &DeviceMonitor::displayInput() const
{
    return m_DisplayInput;
}

const QString &DeviceMonitor::driver() const
{
    return m_Driver;
}

bool DeviceMonitor::available()
{
    return true;
}

QString DeviceMonitor::subTitle()
{
    if (Common::isHwPlatform()) {
        m_Name.clear();
    }
    return m_Name;
}

const QString DeviceMonitor::getOverviewInfo()
{
    QString ov;
    if (Common::isShowScreenSize()) {
        if (Common::specialComType == Common::kSpecialType6 ||
            Common::specialComType == Common::kSpecialType7 ||
            Common::specialComType == Common::kSpecialType9 ||
            Common::specialComType == Common::kSpecialType10) {
            ov = QString("(%1)").arg(m_ScreenSize);
        } else {
            ov = m_ScreenSize.isEmpty() ? QString("%1").arg(m_Name) : QString("%1(%2)").arg(m_Name).arg(m_ScreenSize);
        }
    } else {
        if (Common::specialComType == Common::kSpecialType6 ||
            Common::specialComType == Common::kSpecialType7 ||
            Common::specialComType == Common::kSpecialType9 ||
            Common::specialComType == Common::kSpecialType10) {
            ov = "";
        } else {
            ov = QString("%1").arg(m_Name);
        }
    }
    return ov;
}

void DeviceMonitor::initFilterKey()
{
    addFilterKey("Date");
}

void DeviceMonitor::loadBaseDeviceInfo()
{
    // 添加基本信息
    if (Common::specialComType != Common::kSpecialType5 &&
        Common::specialComType != Common::kSpecialType6 &&
        Common::specialComType != Common::kSpecialType7 &&
        Common::specialComType != Common::kSpecialType9 &&
        Common::specialComType != Common::kSpecialType10) {
        addBaseDeviceInfo(("Name"), m_Name);
        addBaseDeviceInfo(("Vendor"), m_Vendor);
        addBaseDeviceInfo(("Type"), m_Model);
        addBaseDeviceInfo(("Display Input"), m_DisplayInput);
    }
    addBaseDeviceInfo(("Interface Type"), m_Interface);
}

void DeviceMonitor::loadOtherDeviceInfo()
{
    // 添加其他信息,成员变量
    addOtherDeviceInfo(("Refresh Rate"), m_RefreshRate);
    addOtherDeviceInfo(("Support Resolution"), m_SupportResolution);
    if (m_CurrentResolution != "@Hz") {
        addOtherDeviceInfo(("Current Resolution"), m_CurrentResolution);
        addOtherDeviceInfo(("Display Ratio"), m_AspectRatio);

        if (Common::specialComType == Common::kSpecialType4) {
            if (m_CurrentResolution.contains("@")) {
                QStringList refreshList = m_CurrentResolution.split('@', QString::SkipEmptyParts);
                if (refreshList.size() == 2) {
                    m_RefreshRate = refreshList.at(1).trimmed();
                }
            }
        }
    }
    addOtherDeviceInfo(("Primary Monitor"), m_MainScreen);
    if (Common::isShowScreenSize())
        addOtherDeviceInfo(("Size"), m_ScreenSize);
    addOtherDeviceInfo(("Serial Number"), m_SerialNumber);
//    addOtherDeviceInfo(("Product Date"), m_ProductionWeek);
    mapInfoToList();
}

void DeviceMonitor::loadTableData()
{
    m_TableData.append(m_Name);
    m_TableData.append(m_Vendor);
    m_TableData.append(m_Model);
}

bool DeviceMonitor::setMainInfoFromXrandr(const QString &info, const QString &rate)
{
    //  bug89456：显示设备接口类型DP，VGA，HDMI，eDP，DisplayPort
    //  还可能会有其它接口类型，为了避免每一次遇到新的接口类型就要修改代码
    //  使用正则表达式获取接口类型进行显示
    QRegExp reStart("^([a-zA-Z]*)-[\\s\\S]*");
    if (reStart.exactMatch(info)) {
        m_Interface = reStart.cap(1);
    }

    if (info.contains("connected")) {
        QStringList monitorInfoList = info.split(" ", QString::SkipEmptyParts);
        if (monitorInfoList.size() > 0){
            m_RawInterface = monitorInfoList.at(0).trimmed();
        }
    }

    // wayland xrandr --verbose无primary信息
    if (qApp->isDXcbPlatform()) {
        // 设置是否是主显示器
        if (info.contains("primary"))
            m_MainScreen = "Yes";
        else
            m_MainScreen = "NO";
    }

    // 设置当前分辨率
    QRegExp reScreenSize(".*([0-9]{1,5}x[0-9]{1,5}).*");
    if (reScreenSize.exactMatch(info)) {
        if (!rate.isEmpty()) {
            QString curRate = rate;
            QRegExp rateStart("[a-zA-Z]");
            int pos = curRate.indexOf(rateStart);
            if (pos > 0 && curRate.size() > pos && !Common::boardVendorType().isEmpty()) {
                if (Common::specialComType == Common::kSpecialType1) {
                    curRate = QString::number(ceil(curRate.left(pos).toDouble())) + ".00" + curRate.right(curRate.size() - pos);
                } else {
                    curRate = QString::number(ceil(curRate.left(pos).toDouble())) + curRate.right(curRate.size() - pos);
                }
            }
            if (Common::specialComType == Common::kSpecialType1 ||
                    Common::specialComType == Common::kSpecialType5 ||
                    Common::specialComType == Common::kSpecialType6 ||
                    Common::specialComType == Common::kSpecialType7 ||
                    Common::specialComType == Common::kSpecialType9 ||
                    Common::specialComType == Common::kSpecialType10) {
                m_RefreshRate = QString("%1").arg(curRate);
            }
            if (Common::specialComType == Common::kSpecialType5 ||
                Common::specialComType == Common::kSpecialType6 ||
                Common::specialComType == Common::kSpecialType7 ||
                Common::specialComType == Common::kSpecialType9 ||
                Common::specialComType == Common::kSpecialType10) {
                m_CurrentResolution = QString("%1").arg(reScreenSize.cap(1)).replace("x", "×", Qt::CaseInsensitive);
            } else {
                m_CurrentResolution = QString("%1 @%2").arg(reScreenSize.cap(1)).arg(curRate).replace("x", "×", Qt::CaseInsensitive);
            }
        } else
            m_CurrentResolution = QString("%1").arg(reScreenSize.cap(1)).replace("x", "×", Qt::CaseInsensitive);
    }

    return true;
}

void DeviceMonitor::caculateScreenRatio()
{
    QRegExp re("^([\\d]*)x([\\d]*)(.*)$");
    if (re.exactMatch(m_CurrentResolution)) {
        int width = re.cap(1).toInt();
        int height = re.cap(2).toInt();
        if (width == 0 || height == 0) {
            return;
        }
        int gys = gcd(width, height);
        int w = width / gys;
        int h = height / gys;

        if (w > 21)
            findAspectRatio(w, h, w, h);

        m_AspectRatio = QString::number(w) + " : " + QString::number(h);
    }
}

int DeviceMonitor::gcd(int a, int b)
{
    // 防御任意输入（模糊测试会直接传入 0、负数、INT_MIN）：
    // 1. 任一参数为 0 时直接返回另一个，避免 a % b 除零；仅判断 b == 0 不够，
    //    a == 0 时交换后 b 也会变成 0
    if (a == 0 || b == 0) {
        return a == 0 ? b : a;
    }

    // 2. 先转成 64 位绝对值，避免负数输入造成的无限递归以及 a % b 溢出
    qint64 x = qAbs(static_cast<qint64>(a));
    qint64 y = qAbs(static_cast<qint64>(b));

    while (y != 0) {
        qint64 tmp = x % y;
        x = y;
        y = tmp;
    }

    // 仅 gcd(INT_MIN, INT_MIN) 会得到 2^31，超出 int 表示范围，按最大公约数语义钳位
    return static_cast<int>(std::min<qint64>(x, std::numeric_limits<int>::max()));
}

bool DeviceMonitor::findAspectRatio(int width, int height, int &ar_w, int &ar_h)
{
    float r1 = float(width) / float(height);

    for (ar_w = 21; ar_w > 0; --ar_w) {
        for (ar_h = 21; ar_h > 0; --ar_h) {
            if (std::abs(r1 - float(ar_w) / float(ar_h)) / r1 < 0.01) {
                int r = gcd(ar_w, ar_h);
                ar_w /= r;
                ar_h /= r;
                return true;
            }
        }
    }

    return false;
}

void DeviceMonitor::caculateScreenSize()
{
    // 527x296 mm
    QRegExp re(".*([0-9]{3,5})x([0-9]{3,5})\\smm$");
    if (re.exactMatch(m_ScreenSize)) {
        m_Width = re.cap(1).toInt();
        m_Height = re.cap(2).toInt();

        double inch = std::sqrt((m_Width / 2.54) * (m_Width / 2.54) + (m_Height / 2.54) * (m_Height / 2.54)) / 10.0;
        m_ScreenSize = QString("%1 %2(%3mm×%4mm)").arg(QString::number(inch, '0', 1)).arg(translateStr("inch")).arg(m_Width).arg(m_Height);
    }
}

bool DeviceMonitor::caculateScreenSize(const QString &edid)
{
    // edid parse
    EDIDParser edidParse;
    QString errormsg;
    if (!edidParse.setEdid(edid, errormsg))
        return false;
    // 使用edid的厂商信息
    if (!edidParse.vendor().isEmpty())
        m_Vendor = edidParse.vendor();
    double height = edidParse.height();
    double width = edidParse.width();
    if (height <= 0 || width <= 0)
        return false;

    // 比对从hwinfo和xrandr里面获取日期，不一致返回
    if (!m_ProductionWeek.isEmpty() && m_ProductionWeek != edidParse.releaseDate())
        return false;
    m_ProductionWeek = edidParse.releaseDate();

    // 如果从hwinfo和edid里面获取的信息差距很小则使用hwinfo里面的
    // 如果从hwinfo和edid里面获取的信息差距很大则使用edid里面的
    if (fabs(width * 10 - m_Width) < 10 && fabs(height * 10 - m_Height) < 10)
        return true;

    double inch = std::sqrt(height * height + width * width) / 2.54 / 10;
    m_ScreenSize = QString("%1 %2(%3mm×%4mm)").arg(QString::number(inch, '0', 1)).arg(translateStr("inch")).arg(width).arg(height);
    return true;
}

QString DeviceMonitor::getMonitorNameFromEdid(const QString &edid)
{
    EDIDParser edidParse;
    QString errormsg;
    if (!edidParse.setEdid(edid, errormsg))
        return "";

    return edidParse.monitorName();
}

QMap<QString, QStringList> DeviceMonitor::getMonitorResolutionMap(QString rawText, QString key, bool round)
{
    QMap<QString, QStringList> monitorResolutionMap;

    if (!rawText.isEmpty()) {
        QStringList rawLines = rawText.split("\n", QString::SkipEmptyParts);

        // get the resolution
        for (auto line : rawLines) {

            // handel disconnected monitor
            if (line.contains("disconnected", Qt::CaseInsensitive))
                continue;

            // handel connected monitor
            if (!line.startsWith(" ") && line.contains("connected")) {
                QStringList monitorInfoList = line.split(" ", QString::SkipEmptyParts);
                if (monitorInfoList.size() > 0){
                    monitorResolutionMap.insert(monitorInfoList.at(0).trimmed(), QStringList());
                }
            }

            // handel resolution
            if (line.startsWith(" ") && !line.contains("connect") && !line.contains(":")){
                QStringList resolutions = line.trimmed().replace("*", "").replace("+", "").split(" ", QString::SkipEmptyParts);
                if (resolutions.size() >= 2 && monitorResolutionMap.size() > 0) {
                    QString resolution = resolutions.at(0);
                    resolutions.pop_front();

                    for(auto rate : resolutions) {
                        QString realResolution;

                        if (round) {
                            bool ok = false;
                            double realRate = rate.toDouble(&ok);
                            if (ok) {
                                realResolution = tr("%1@%2Hz").arg(resolution).arg(QString::number(realRate, 'g', realRate >=100 ? 3 : 2));
                            }
                        } else {
                            realResolution = tr("%1@%2Hz").arg(resolution).arg(rate);
                        }

                        if (!monitorResolutionMap.value(monitorResolutionMap.lastKey()).contains(realResolution)) {
                            monitorResolutionMap[monitorResolutionMap.lastKey()].append(realResolution);
                        }
                    }
                }
            }
        }
    }

    if (monitorResolutionMap.keys().contains(key)) {
        return QMap<QString, QStringList>{{key, monitorResolutionMap.value(key)}};
    } else {
        monitorResolutionMap.clear();
    }

    return monitorResolutionMap;
}
