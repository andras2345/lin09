// SPDX-License-Identifier: GPL-2.0-or-later
#include "list.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

const QList<Troubleshooter> &troubleshooters()
{
    static const QString programs = "Programs", hardware = "Hardware and Sound", network = "Network and Internet", look = "Appearance and Personalization", system = "System and Security";
    static const QList<Troubleshooter> l{
        {"windowsprograms", "Windows Programs", "Troubleshoot problems with programs that were made for Windows.", "lin09-programs", programs, "Run programs made for Windows", "wine exe msi setup game start", "programs"},
        {"startmenu", "Programs and File Types", "Find entries of the Start menu that lead nowhere, and files that open with a program that is gone.", "lin09-programs", programs, "Fix programs that do not open", "start menu shortcut missing file type open with default", "programs"},
        {"sound", "Playing Audio", "Troubleshoot problems with playing sounds, music and films.", "audio-speakers", hardware, "Troubleshoot audio playback", "sound volume loudspeaker headphones silent mute no sound", "sound"},
        {"recording", "Recording Audio", "Troubleshoot problems with microphones and recording.", "audio-input-microphone", hardware, "Troubleshoot audio recording", "microphone headset call voice", "sound"},
        {"devices", "Hardware and Devices", "Find devices that do not work and drives that are about to fail.", "lin09-devices", hardware, "Configure a device", "driver firmware usb drive disk smart", "devices"},
        {"printer", "Printer", "Troubleshoot problems with printing.", "printer", hardware, "Use a printer", "print paper queue paused cups", "devices"},
        {"bluetooth", "Bluetooth", "Troubleshoot problems with Bluetooth devices.", "lin09-bluetooth", hardware, "Connect a Bluetooth device", "wireless headphones mouse pair", "devices"},
        {"internet", "Internet Connections", "Troubleshoot problems with connecting to the Internet or to web sites.", "lin09-cat-network", network, "Connect to the Internet", "network wireless wi-fi wlan cable router dns web site offline", "network"},
        {"sharing", "Shared Folders", "Troubleshoot problems with files and folders on other computers.", "folder-remote", network, "Access shared files and folders on other computers", "network computer samba share windows homegroup", "network"},
        {"aero", "Aero", "Troubleshoot problems with the glass and the animations of windows.", "lin09-cat-appearance", look, "Display Aero desktop effects", "glass transparency blur animation effects graphics", "problems"},
        {"taskbar", "Taskbar and Start Menu", "Troubleshoot a taskbar or a Start menu that is gone or does not answer.", "lin09-taskbar", look, "Fix the taskbar and the Start menu", "desktop panel clock hang freeze", "problems"},
        {"update", "Lin09 Update", "Troubleshoot problems that keep Lin09 and your programs from being updated.", "lin09-update", system, "Fix problems with Lin09 Update", "updates packagekit download install failed", "updates"},
        {"power", "Power", "Find settings that use more energy than needed and empty the battery.", "lin09-power", system, "Improve power usage", "battery energy sleep brightness laptop", "problems"},
        {"performance", "Performance", "Find what makes this computer slow.", "org.lin09.taskmanager", system, "Check for performance issues", "slow memory processor disk full speed", "problems"},
        {"search", "Search and Indexing", "Troubleshoot searches that are slow or do not find files.", "system-search", system, "Fix problems with the search", "find file index slow baloo missing result", "search"},
        {"maintenance", "System Maintenance", "Find and clean up broken shortcuts and other small things.", "lin09-tools", system, "Run maintenance tasks", "clock time shortcut service failed clean", "problems"},
    };
    return l;
}

const Troubleshooter *troubleshooter(const QString &id)
{
    for (const auto &t : troubleshooters())
        if (t.id == id)
            return &t;
    return nullptr;
}

// ---------------------------------------------------------------- reports

static QString folder() { return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/lin09/troubleshooting"; }

int Report::count(Finding::State s) const
{
    return std::count_if(findings.begin(), findings.end(), [s](const Finding &f) { return f.state == s; });
}

bool Report::save() const
{
    QJsonArray l;
    for (const auto &f : findings)
        l << QJsonObject{{"problem", f.problem}, {"detail", f.detail}, {"state", f.state}, {"advice", f.advice}, {"link", f.link}, {"linkText", f.linkText}};
    if (!QDir().mkpath(folder()))
        return false;
    const auto old = files(); // a hundred are enough
    for (const auto &f : old.mid(99))
        QFile::remove(f);
    QSaveFile file(folder() + '/' + when.toUTC().toString("yyyyMMdd-HHmmss-") + id + ".json");
    return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(QJsonObject{{"id", id}, {"when", when.toUTC().toString(Qt::ISODate)}, {"findings", l}}).toJson()) >= 0 && file.commit();
}

Report Report::load(const QString &name)
{
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    Report r{o["id"].toString(), QDateTime::fromString(o["when"].toString(), Qt::ISODate).toLocalTime(), {}};
    const auto l = o["findings"].toArray();
    for (const auto &v : l) {
        const auto f = v.toObject();
        r.findings << Finding{f["problem"].toString(), f["detail"].toString(), Finding::State(qBound(0, f["state"].toInt(), int(Finding::Unknown))), f["advice"].toString(), f["link"].toString(), f["linkText"].toString()};
    }
    return r;
}

QStringList Report::files()
{
    const QDir dir(folder());
    auto l = dir.entryList({"*.json"}, QDir::Files, QDir::Name | QDir::Reversed);
    for (auto &f : l)
        f = dir.filePath(f);
    return l;
}

void Report::clear()
{
    const auto all = files();
    for (const auto &f : all)
        QFile::remove(f);
}

QString stateText(Finding::State s)
{
    switch (s) {
    case Finding::Fixed: return "Fixed";
    case Finding::NotFixed: return "Not fixed";
    case Finding::Detected: return "Detected";
    case Finding::Unknown: return "Not checked";
    default: return "Not present";
    }
}

QString stateIcon(Finding::State s)
{
    switch (s) {
    case Finding::NotFixed: return "dialog-error";
    case Finding::Detected: return "dialog-warning";
    case Finding::Unknown: return "dialog-question";
    default: return "dialog-positive";
    }
}
