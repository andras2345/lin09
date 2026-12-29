// SPDX-License-Identifier: GPL-2.0-or-later
// What the troubleshooters look at, and how they repair it
#pragma once
#include <QStringList>
#include <functional>

class QObject;

using Answer = std::function<void(const QString &)>;
using Progress = std::function<void(qreal)>; ///< 0 to 1, for work that knows how far it is
/// Work that may take a while. Looking answers with what was found, or with nothing when all is well; a repair answers with
/// what went wrong, or with nothing.
using Work = std::function<void(QObject *context, Answer answer, Progress progress)>;

struct Check {
    QString doing = {};  ///< "Checking the volume"
    QString problem = {}; ///< "The sound is turned off"
    Work look = {};
    QString fixing = {}; ///< "Turning the sound on"
    Work fix = {};    ///< none when only the user can solve it
    QString question = {}; ///< what the repair will do, for one that the user has to allow first
    bool admin = false; ///< the repair asks for the password of an administrator
    QString advice = {}; ///< what the user can do when it stays
    QString link = {}, linkText = {}; ///< a page of the Control Panel, "run:PROGRAM" or an address that goes with the advice
    bool essential = false; ///< as long as this is broken, the next checks make no sense
    int seconds = 40; ///< how long an answer may take
    bool offer = false; ///< nothing was found: the user decides whether the repair could help
};

QList<Check> checksOf(const QString &id);

QList<Check> audioChecks(bool recording);
QList<Check> printerChecks();
QList<Check> deviceChecks();
QList<Check> bluetoothChecks();
QList<Check> internetChecks();
QList<Check> sharingChecks();
QList<Check> updateChecks();
QList<Check> taskbarChecks();
QList<Check> startMenuChecks();
QList<Check> windowsChecks();
QList<Check> aeroChecks();
QList<Check> powerChecks();
QList<Check> performanceChecks();
QList<Check> maintenanceChecks();
QList<Check> searchChecks();

/// Work that is done at once
Work now(std::function<QString()> f);
/// A command and what its output means. Without @p judge its error counts.
Work command(const QString &program, const QStringList &args, std::function<QString(int code, const QString &output)> judge = {});
/// Runs a command that speaks English, whatever the language of the desktop
void ask(QObject *context, const QString &program, const QStringList &args, std::function<void(int code, const QString &output)> then);
QString plural(int n, const QString &one, const QString &many = {}); ///< "3 documents"
