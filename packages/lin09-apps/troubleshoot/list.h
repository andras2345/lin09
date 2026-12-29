// SPDX-License-Identifier: GPL-2.0-or-later
// All troubleshooters by name, for the wizard and for the Control Panel, and what they found before
#pragma once
#include <QDateTime>
#include <QList>
#include <QString>

struct Troubleshooter {
    QString id, name;  ///< "sound", "Playing Audio"
    QString text;      ///< "Troubleshoot problems with playing sounds, music and films."
    QString icon;
    QString category;  ///< of the page in the Control Panel
    QString task;      ///< the short link on that page: "Troubleshoot audio playback"
    QString words;     ///< what else people search for
    QString help;      ///< a topic of Help and Support
};
const QList<Troubleshooter> &troubleshooters();
const Troubleshooter *troubleshooter(const QString &id);

/// One thing that was looked at
struct Finding {
    enum State { Fine, Fixed, NotFixed, Detected, Unknown };
    QString problem, detail; ///< "The sound is turned off", and what exactly was found
    State state = Fine;
    QString advice, link, linkText;
};
struct Report {
    QString id;
    QDateTime when;
    QList<Finding> findings;
    int count(Finding::State s) const;
    bool save() const;
    static Report load(const QString &file);
    static QStringList files(); ///< of all earlier ones, the newest first
    static void clear();
};
QString stateText(Finding::State s);
QString stateIcon(Finding::State s);
