// SPDX-License-Identifier: GPL-2.0-or-later
#include "parts.h"
#include "system.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QScreen>

using namespace Lin09;

const QList<QPair<QString, QString>> &groups()
{
    static const QList<QPair<QString, QString>> l{{"Batteries", "battery"}, {"Bluetooth Radios", "lin09-bluetooth"}, {"Cameras", "camera-web"}, {"Computer", "computer"}, {"Disk drives", "drive-harddisk"}, {"Display adapters", "video-display"}, {"Firmware", "lin09-chip"}, {"Input devices", "input-tablet"}, {"Keyboards", "input-keyboard"}, {"Mice and other pointing devices", "input-mouse"}, {"Monitors", "video-display"}, {"Network adapters", "lin09-lan"}, {"Other devices", "dialog-question"}, {"Portable Devices", "phone"}, {"Processors", "lin09-chip"}, {"Sensors", "lin09-sensor"}, {"Sound controllers", "audio-card"}, {"Storage controllers", "media-flash"}, {"System devices", "computer"}, {"Universal Serial Bus controllers", "drive-removable-media-usb"}, {"USB devices", "drive-removable-media-usb"}};
    return l;
}

static QString link(const QString &path) { return QFileInfo(QFile::symLinkTarget(path)).fileName(); }

QList<Part> parts()
{
    QList<Part> l;
    // the cards and chips on the main board
    for (const auto &block : output("lspci", {"-vmmknnD"}).split("\n\n", Qt::SkipEmptyParts)) {
        QHash<QString, QString> v;
        for (const auto &line : block.split('\n'))
            v[line.section(':', 0, 0)] = line.section(':', 1).trimmed();
        const auto plain = [](const QString &s) { return s.section(" [", 0, -2).isEmpty() ? s : s.section(" [", 0, -2); };
        const auto number = [](const QString &s) { return s.section('[', -1).chopped(1); };
        Part p;
        p.name = plain(v["Device"]), p.maker = plain(v["Vendor"]), p.driver = v["Driver"], p.place = "PCI " + v["Slot"], p.id = "PCI\\VEN_" + number(v["Vendor"]).toUpper() + "&DEV_" + number(v["Device"]).toUpper();
        const auto c = number(v["Class"]);
        const auto k = c.left(2);
        p.group = k == "03" ? "Display adapters" : k == "02" ? "Network adapters" : k == "04" ? "Sound controllers" : k == "01" ? "Storage controllers" : c == "0c03" ? "Universal Serial Bus controllers" : c == "0d11" ? "Bluetooth Radios" : k == "11" ? "Sensors" : "System devices";
        // bridges and memory work without one
        p.noDriver = p.driver.isEmpty() && QStringList{"01", "02", "03", "04", "0c", "0d"}.contains(k) && c != "0c05";
        p.more = {{"Class", v["Class"]}, {"Subsystem", (plain(v["SVendor"]) + " " + v["SDevice"]).trimmed()}, {"Revision", v["Rev"]}, {"Kernel modules", v["Module"]}};
        l << p;
    }
    // what is plugged in, and what the maker has wired up inside
    const QDir usb("/sys/bus/usb/devices");
    for (const auto &n : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto at = usb.filePath(n) + "/";
        if (n.contains(':'))
            continue;
        Part p;
        p.id = "USB\\VID_" + firstLine(at + "idVendor").toUpper() + "&PID_" + firstLine(at + "idProduct").toUpper();
        p.name = firstLine(at + "product"), p.maker = firstLine(at + "manufacturer");
        if (p.name.isEmpty())
            p.name = output("lsusb", {"-d", firstLine(at + "idVendor") + ":" + firstLine(at + "idProduct")}).section('\n', 0, 0).section(' ', 6);
        QStringList drivers, kinds;
        for (const auto &i : QDir(at).entryList({n + ":*"}, QDir::Dirs)) {
            drivers << link(at + i + "/driver");
            kinds << firstLine(at + i + "/bInterfaceClass");
        }
        drivers.removeAll(QString()), drivers.removeDuplicates();
        p.driver = drivers.join(", "), p.place = "USB " + n;
        const bool hub = firstLine(at + "bDeviceClass") == "09";
        p.group = hub ? "Universal Serial Bus controllers" : kinds.contains("e0") ? "Bluetooth Radios" : kinds.contains("0e") ? "Cameras" : kinds.contains("01") ? "Sound controllers" : kinds.contains("06") ? "Portable Devices" : kinds.contains("08") ? "Storage controllers" : "USB devices";
        p.noDriver = !hub && drivers.isEmpty();
        p.more = {{"USB version", firstLine(at + "version").trimmed()}, {"Speed", firstLine(at + "speed") + " Mbit/s"}, {"Largest current", firstLine(at + "bMaxPower")}, {"Serial number", firstLine(at + "serial")}};
        l << p;
    }
    QFile in("/proc/bus/input/devices");
    if (in.open(QIODevice::ReadOnly))
        for (const auto &block : QString::fromUtf8(in.readAll()).split("\n\n", Qt::SkipEmptyParts)) {
            Part p;
            QString handlers, ev;
            for (const auto &line : block.split('\n')) {
                if (line.startsWith("N: Name="))
                    p.name = line.section('"', 1, -2);
                else if (line.startsWith("H: Handlers="))
                    handlers = line.mid(12);
                else if (line.startsWith("S: Sysfs="))
                    p.place = line.mid(9);
                else if (line.startsWith("I: "))
                    p.id = line.mid(3);
                else if (line.startsWith("B: EV="))
                    ev = line.mid(6);
            }
            p.driver = link("/sys" + p.place + "/device/driver");
            p.group = handlers.contains("mouse") ? "Mice and other pointing devices" : handlers.contains("kbd") && ev.trimmed() == "120013" ? "Keyboards" : "Input devices";
            if (!p.name.isEmpty())
                l << p;
        }
    const QDir block("/sys/block");
    for (const auto &n : block.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto at = block.filePath(n) + "/";
        if (n.startsWith("loop") || n.startsWith("ram") || n.startsWith("zram") || n.startsWith("dm-") || n.startsWith("md"))
            continue;
        Part p;
        p.group = "Disk drives", p.name = firstLine(at + "device/model"), p.maker = firstLine(at + "device/vendor");
        if (p.name.isEmpty())
            p.name = "Drive " + n;
        p.driver = link(at + "device/driver");
        p.place = "/dev/" + n;
        p.more = {{"Size", sizeText(firstLine(at + "size").toLongLong() * 512)}, {"Kind", firstLine(at + "queue/rotational") == "0" ? "Without moving parts (SSD)" : "Hard disk"}, {"Firmware", firstLine(at + "device/firmware_rev")}, {"Scheduler", firstLine(at + "queue/scheduler")}};
        l << p;
    }
    QFile cpu("/proc/cpuinfo");
    if (cpu.open(QIODevice::ReadOnly))
        for (const auto &x : QString::fromUtf8(cpu.readAll()).split("\n\n", Qt::SkipEmptyParts)) {
            QHash<QString, QString> v;
            for (const auto &line : x.split('\n'))
                v[line.section(':', 0, 0).trimmed()] = line.section(':', 1).trimmed();
            if (!v["processor"].isEmpty())
                l << Part{"Processors", v["model name"].isEmpty() ? "Processor" : v["model name"], v["vendor_id"], link("/sys/devices/system/cpu/cpu" + v["processor"] + "/driver"), "Thread " + v["processor"] + ", core " + v["core id"], {}, false, {{"Microcode", v["microcode"]}, {"Cache", v["cache size"]}, {"Speed now", v["cpu MHz"] + " MHz"}}};
        }
    for (const auto *s : QGuiApplication::screens())
        l << Part{"Monitors", (s->manufacturer() + " " + s->model()).trimmed().isEmpty() ? s->name() : (s->manufacturer() + " " + s->model()).trimmed(), s->manufacturer(), {}, s->name(), s->serialNumber(), false, {{"Size", QString("%1 x %2 mm").arg(s->physicalSize().width()).arg(s->physicalSize().height())}}};
    const QDir power("/sys/class/power_supply");
    for (const auto &n : power.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto at = power.filePath(n) + "/";
        const bool battery = firstLine(at + "type") == "Battery";
        const auto model = firstLine(at + "model_name");
        Part p{"Batteries", battery ? (model.isEmpty() ? "Battery " + n : "Battery " + model) : "AC Adapter (" + n + ")", firstLine(at + "manufacturer"), link(at + "device/driver"), n, {}, false, {}};
        if (battery)
            for (const auto &[t, full, design] : {std::tuple{"mWh", "energy_full", "energy_full_design"}, {"mAh", "charge_full", "charge_full_design"}})
                if (const auto d = firstLine(at + design).toLongLong()) {
                    const auto f = firstLine(at + full).toLongLong();
                    p.more << qMakePair(QStringLiteral("Capacity when new"), QString("%1 %2").arg(d / 1000).arg(t)) << qMakePair(QStringLiteral("Capacity now"), QString("%1 %2 (%3%)").arg(f / 1000).arg(t).arg(100 * f / d));
                }
        if (battery)
            p.more << qMakePair(QStringLiteral("Charge cycles"), firstLine(at + "cycle_count"));
        l << p;
    }
    const auto board = firstLine("/sys/class/dmi/id/product_name");
    l << Part{"Computer", board.isEmpty() ? QStringLiteral("ACPI x64-based PC") : board, firstLine("/sys/class/dmi/id/sys_vendor"), {}, "Main board " + firstLine("/sys/class/dmi/id/board_name"), {}, false, {}};
    l << Part{"Firmware", "System Firmware", firstLine("/sys/class/dmi/id/bios_vendor"), {}, QFileInfo::exists("/sys/firmware/efi") ? "UEFI" : "BIOS", {}, false, {{"Version", firstLine("/sys/class/dmi/id/bios_version")}, {"Date", firstLine("/sys/class/dmi/id/bios_date")}}};
    return l;
}
