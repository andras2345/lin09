// SPDX-License-Identifier: GPL-2.0-or-later
#include "data.h"
#include "../controlpanel/parts.h"
#include "system.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimeZone>

using namespace Lin09;

namespace
{
const QStringList ItemValue{"Item", "Value"};

QString whole(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
/// The value after "name:" or "name=" in the output of a program
QString after(const QString &text, const QString &name)
{
    const auto m = QRegularExpression("^\\s*" + QRegularExpression::escape(name) + "\\s*[:=]\\s*(.*)$", QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption).match(text);
    return m.captured(1).trimmed().remove('"');
}
QJsonDocument json(const QString &program, const QStringList &args) { return QJsonDocument::fromJson(output(program, args, 8000).toUtf8()); }
QString dmi(const char *name) { return firstLine(QString("/sys/class/dmi/id/") + name); }
/// Every line "name: value" of a text as a row
Rows lines(const QString &text, QChar between = ':')
{
    Rows r;
    for (const auto &l : text.split('\n'))
        if (const int at = l.indexOf(between); at > 0)
            r << QStringList{l.left(at).trimmed(), l.mid(at + 1).trimmed()};
        else if (!l.trimmed().isEmpty())
            r << QStringList{l.trimmed(), {}};
    return r;
}

Page summary()
{
    Rows r;
    const auto os = whole("/etc/os-release"), cpu = output("lscpu"), memory = whole("/proc/meminfo");
    const auto kb = [&memory](const char *name) { return after(memory, name).section(' ', 0, 0).toLongLong() * 1024; };
    r << QStringList{"OS Name", after(os, "NAME")} << QStringList{"Version", after(os, "VERSION")} << QStringList{"Based on", "Fedora Linux " + after(os, "VERSION_ID")} << QStringList{"Kernel", firstLine("/proc/sys/kernel/osrelease")};
    r << QStringList{"System Name", QSysInfo::machineHostName()} << QStringList{"System Manufacturer", dmi("sys_vendor")} << QStringList{"System Model", (dmi("product_name") + " " + dmi("product_version")).trimmed()};
    const auto arch = QSysInfo::currentCpuArchitecture();
    r << QStringList{"System Type", arch == "x86_64" ? QStringLiteral("x64-based PC") : arch};
    r << QStringList{"Processor", QStringLiteral("%1, %2 Core(s), %3 Logical Processor(s)").arg(after(cpu, "Model name")).arg(qMax(1, after(cpu, "Core(s) per socket").toInt()) * qMax(1, after(cpu, "Socket(s)").toInt())).arg(after(cpu, "CPU(s)"))};
    const auto day = QDate::fromString(dmi("bios_date"), "MM/dd/yyyy");
    QStringList bios{dmi("bios_vendor"), dmi("bios_version"), day.isValid() ? dateText(day) : dmi("bios_date")};
    bios.removeAll(QString());
    r << QStringList{"BIOS Version/Date", bios.join(", ")};
    r << QStringList{"Main Board", (dmi("board_vendor") + " " + dmi("board_name")).trimmed()};
    const bool uefi = QFile::exists("/sys/firmware/efi");
    r << QStringList{"BIOS Mode", uefi ? "UEFI" : "Legacy"};
    QFile secure("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
    r << QStringList{"Secure Boot", !uefi ? "Not supported" : secure.open(QIODevice::ReadOnly) && secure.readAll().endsWith('\1') ? "On" : "Off"};
    r << QStringList{"Boot Device", output("findmnt", {"-no", "SOURCE", "/boot"}).trimmed()} << QStringList{"System Device", output("findmnt", {"-no", "SOURCE", "/"}).trimmed()};
    r << QStringList{"Locale", QLocale().nativeLanguageName() + " (" + QLocale().name() + ")"} << QStringList{"User Name", qEnvironmentVariable("USER")} << QStringList{"Time Zone", QTimeZone::systemTimeZone().displayName(QDateTime::currentDateTime())};
    r << QStringList{"Total Physical Memory", sizeText(kb("MemTotal"))} << QStringList{"Available Physical Memory", sizeText(kb("MemAvailable"))};
    r << QStringList{"Total Virtual Memory", sizeText(kb("MemTotal") + kb("SwapTotal"))} << QStringList{"Available Virtual Memory", sizeText(kb("MemAvailable") + kb("SwapFree"))} << QStringList{"Page File Space", sizeText(kb("SwapTotal"))};
    const auto up = whole("/proc/uptime").section('.', 0, 0).toLongLong();
    r << QStringList{"Started", dateText(QDateTime::currentDateTime().addSecs(-up))};
    r.removeIf([](const QStringList &x) { return x[1].isEmpty(); });
    return {ItemValue, r};
}

Page interrupts()
{
    Rows r;
    for (const auto &l : whole("/proc/interrupts").split('\n').mid(1)) {
        const auto w = l.simplified().split(' ');
        if (w.size() < 3)
            continue;
        qint64 n = 0;
        int i = 1;
        for (bool ok = true; i < w.size(); ++i) {
            const auto x = w[i].toLongLong(&ok);
            if (!ok)
                break;
            n += x;
        }
        r << QStringList{"IRQ " + w[0].chopped(1), w.mid(i).join(' '), QLocale().toString(n)};
    }
    return {{"Resource", "Device", "Count"}, r};
}
Page processor()
{
    auto r = lines(output("lscpu"));
    r.removeIf([](const QStringList &x) { return x[0] == "Flags"; });
    for (const auto &dir : QDir("/sys/devices/system/cpu/vulnerabilities").entryInfoList(QDir::Files))
        r.removeIf([&](const QStringList &x) { return x[0].contains(QString(dir.fileName()).replace('_', ' '), Qt::CaseInsensitive); }), r << QStringList{"Protection: " + dir.fileName().replace('_', ' '), firstLine(dir.filePath())};
    return {ItemValue, r};
}
Page memory() { return {ItemValue, lines(whole("/proc/meminfo"))}; }

/// Without values that nobody knows, and without empty lines at the beginning
Page tidy(Page p)
{
    p.rows.removeIf([](const QStringList &x) { return !x[0].isEmpty() && x[1].isEmpty(); });
    while (!p.rows.isEmpty() && p.rows[0][0].isEmpty())
        p.rows.removeFirst();
    return p;
}

/// The parts of some groups of the Device Manager, one below the other
Page devices(const QStringList &groups)
{
    Rows r;
    for (const auto &p : parts()) {
        if (!groups.contains(p.group))
            continue;
        if (!r.isEmpty())
            r << QStringList{{}, {}};
        r << QStringList{"Name", p.name} << QStringList{"Manufacturer", p.maker} << QStringList{"Status", p.noDriver ? "No driver" : "OK"} << QStringList{"Driver", p.driver} << QStringList{"Location", p.place} << QStringList{"Device ID", p.id};
        for (const auto &[name, value] : p.more)
            r << QStringList{name, value};
    }
    return tidy({ItemValue, r});
}
Page problems()
{
    Rows r;
    for (const auto &p : parts())
        if (p.noDriver)
            r << QStringList{p.name, p.id, "No driver"};
    return {{"Device", "Device ID", "Problem"}, r};
}

/// Name, size and the way it is connected, as the maker has written it into the screen
void screens(Rows &r)
{
    for (const auto &dir : QDir("/sys/class/drm").entryInfoList({"card*-*"}, QDir::Dirs)) {
        QFile f(dir.filePath() + "/edid");
        if (firstLine(dir.filePath() + "/status") != "connected")
            continue;
        QString name;
        double w = 0, h = 0;
        if (f.open(QIODevice::ReadOnly)) {
            const auto e = f.readAll();
            if (e.size() >= 128) {
                w = quint8(e[21]), h = quint8(e[22]);
                const int maker = quint8(e[8]) << 8 | quint8(e[9]);
                name = QString(QChar('A' - 1 + (maker >> 10 & 31))) + QChar('A' - 1 + (maker >> 5 & 31)) + QChar('A' - 1 + (maker & 31));
                for (int at = 54; at < 126; at += 18)
                    if (!e[at] && !e[at + 1] && quint8(e[at + 3]) == 0xfc)
                        name += " " + QString::fromLatin1(e.mid(at + 5, 13)).section('\n', 0, 0).trimmed();
            }
        }
        r << QStringList{{}, {}} << QStringList{"Screen", name.isEmpty() ? QStringLiteral("Unknown") : name} << QStringList{"Connected to", dir.fileName().section('-', 1)} << QStringList{"Resolution", firstLine(dir.filePath() + "/modes")};
        if (w && h)
            r << QStringList{"Size", QStringLiteral("%1 x %2 cm (%3 inches)").arg(w).arg(h).arg(QLocale().toString(std::sqrt(w * w + h * h) / 2.54, 'f', 1))};
    }
}
Page display()
{
    auto page = devices({"Display adapters"});
    screens(page.rows);
    const auto gl = output("glxinfo", {"-B"}, 8000);
    page.rows << QStringList{{}, {}} << QStringList{"OpenGL renderer", after(gl, "OpenGL renderer string")} << QStringList{"OpenGL version", after(gl, "OpenGL core profile version string")} << QStringList{"Direct rendering", after(gl, "direct rendering")};
    const auto vulkan = output("vulkaninfo", {"--summary"}, 8000);
    static const QRegularExpression gpu("^GPU\\d+:", QRegularExpression::MultilineOption);
    for (const auto &x : vulkan.split(gpu).mid(1))
        page.rows << QStringList{"Vulkan device", after(x, "deviceName")} << QStringList{"Vulkan version", after(x, "apiVersion")} << QStringList{"Vulkan driver", (after(x, "driverName") + " " + after(x, "driverInfo")).trimmed()};
    const auto cl = output("clinfo", {"--list"}, 8000);
    if (!cl.trimmed().isEmpty())
        page.rows << QStringList{"OpenCL", cl.simplified()};
    QStringList profiles;
    for (const auto &l : output("vainfo", {}, 8000).split('\n'))
        if (l.contains("VAProfile"))
            profiles << l.section(':', 0, 0).trimmed().mid(9);
    profiles.removeDuplicates();
    page.rows << QStringList{"Video acceleration", profiles.isEmpty() ? QStringLiteral("None") : profiles.join(", ")};
    return tidy(page);
}

Page sound()
{
    auto page = devices({"Sound controllers"});
    for (const auto what : {"sinks", "sources"})
        for (const auto &v : json("pactl", {"-f", "json", "list", what}).array()) {
            const auto o = v.toObject(), p = o["properties"].toObject();
            if (o["name"].toString().endsWith(".monitor"))
                continue;
            page.rows << QStringList{{}, {}} << QStringList{QString(what) == "sinks" ? "Playback device" : "Recording device", o["description"].toString()} << QStringList{"Format", o["sample_specification"].toString()} << QStringList{"Connection", p["device.bus"].toString()} << QStringList{"Codec", p["api.bluez5.codec"].toString()};
        }
    page.rows << QStringList{{}, {}} << QStringList{"Sound server", after(output("pactl", {"info"}), "Server Name")};
    return tidy(page);
}

Page adapters()
{
    auto page = devices({"Network adapters"});
    for (const auto &v : json("ip", {"-j", "addr"}).array()) {
        const auto o = v.toObject();
        page.rows << QStringList{{}, {}} << QStringList{"Interface", o["ifname"].toString()} << QStringList{"State", o["operstate"].toString().toLower()} << QStringList{"MAC Address", o["address"].toString()} << QStringList{"MTU", QString::number(o["mtu"].toInt())};
        for (const auto &a : o["addr_info"].toArray())
            page.rows << QStringList{a.toObject()["family"].toString() == "inet" ? "IP Address" : "IPv6 Address", a.toObject()["local"].toString() + "/" + QString::number(a.toObject()["prefixlen"].toInt())};
        const auto driver = QFileInfo(QFile::symLinkTarget("/sys/class/net/" + o["ifname"].toString() + "/device/driver")).fileName();
        if (!driver.isEmpty())
            page.rows << QStringList{"Driver", driver};
    }
    return tidy(page);
}

Page drives()
{
    Rows r;
    std::function<void(const QJsonArray &, int)> walk = [&](const QJsonArray &all, int depth) {
        for (const auto &v : all) {
            const auto o = v.toObject();
            const auto name = o["name"].toString();
            if (depth == 0 && (name.startsWith("loop") || name.startsWith("zram")))
                continue;
            const auto at = o["mountpoints"].toArray();
            QStringList where;
            for (const auto &m : at)
                if (!m.toString().isEmpty())
                    where << m.toString();
            r << QStringList{QString(depth * 4, ' ') + name, o["model"].toString().trimmed() + o["label"].toString(), o["fstype"].toString(), sizeText(o["size"].toInteger()), o["fsavail"].isNull() ? QString() : sizeText(o["fsavail"].toInteger()), where.join(", ")};
            walk(o["children"].toArray(), depth + 1);
        }
    };
    walk(json("lsblk", {"-Jbo", "NAME,MODEL,LABEL,FSTYPE,SIZE,FSAVAIL,MOUNTPOINTS"}).object()["blockdevices"].toArray(), 0);
    return {{"Drive", "Description", "File System", "Size", "Free Space", "Folder"}, r};
}
Page health()
{
    Rows r;
    const Managed all = Bus{"org.freedesktop.UDisks2", "/"}.managed("/org/freedesktop/UDisks2");
    for (const auto &o : all) {
        const auto d = o.value("org.freedesktop.UDisks2.Drive");
        if (d.isEmpty() || !d["Size"].toULongLong())
            continue;
        if (!r.isEmpty())
            r << QStringList{{}, {}};
        r << QStringList{"Drive", (d["Vendor"].toString() + " " + d["Model"].toString()).trimmed()} << QStringList{"Size", sizeText(d["Size"].toLongLong())} << QStringList{"Serial number", d["Serial"].toString()} << QStringList{"Firmware", d["Revision"].toString()};
        r << QStringList{"Connection", d["ConnectionBus"].toString().toUpper()} << QStringList{"Kind", d["Removable"].toBool() ? "Removable" : d["RotationRate"].toInt() ? QStringLiteral("Hard disk, %1 rpm").arg(d["RotationRate"].toInt()) : QStringLiteral("Solid state drive")};
        const auto warm = [&r](double kelvin) {
            if (kelvin > 0)
                r << QStringList{"Temperature", QStringLiteral("%1 °C").arg(qRound(kelvin - 273.15))};
        };
        if (const auto a = o.value("org.freedesktop.UDisks2.Drive.Ata"); a["SmartSupported"].toBool()) {
            r << QStringList{"Health", a["SmartFailing"].toBool() ? "May fail soon. Copy your files to another drive." : "Good"};
            warm(a["SmartTemperature"].toDouble());
            r << QStringList{"Bad sectors", QString::number(qMax<qint64>(0, a["SmartNumBadSectors"].toLongLong()))} << QStringList{"Time in use", QLocale().toString(a["SmartPowerOnSeconds"].toULongLong() / 3600) + " hours"};
        } else if (const auto n = o.value("org.freedesktop.UDisks2.NVMe.Controller"); !n.isEmpty()) {
            const auto bad = n["SmartCriticalWarning"].toStringList();
            r << QStringList{"Health", bad.isEmpty() ? QStringLiteral("Good") : "Warning: " + bad.join(", ")};
            warm(n["SmartTemperature"].toDouble());
            r << QStringList{"Time in use", QLocale().toString(n["SmartPowerOnHours"].toULongLong()) + " hours"};
        } else
            r << QStringList{"Health", "Not reported by this drive"};
    }
    return tidy({ItemValue, r});
}

Page sensors()
{
    Rows r;
    const auto chips = json("sensors", {"-j"}).object();
    for (auto c = chips.begin(); c != chips.end(); ++c) {
        const auto o = c->toObject();
        for (auto s = o.begin(); s != o.end(); ++s) {
            const auto values = s->toObject();
            for (auto v = values.begin(); v != values.end(); ++v) {
                if (!v.key().endsWith("_input") && !v.key().endsWith("_average"))
                    continue;
                const auto k = v.key();
                const auto unit = k.startsWith("temp") ? " °C" : k.startsWith("fan") ? " rpm" : k.startsWith("in") ? " V" : k.startsWith("power") ? " W" : k.startsWith("curr") ? " A" : "";
                r << QStringList{c.key(), s.key(), QLocale().toString(v->toDouble(), 'f', k.startsWith("fan") ? 0 : 1) + unit};
            }
        }
    }
    return {{"Device", "Sensor", "Value"}, r};
}
Page firmware()
{
    Rows r;
    const auto o = json("fwupdtool", {"security", "--json"}).object();
    for (const auto &v : o["SecurityAttributes"].toArray()) {
        const auto a = v.toObject();
        r << QStringList{a["Name"].toString(a["AppstreamId"].toString()), a["HsiResult"].toString().replace('-', ' '), QString::number(a["HsiLevel"].toInt())};
    }
    return {{"Protection", "State", "Level"}, r};
}

Page drivers()
{
    Rows r;
    for (const auto &l : whole("/proc/modules").split('\n', Qt::SkipEmptyParts)) {
        const auto w = l.split(' ');
        r << QStringList{w[0], sizeText(w.value(1).toLongLong()), w.value(2), w.value(3) == "-" ? QString() : w.value(3).chopped(1).replace(',', ", ")};
    }
    std::sort(r.begin(), r.end());
    return {{"Name", "Size", "Used", "By"}, r};
}
Page variables()
{
    Rows r;
    const auto e = QProcessEnvironment::systemEnvironment();
    for (const auto &k : e.keys())
        r << QStringList{k, e.value(k), qEnvironmentVariable("USER")};
    std::sort(r.begin(), r.end());
    return {{"Variable", "Value", "User Name"}, r};
}
Page tasks()
{
    Rows r;
    for (const auto &l : output("ps", {"-eo", "pid,user:32,nice,rss,lstart,comm", "--no-headers", "--sort=comm"}, 8000).split('\n', Qt::SkipEmptyParts)) {
        const auto w = l.simplified().split(' ');
        if (w.size() > 9)
            r << QStringList{w.mid(9).join(' '), w[0], w[1], w[2], sizeText(w[3].toLongLong() * 1024), w.mid(4, 5).join(' ')};
    }
    return {{"Name", "Process ID", "User", "Priority", "Memory", "Start Time"}, r};
}
Page services()
{
    Rows r;
    QHash<QString, QString> start;
    for (const auto &v : json("systemctl", {"list-unit-files", "--type=service", "-o", "json"}).array())
        start[v.toObject()["unit_file"].toString()] = v.toObject()["state"].toString();
    for (const auto &v : json("systemctl", {"list-units", "--type=service", "--all", "-o", "json"}).array()) {
        const auto o = v.toObject();
        const auto unit = o["unit"].toString(), active = o["active"].toString(), how = start.value(unit);
        r << QStringList{o["description"].toString(), unit, active == "active" ? "Running" : active == "failed" ? "Failed" : "Stopped", how == "enabled" ? "Auto" : how == "disabled" ? "Manual" : how == "masked" ? "Disabled" : how};
    }
    std::sort(r.begin(), r.end(), [](const QStringList &a, const QStringList &b) { return QString::localeAwareCompare(a[0], b[0]) < 0; });
    return {{"Display Name", "Name", "State", "Start Mode"}, r};
}
Page windows() { return {ItemValue, lines(Bus{"org.kde.KWin", "/KWin", true}.ask("org.kde.KWin", "supportInformation", {}, 8000).toString())}; }
Page wayland()
{
    Rows r;
    static const QRegularExpression line("interface: '([^']+)',\\s+version:\\s+(\\d+)");
    for (auto i = line.globalMatch(output("wayland-info", {}, 8000)); i.hasNext();) {
        const auto m = i.next();
        r << QStringList{m.captured(1), m.captured(2)};
    }
    return {{"Interface", "Version"}, r};
}
Page shares()
{
    Rows r;
    QStringList now;
    for (const auto &l : output("net", {"usershare", "info", "--long"}).split('\n'))
        if (l.startsWith('['))
            now = {l.mid(1).section(']', 0, 0), {}, {}};
        else if (l.startsWith("path=") && !now.isEmpty())
            now[1] = l.mid(5), r << now;
    return {{"Name", "Path", {}}, r};
}
Page printers()
{
    Rows r;
    for (const auto &l : output("lpstat", {"-v"}).split('\n', Qt::SkipEmptyParts))
        r << QStringList{l.section(' ', 2).section(':', 0, 0), l.section(':', 1).trimmed()};
    return {{"Name", "Port"}, r};
}
}

const QList<Topic> &topics()
{
    static const QList<Topic> l{
        {"summary", "System Summary", 0, summary},
        {"", "Hardware Resources", 1, {}}, {"interrupts", "Interrupts (IRQs)", 2, interrupts}, {"processor", "Processor", 2, processor}, {"memory", "Memory", 2, memory}, {"sensors", "Sensors", 2, sensors},
        {"", "Components", 1, {}},
        {"sound", "Sound Device", 2, sound}, {"display", "Display", 2, display},
        {"input", "Input", 2, [] { return devices({"Keyboards", "Mice and other pointing devices", "Input devices"}); }},
        {"network", "Network Adapter", 2, adapters}, {"drives", "Drives", 2, drives}, {"storage", "Disks", 2, health},
        {"printing", "Printing", 2, printers}, {"cameras", "Cameras", 2, [] { return devices({"Cameras"}); }}, {"bluetooth", "Bluetooth", 2, [] { return devices({"Bluetooth Radios"}); }},
        {"usb", "USB", 2, [] { return devices({"Universal Serial Bus controllers", "USB devices", "Portable Devices"}); }}, {"pci", "Main Board", 2, [] { return devices({"System devices", "Storage controllers", "Firmware"}); }},
        {"problems", "Problem Devices", 2, problems}, {"firmware", "Protection of the Firmware", 2, firmware},
        {"", "Software Environment", 1, {}},
        {"drivers", "System Drivers", 2, drivers}, {"variables", "Environment Variables", 2, variables}, {"shares", "Shared Folders", 2, shares}, {"tasks", "Running Tasks", 2, tasks}, {"services", "Services", 2, services},
        {"windows", "Window Manager", 2, windows}, {"wayland", "Wayland", 2, wayland},
    };
    return l;
}
