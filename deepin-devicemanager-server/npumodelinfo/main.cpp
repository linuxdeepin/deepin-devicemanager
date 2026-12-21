// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QMap>
#include <QTextStream>
#include <iostream>

// sysfs root: debug build uses /tmp/sys, release uses /sys
#ifdef QT_DEBUG
static const QString kSysfsRoot = "/tmp/sys";
#else
static const QString kSysfsRoot = "/sys";
#endif

static const QString kPciDevicesPath = kSysfsRoot + "/bus/pci/devices";

// Output key names (English, consistent with DeviceNpu field labels)
static const char *kName             = "Name";
static const char *kModel            = "Model";
static const char *kVendor           = "Vendor";
static const char *kPeakCompute      = "Peak Compute";
static const char *kMemoryCapacity   = "Memory Capacity";
static const char *kMemoryType       = "Memory Type";
static const char *kMemoryBandwidth  = "Memory Bandwidth";
static const char *kCoreFrequency    = "Core Frequency";
static const char *kMemoryFrequency  = "Memory Frequency";
static const char *kPower            = "Power";
static const char *kPcieLinkSpeed    = "PCIe Link Speed";
static const char *kPcieLinkWidth    = "PCIe Link Width";
static const char *kDriverVersion    = "Driver Version";
static const char *kFirmwareVersion  = "Firmware Version";
static const char *kSerialNumber     = "Serial Number";
static const char *kPciId            = "PCI ID";
static const char *kSubsystemId      = "Subsystem ID";
static const char *kBdf              = "BDF";
static const char *kPhysicalBoardId  = "Physical Board ID";
static const char *kTemperature      = "Temperature";
static const char *kChipArea         = "Chip Area";
static const char *kProcessNode      = "Process Node";
static const char *kTransistorCount  = "Transistor Count";

struct NpuField {
    const char *fileName;
    const char *keyName;
    // conversion type: 0 = none, 1 = KB->GB, 2 = MB/s->GB/s, 3 = KHz->MHz,
    //                   4 = mW->W, 5 = temp x0.001, 6 = area /100,
    //                   7 = node /100, 8 = transistor /1e9 (billion)
    int convert;
};

static const NpuField kFields[] = {
    {"name",             kName,             0},
    {"model",            kModel,            0},
    {"vendor",           kVendor,           0},
    {"peak_compute",     kPeakCompute,      0},
    {"memory_capacity",  kMemoryCapacity,   1},
    {"memory_type",      kMemoryType,       0},
    {"memory_bandwidth", kMemoryBandwidth,  2},
    {"core_frequency",   kCoreFrequency,    3},
    {"memory_frequency", kMemoryFrequency,  3},
    {"power",            kPower,            4},
    {"pcie_link_speed",  kPcieLinkSpeed,    0},
    {"pcie_link_width",  kPcieLinkWidth,    0},
    {"driver_version",   kDriverVersion,    0},
    {"firmware_version", kFirmwareVersion,  0},
    {"serial_number",    kSerialNumber,     0},
    {"pci_id",           kPciId,            0},
    {"subsystem_id",     kSubsystemId,      0},
    {"bdf",              kBdf,              0},
    {"physical_board_id",kPhysicalBoardId,  0},
    {"temperature",      kTemperature,      5},
    {"chip_area",        kChipArea,         6},
    {"process_node",     kProcessNode,      7},
    {"transistor_count", kTransistorCount,  8},
};

static const int kFieldCount = sizeof(kFields) / sizeof(kFields[0]);

static QString convertValue(int type, const QString &raw)
{
    bool ok = false;
    double val = 0.0;
    switch (type) {
    case 0:
        return raw;
    case 1: // KB -> GB
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / (1024.0 * 1024.0), 'f', 2) + "GB";
    case 2: // MB/s -> GB/s
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 1024.0, 'f', 2) + "GB/s";
    case 3: // KHz -> MHz
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 1000.0, 'f', 0) + "MHz";
    case 4: // mW -> W
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 1000.0, 'f', 2) + "W";
    case 5: // temperature x0.001 -> °C
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val * 0.001, 'f', 1) + "°C";
    case 6: // chip_area /100 -> mm²
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 100.0, 'f', 2) + "mm²";
    case 7: // process_node /100 -> nm
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 100.0, 'f', 2) + "nm";
    case 8: // transistor_count /1e9 -> billion
        val = raw.toDouble(&ok);
        if (!ok) return raw;
        return QString::number(val / 1e9, 'f', 2) + "B";
    default:
        return raw;
    }
}

static bool readNpuInfo(const QString &npuinfoDir, QMap<QString, QString> &mapInfo)
{
    bool anyRead = false;
    for (int i = 0; i < kFieldCount; ++i) {
        const NpuField &field = kFields[i];
        QString filePath = npuinfoDir + "/" + QString::fromUtf8(field.fileName);
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        QString raw = QString::fromUtf8(file.readAll()).trimmed();
        file.close();
        if (raw.isEmpty())
            continue;
        QString converted = convertValue(field.convert, raw);
        mapInfo.insert(QString::fromUtf8(field.keyName), converted);
        anyRead = true;
    }
    return anyRead;
}

int main(int argc, char *argv[])
{
    Q_UNUSED(argc)
    Q_UNUSED(argv)

    QDir pciDir(kPciDevicesPath);
    if (!pciDir.exists())
        return 1;

    bool first = true;
    const QFileInfoList bdfList = pciDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &bdfInfo : bdfList) {
        QString npuinfoPath = bdfInfo.filePath() + "/npuinfo";
        if (!QDir(npuinfoPath).exists())
            continue;

        QMap<QString, QString> mapInfo;
        // BDF comes from the directory name
        mapInfo.insert(QString::fromUtf8(kBdf), bdfInfo.fileName());

        if (!readNpuInfo(npuinfoPath, mapInfo))
            continue;

        // If bdf file also exists inside npuinfo, it overrides directory name
        // (readNpuInfo already handles this since bdf is in the field list)

        if (!first)
            std::cout << "\n";
        first = false;

        for (auto it = mapInfo.begin(); it != mapInfo.end(); ++it)
            std::cout << it.key().toStdString() << ": " << it.value().toStdString() << std::endl;
    }
    return 0;
}
