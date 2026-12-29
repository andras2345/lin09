// SPDX-License-Identifier: GPL-2.0-or-later
#include "removabledrives.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QSet>
#include <QTimer>
#include <Solid/Device>
#include <Solid/DeviceNotifier>
#include <Solid/OpticalDisc>
#include <Solid/OpticalDrive>
#include <Solid/StorageAccess>
#include <Solid/StorageDrive>
#include <Solid/StorageVolume>

using namespace Qt::StringLiterals;

static QList<Solid::Device> volumesOf(const QString &drive) { return Solid::Device::listFromType(Solid::DeviceInterface::StorageVolume, drive); }

RemovableDrives::RemovableDrives(QObject *parent) : QObject(parent)
{
    // several devices come at once: the drive, its partitions
    auto *soon = new QTimer(this);
    soon->setSingleShot(true);
    soon->setInterval(400);
    connect(soon, &QTimer::timeout, this, &RemovableDrives::read);
    auto *n = Solid::DeviceNotifier::instance();
    connect(n, &Solid::DeviceNotifier::deviceAdded, soon, qOverload<>(&QTimer::start));
    connect(n, &Solid::DeviceNotifier::deviceRemoved, soon, qOverload<>(&QTimer::start));
    soon->start();
}

void RemovableDrives::read()
{
    QVariantList l;
    for (const auto &d : Solid::Device::listFromType(Solid::DeviceInterface::StorageDrive)) {
        const auto *drive = d.as<Solid::StorageDrive>();
        const bool disc = drive->driveType() == Solid::StorageDrive::CdromDrive;
        if (!disc && !drive->isRemovable() && !drive->isHotpluggable())
            continue;
        QStringList names;
        bool system = false, filled = !disc && drive->size() > 0;
        auto volumes = volumesOf(d.udi());
        for (const auto &v : std::as_const(volumes)) {
            filled |= v.is<Solid::OpticalDisc>();
            const auto *a = v.as<Solid::StorageAccess>();
            const auto at = a && a->isAccessible() ? a->filePath() : QString();
            // the drive that Lin09 itself runs from, installed or as the live stick
            system |= at == "/"_L1 || at.startsWith("/boot"_L1) || at.startsWith("/run/initramfs"_L1) || at.startsWith("/run/rootfsbase"_L1);
            if (const auto *s = v.as<Solid::StorageVolume>(); s && !s->isIgnored())
                names << (!s->label().isEmpty() ? s->label() : disc ? u"Disc"_s : u"Removable Disk"_s);
        }
        if (system || !filled)
            continue;
        const auto name = disc ? u"DVD Drive"_s : QString(d.vendor() + ' ' + d.product()).simplified();
        l << QVariantMap{{u"id"_s, d.udi()}, {u"name"_s, name.isEmpty() ? u"USB Mass Storage Device"_s : name}, {u"icon"_s, disc ? u"media-optical"_s : u"drive-removable-media-usb-pendrive"_s}, {u"volumes"_s, names}};
    }
    if (l != m_list) {
        m_list = l;
        Q_EMIT changed();
    }
}

namespace
{
/// Closes all volumes of a drive and says how that went. Deletes itself.
class Ejection : public QObject
{
public:
    Ejection(const QString &drive, const QString &name) : m_drive(drive), m_name(name), m_volumes(volumesOf(drive))
    {
        QList<Solid::StorageAccess *> open;
        for (auto &v : m_volumes)
            if (auto *a = v.as<Solid::StorageAccess>(); a && a->isAccessible()) {
                open << a;
                m_left << v.udi();
                connect(a, &Solid::StorageAccess::teardownDone, this, [this, volume = v.udi()](Solid::ErrorType e) { closed(volume, e == Solid::NoError); });
            }
        // a stick without open volumes can be gone before the last of them has answered
        connect(Solid::DeviceNotifier::instance(), &Solid::DeviceNotifier::deviceRemoved, this, [this](const QString &volume) { closed(volume, true); });
        for (auto *a : std::as_const(open))
            a->teardown();
        if (open.isEmpty())
            end();
    }

private:
    void closed(const QString &volume, bool well)
    {
        if (!m_left.remove(volume))
            return;
        m_well &= well;
        if (m_left.isEmpty())
            end();
    }
    void end()
    {
        deleteLater();
        if (Solid::Device d(m_drive); m_well && d.is<Solid::OpticalDrive>()) { // the tray comes out, that says it all
            d.as<Solid::OpticalDrive>()->eject();
            return;
        }
        auto m = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s, u"org.freedesktop.Notifications"_s, u"Notify"_s);
        m << u"Safely Remove Hardware"_s << 0u << (m_well ? u"drive-removable-media-usb-pendrive"_s : u"dialog-warning"_s)
          << (m_well ? u"Safe To Remove Hardware"_s : u"Problem Ejecting USB Mass Storage Device"_s)
          << (m_well ? u"The \"%1\" device can now be safely removed from the computer."_s.arg(m_name)
                     : u"The device is currently in use. Close any programs or windows that might be using it, and then try again."_s)
          << QStringList() << QVariantMap() << -1;
        QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
    }
    QString m_drive, m_name;
    QList<Solid::Device> m_volumes; ///< they own what is asked
    QSet<QString> m_left;
    bool m_well = true;
};
}

void RemovableDrives::eject(const QString &id)
{
    for (const auto &v : std::as_const(m_list))
        if (const auto d = v.toMap(); d.value(u"id"_s) == id)
            new Ejection(id, d.value(u"name"_s).toString());
}
#include "moc_removabledrives.cpp"
