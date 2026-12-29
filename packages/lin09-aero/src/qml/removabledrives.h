// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QVariantList>
#include <qqmlregistration.h>

/// USB sticks, disks and discs that can be taken out: "Safely Remove Hardware" beside the clock.
class RemovableDrives : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    /// [{id, name, icon, volumes: [name]}]
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
public:
    explicit RemovableDrives(QObject *parent = nullptr);
    QVariantList list() const { return m_list; }

    Q_INVOKABLE void eject(const QString &id); ///< closes all of its volumes and says when it can be taken out

Q_SIGNALS:
    void changed();

private:
    void read();
    QVariantList m_list;
};
