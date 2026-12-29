// SPDX-License-Identifier: GPL-2.0-or-later
#include "store.h"
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QFile>
#include <QStorageInfo>
#include <algorithm>
#include <memory>
#include <tuple>

using namespace Lin09;
using namespace UD;

/// Smaller gaps between partitions are only there because partitions start at whole megabytes
static constexpr qint64 smallest = 4ll << 20;

struct ResizeAnswer {
    bool yes = false;
    qulonglong flags = 0;
    QString missing;
};
Q_DECLARE_METATYPE(ResizeAnswer)
static QDBusArgument &operator<<(QDBusArgument &a, const ResizeAnswer &r)
{
    a.beginStructure();
    a << r.yes << r.flags << r.missing;
    a.endStructure();
    return a;
}
static const QDBusArgument &operator>>(const QDBusArgument &a, ResizeAnswer &r)
{
    a.beginStructure();
    a >> r.yes >> r.flags >> r.missing;
    a.endStructure();
    return a;
}

QString fsName(const QString &type, const QString &version)
{
    static const QHash<QString, QString> names{{"ntfs", "NTFS"}, {"exfat", "exFAT"}, {"btrfs", "Btrfs"}, {"xfs", "XFS"}, {"swap", "Swap"}, {"crypto_LUKS", "Encrypted (LUKS)"}, {"BitLocker", "BitLocker"},
        {"iso9660", "CDFS"}, {"udf", "UDF"}, {"hfsplus", "HFS+"}, {"apfs", "APFS"}, {"LVM2_member", "LVM"}, {"linux_raid_member", "RAID"}, {"zfs_member", "ZFS"}};
    if (type == "vfat")
        return version.isEmpty() ? "FAT32" : version;
    return names.value(type, type);
}

QString Part::name() const
{
    if (empty())
        return {};
    const bool own = !mount.isEmpty() && !mount.startsWith("/run/media/") && !mount.startsWith("/media/");
    return own ? label + (label.isEmpty() ? "" : " ") + "(" + mount + ")" : label;
}

QString Part::status() const
{
    if (empty())
        return "Unallocated";
    if (Store::self()->busy == path)
        return "Working...";
    QStringList what;
    if (mount == "/")
        what << "Boot";
    if (swap)
        what << (swapOn ? "Page File, Active" : "Page File");
    if (!role.isEmpty())
        what << role;
    else if (partition)
        what << (container ? "Extended Partition" : logical ? "Logical Drive" : "Primary Partition");
    if (encrypted)
        what << (inner.isEmpty() ? "Locked" : "Unlocked");
    return "Healthy" + (what.isEmpty() ? QString() : " (" + what.join(", ") + ")");
}

Store *Store::self()
{
    static auto *s = new Store;
    return s;
}

Store::Store()
{
    qDBusRegisterMetaType<ResizeAnswer>();
    m_later.setSingleShot(true);
    m_later.setInterval(400);
    connect(&m_later, &QTimer::timeout, this, &Store::refresh);
    auto bus = QDBusConnection::systemBus();
    for (const auto &signal : {"InterfacesAdded", "InterfacesRemoved"})
        bus.connect(service, root, "org.freedesktop.DBus.ObjectManager", signal, this, SLOT(later()));
    bus.connect(service, {}, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(later()));
    refresh();
}

static QString text(const QVariant &v) // names of devices arrive as bytes with a zero at the end
{
    return QFile::decodeName(v.toByteArray().constData());
}

static QString roleOf(const QString &type)
{
    static const QHash<QString, QString> roles{{"c12a7328-f81f-11d2-ba4b-00a0c93ec93b", "EFI System Partition"}, {"de94bba4-06d1-4d40-a16a-bfd50179d6ac", "Recovery Partition"}, {"e3c9e316-0b5c-4db8-817d-f92df00215ae", "Reserved Partition"},
        {"21686148-6449-6e6f-744e-656564454649", "BIOS Boot Partition"}, {"0xef", "EFI System Partition"}, {"0x27", "Recovery Partition"}};
    return roles.value(type.toLower());
}

void Store::refresh()
{
    const auto all = Bus{service, root}.managed(root);
    m_there = !all.isEmpty();
    m_disks.clear();
    QStringList starts;
    if (QFile f("/etc/fstab"); f.open(QIODevice::ReadOnly))
        for (const auto &line : QString::fromUtf8(f.readAll()).split('\n'))
            if (!line.trimmed().startsWith('#'))
                starts << line.simplified().section(' ', 0, 0).remove('"');

    const auto block = [&](const QString &path) { return all.value(QDBusObjectPath(path)); };
    const auto volume = [&](const QString &path) {
        const auto o = block(path);
        const auto b = o.value(Block), p = o.value(UD::Partition);
        Part v;
        v.path = path;
        v.device = text(b["PreferredDevice"].toByteArray().isEmpty() ? b["Device"] : b["PreferredDevice"]);
        v.device = v.device.startsWith("/dev/mapper") ? v.device : text(b["Device"]);
        v.size = p.isEmpty() ? b["Size"].toLongLong() : p["Size"].toLongLong();
        v.offset = p["Offset"].toLongLong();
        v.label = b["IdLabel"].toString();
        v.type = b["IdType"].toString();
        v.fs = fsName(v.type, b["IdVersion"].toString());
        v.uuid = b["IdUUID"].toString();
        v.readOnly = b["ReadOnly"].toBool();
        v.partition = !p.isEmpty();
        v.logical = p["IsContained"].toBool(), v.container = p["IsContainer"].toBool();
        v.role = roleOf(p["Type"].toString());
        v.encrypted = o.contains(Encrypted);
        v.filesystem = o.contains(Filesystem);
        v.swap = o.contains(Swap);
        v.swapOn = o.value(Swap)["Active"].toBool();
        v.system = v.swapOn;
        const auto look = [&](const QVariantMap &fs) {
            for (const auto &m : fs["MountPoints"].value<QByteArrayList>()) {
                const auto at = text(m);
                if (v.mount.isEmpty() || at == "/" || (at.size() < v.mount.size() && v.mount != "/"))
                    v.mount = at;
                v.system |= !at.startsWith("/run/media/") && !at.startsWith("/media/") && !at.startsWith("/mnt/");
            }
        };
        look(o.value(Filesystem));
        if (v.encrypted) {
            const auto clear = o.value(Encrypted)["CleartextDevice"].value<QDBusObjectPath>().path();
            if (clear.size() > 1) {
                const auto in = block(clear);
                v.inner = clear;
                v.label = in.value(Block)["IdLabel"].toString();
                v.fs = fsName(in.value(Block)["IdType"].toString(), in.value(Block)["IdVersion"].toString()) + ", encrypted";
                look(in.value(Filesystem));
            }
        }
        if (!v.mount.isEmpty())
            v.free = QStorageInfo(v.mount).bytesAvailable();
        v.atStart = starts.contains("UUID=" + v.uuid) || starts.contains(v.device);
        return v;
    };

    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        const auto b = it->value(Block);
        if (b.isEmpty() || it->contains(UD::Partition) || b["CryptoBackingDevice"].value<QDBusObjectPath>().path().size() > 1)
            continue;
        const auto drive = b["Drive"].value<QDBusObjectPath>().path();
        const auto d = block(drive).value(UD::Drive);
        const auto device = text(b["Device"]);
        if (d.isEmpty() && (device.startsWith("/dev/zram") || device.startsWith("/dev/ram") || device.startsWith("/dev/loop") || device.startsWith("/dev/dm-") || b["Size"].toLongLong() == 0) && !device.startsWith(qEnvironmentVariable("LIN09_DISKS_ALSO", "-")))
            continue;
        Disk disk;
        disk.path = it.key().path();
        disk.drive = drive;
        disk.device = device;
        disk.model = (d["Vendor"].toString() + ' ' + d["Model"].toString()).simplified();
        disk.size = b["Size"].toLongLong();
        disk.readOnly = b["ReadOnly"].toBool();
        disk.optical = device.startsWith("/dev/sr") || d["MediaCompatibility"].toStringList().filter("optical").size();
        disk.removable = d["Removable"].toBool() || d["ConnectionBus"].toString() == "usb" || d["ConnectionBus"].toString() == "sdio";
        disk.noMedia = !d.isEmpty() && !d["MediaAvailable"].toBool();
        const auto table = it->value(UD::Table);
        disk.table = table["Type"].toString();
        if (table.isEmpty()) {
            auto v = volume(disk.path);
            v.disk = disk.path;
            if (!disk.noMedia && !v.type.isEmpty())
                disk.volumes << v;
            else if (!disk.noMedia && !disk.optical)
                disk.volumes << Part{.disk = disk.path, .offset = 0, .size = disk.size};
        } else {
            QList<Part> parts;
            for (const auto &p : table["Partitions"].value<QList<QDBusObjectPath>>()) {
                auto v = volume(p.path());
                v.disk = v.table = disk.path;
                parts << v;
            }
            std::sort(parts.begin(), parts.end(), [](const Part &a, const Part &b) { return a.offset != b.offset ? a.offset < b.offset : a.container; });
            // what is between them is unallocated
            const auto fill = [&](qint64 from, qint64 to, bool logical) {
                qint64 at = from;
                QList<Part> r;
                const auto gap = [&](qint64 end) {
                    if (end - at >= smallest)
                        r << Part{.disk = disk.path, .table = disk.path, .offset = at, .size = end - at, .logical = logical};
                };
                for (const auto &v : std::as_const(parts)) {
                    if (v.logical != logical)
                        continue;
                    gap(v.offset);
                    r << v;
                    at = v.offset + v.size;
                }
                gap(to);
                return r;
            };
            for (const auto &v : fill(1 << 20, disk.size - (disk.table == "gpt" ? 1 << 20 : 0), false)) {
                if (v.container)
                    disk.volumes += fill(v.offset + (1 << 20), v.offset + v.size, true);
                else
                    disk.volumes << v;
            }
        }
        m_disks << disk;
    }
    // the drive with Lin09 first, then the other built-in ones, drives that can be taken out, and discs
    const auto rank = [](const Disk &d) {
        const bool own = std::any_of(d.volumes.begin(), d.volumes.end(), [](const Part &v) { return v.system; });
        return std::tuple(d.optical, d.removable, !own, d.device.size(), d.device);
    };
    std::sort(m_disks.begin(), m_disks.end(), [&](const Disk &a, const Disk &b) { return rank(a) < rank(b); });
    int disks = 0, discs = 0;
    for (auto &d : m_disks)
        d.number = d.optical ? discs++ : disks++;
    Q_EMIT changed();
}

const Disk *Store::diskOf(const Part &v) const
{
    for (const auto &d : m_disks)
        if (d.path == v.disk)
            return &d;
    return nullptr;
}

qint64 Store::spaceBehind(const Part &v) const
{
    if (const auto *d = diskOf(v))
        for (int i = 0; i + 1 < d->volumes.size(); ++i)
            if (d->volumes[i].path == v.path && !v.empty() && d->volumes[i + 1].empty() && d->volumes[i + 1].logical == v.logical)
                return d->volumes[i + 1].size;
    return 0;
}

QString Store::resizing(const QString &type)
{
    const auto known = m_resizing.constFind(type);
    if (known != m_resizing.constEnd())
        return *known;
    QString can;
    const auto r = Bus{service, root + "/Manager"}.call(Manager, "CanResize", {type}, 3000);
    if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty()) {
        const auto a = qdbus_cast<ResizeAnswer>(r.arguments()[0].value<QDBusArgument>());
        static const std::pair<int, char> flags[] = {{2, 's'}, {4, 'g'}, {8, 'S'}, {16, 'G'}}; // BDFSResizeFlags of libblockdev
        for (const auto &[bit, sign] : flags)
            if (a.yes && a.flags & bit)
                can += sign;
    }
    return m_resizing[type] = can;
}

QStringList Store::formats()
{
    const auto have = Bus{service, root + "/Manager"}.get(Manager, "SupportedFilesystems").toStringList();
    QStringList l;
    for (const auto &t : {"ntfs", "exfat", "vfat", "ext4", "btrfs", "xfs"})
        if (have.isEmpty() || have.contains(t))
            l << t;
    return l;
}

void Store::act(const QList<Step> &steps, std::function<void(const QString &, const QVariant &)> then)
{
    auto left = std::make_shared<QList<Step>>(steps);
    auto next = std::make_shared<std::function<void(const QVariant &)>>();
    *next = [this, left, next, then](const QVariant &answer) {
        if (left->isEmpty()) {
            busy.clear();
            later();
            then({}, answer);
            *next = {};
            return;
        }
        const auto s = left->takeFirst();
        Bus{service, s.path}.later(this, s.interface, s.method, s.args, [this, left, next, then](const QDBusMessage &r) {
            if (r.type() != QDBusMessage::ErrorMessage) {
                const auto go = *next;
                return go(r.arguments().value(0));
            }
            busy.clear();
            later();
            const bool refused = r.errorName().contains("NotAuthorizedDismissed");
            then(refused ? QString("-") : r.errorMessage().remove("GDBus.Error:org.freedesktop.UDisks2.Error.Failed: "), {});
            *next = {};
        });
    };
    const auto go = *next;
    go({});
}
