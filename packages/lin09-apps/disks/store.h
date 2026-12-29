// SPDX-License-Identifier: GPL-2.0-or-later
// The drives of the computer and what is on them, as UDisks knows them
#pragma once
#include "system.h"
#include <QList>
#include <QObject>
#include <QTimer>

struct Part {
    QString path{};                 ///< of UDisks; empty for unallocated space
    QString device{};               ///< "/dev/sda1"
    QString label{}, type{}, fs{};  ///< "Data", "ntfs", "NTFS"
    QString uuid{}, mount{}, role{};
    QString disk{}, table{};        ///< UDisks paths of the drive's block device, if that has a partition table
    QString inner{};                ///< what is in an encrypted volume that is open
    qint64 offset = 0, size = 0, free = -1;
    bool partition = false, logical = false, container = false;
    bool filesystem = false, swap = false, swapOn = false, encrypted = false, readOnly = false;
    bool system = false;            ///< Lin09 runs from it
    bool atStart = false;           ///< opened at every start

    bool empty() const { return path.isEmpty(); }
    QString name() const;    ///< "Data (/mnt/data)"
    QString status() const;  ///< "Healthy (Primary Partition)"
};

struct Disk {
    QString path, drive, device, model, table;
    qint64 size = 0;
    int number = 0;
    bool removable = false, optical = false, noMedia = false, readOnly = false;
    QList<Part> volumes;
};

class Store : public QObject
{
    Q_OBJECT
public:
    static Store *self();
    const QList<Disk> &disks() const { return m_disks; }
    const Disk *diskOf(const Part &v) const;
    /// The unallocated space right behind a volume
    qint64 spaceBehind(const Part &v) const;
    bool there() const { return m_there; }
    void refresh();

    /// What can be done with a kind of file system: 'g' and 's' grow and shrink while closed, 'G' and 'S' also while open
    QString resizing(const QString &type);
    QStringList formats();       ///< file systems that can be made: "ntfs", "exfat", ...

    struct Step {
        QString path, interface, method;
        QVariantList args;
    };
    /// One call after another; stops at the first error
    void act(const QList<Step> &steps, std::function<void(const QString &error, const QVariant &answer)> then);
    QString busy;                ///< the volume that is being worked on

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void later() { m_later.start(); }

private:
    Store();
    QList<Disk> m_disks;
    QTimer m_later;
    bool m_there = false;
    QHash<QString, QString> m_resizing;
};

namespace UD
{
inline const QString service = "org.freedesktop.UDisks2", root = "/org/freedesktop/UDisks2";
inline const QString Block = "org.freedesktop.UDisks2.Block", Partition = "org.freedesktop.UDisks2.Partition", Table = "org.freedesktop.UDisks2.PartitionTable",
                     Filesystem = "org.freedesktop.UDisks2.Filesystem", Encrypted = "org.freedesktop.UDisks2.Encrypted", Swap = "org.freedesktop.UDisks2.Swapspace",
                     Drive = "org.freedesktop.UDisks2.Drive", Ata = "org.freedesktop.UDisks2.Drive.Ata", Nvme = "org.freedesktop.UDisks2.NVMe.Controller", Manager = "org.freedesktop.UDisks2.Manager";
}
QString fsName(const QString &type, const QString &version = {});
