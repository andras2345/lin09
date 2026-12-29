// SPDX-License-Identifier: GPL-2.0-or-later
// AutoPlay: somebody plugged in a drive, a disc or a phone. Shows what can be done with it, or does what was chosen for such things.
#pragma once
#include "autoplaykinds.h"
#include "dialogs.h"
#include "places.h"
#include <QMap>
#include <QSet>

class QCheckBox;

/// Waits for things that are plugged in. One for the whole program.
class AutoPlayer : public QObject
{
    Q_OBJECT
public:
    explicit AutoPlayer(QObject *parent);

private Q_SLOTS:
    void look();

private:
    QSet<QString> m_new; ///< devices that came and were not dealt with yet
};

/// The window for one drive. It stays hidden until it is known what is on the drive, and when nothing has to be asked.
class AutoPlayWindow : public Lin09::Dialog
{
    Q_OBJECT
public:
    explicit AutoPlayWindow(const Drive &d, bool ask = false); ///< @p ask shows the window also when something was chosen for good
    static bool fits(const Drive &d) { return !d.empty && (d.kind == Drive::Removable || d.kind == Drive::Optical || d.kind == Drive::Device); }
    struct Contents {
        QString kind = "files";
        QMap<QString, QString> folders; ///< the kinds that are worth a line in the window, and the folder to start with
    };

private:
    void begin();
    void ready(const Contents &c);
    void add(const AutoPlay::Action &a);
    void act(const AutoPlay::Action &a);
    Drive m_drive;
    bool m_ask;
    Contents m_contents;
    QCheckBox *m_always;
};
