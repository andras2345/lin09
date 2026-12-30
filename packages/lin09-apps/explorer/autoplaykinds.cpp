// SPDX-License-Identifier: GPL-2.0-or-later
#include "autoplaykinds.h"
#include "app.h"
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KSharedConfig>
#include <KShell>
#include <QFileInfo>
#include <QStandardPaths>

namespace AutoPlay
{
const QList<Kind> &kinds()
{
    static const QList<Kind> all{
        {"pictures", "Pictures", "pictures", "View pictures", "image-x-generic", "x-content/image-dcf"},
        {"videos", "Video files", "video files", "Play video files", "video-x-generic", {}},
        {"music", "Audio files", "audio files", "Play audio files", "audio-x-generic", "x-content/audio-player"},
        {"files", "Documents and mixed content", "documents and mixed content", {}, "folder", {}},
        {"audiocd", "Audio CD", "audio CDs", "Play audio CD", "media-optical-audio", "x-content/audio-cdda"},
        {"dvd", "DVD movie", "DVD movies", "Play DVD movie", "media-optical-dvd", "x-content/video-dvd"},
        {"bluray", "Blu-ray Disc movie", "Blu-ray Disc movies", "Play Blu-ray Disc movie", "media-optical-blu-ray", "x-content/video-bluray"},
        {"videocd", "Video CD", "video CDs", "Play video CD", "media-optical-video", "x-content/video-vcd"},
        {"phone", "Phones and players", "phones and players", {}, "phone", {}, true},
        {"camera", "Digital cameras", "digital cameras", {}, "camera-photo", {}, true},
    };
    return all;
}

Kind kind(const QString &id)
{
    for (const auto &k : kinds())
        if (k.id == id)
            return k;
    return {};
}

static KConfigGroup settings(const char *group)
{
    auto c = KSharedConfig::openConfig("lin09-autoplayrc", KConfig::NoGlobals);
    c->reparseConfiguration(); // the Control Panel and the Explorer both write it
    return c->group(QLatin1String(group));
}

bool on() { return settings("General").readEntry("On", true); }
void turn(bool on)
{
    auto g = settings("General");
    g.writeEntry("On", on);
    g.syncNow();
}
QString chosen(const QString &kind) { return settings("Actions").readEntry(kind); }
void choose(const QString &kind, const QString &action)
{
    auto g = settings("Actions");
    if (action.isEmpty())
        g.deleteEntry(kind);
    else
        g.writeEntry(kind, action);
    g.syncNow();
}

/// "solid:FILE/ACTION": an entry of the page "Actions for devices", or one that a program brought along
static Action written(const QString &id)
{
    const auto file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "solid/actions/" + id.mid(6).section('/', 0, 0));
    if (file.isEmpty())
        return {};
    const KDesktopFile all(file);
    const auto g = all.actionGroup(id.section('/', 1));
    const auto exec = g.readEntry("Exec");
    const auto name = QFileInfo(KShell::splitArgs(exec).value(0)).fileName();
    if (name.isEmpty() || name.startsWith("kioclient") || name == "kde-open") // the file manager
        return {};
    const auto programs = KApplicationTrader::query([&name](const KService::Ptr &s) { return !s->noDisplay() && QFileInfo(KShell::splitArgs(s->exec()).value(0)).fileName() == name; });
    return {id, g.readEntry("Name", name), programs.isEmpty() ? name : programs[0]->name(), g.readEntry("Icon"), exec};
}

Action action(const QString &id, const QString &of)
{
    const auto k = kind(of);
    if (id.startsWith("solid:"))
        return written(id);
    if (id == "none")
        return {id, "Take no action", {}, "dialog-cancel"};
    if (id == "explorer")
        return {id, k.device ? "Open device to view files" : "Open folder to view files", "Explorer", "org.lin09.explorer"};
    if (id == "photoviewer" || id == "mediaplayer") {
        if (!Lin09::hasProgram("lin09-" + id)) // turned off
            return {};
        return id == "photoviewer" ? Action{id, "View pictures", "Photo Viewer", "org.lin09.photoviewer"} : Action{id, k.verb.isEmpty() ? "Play" : k.verb, "Media Player", "org.lin09.mediaplayer"};
    }
    if (const auto s = KService::serviceByStorageId(id))
        return {id, k.verb.isEmpty() ? "Open" : k.verb, s->name(), s->icon()};
    return {};
}

QList<Action> actions(const QString &of)
{
    QList<Action> l;
    if (of == "pictures")
        l << action("photoviewer", of);
    if (of == "videos" || of == "music")
        l << action("mediaplayer", of);
    if (const auto type = kind(of).type; !type.isEmpty())
        for (const auto &s : KApplicationTrader::queryByMimeType(type))
            if (!s->noDisplay())
                l << action(s->storageId(), of);
    l.removeIf([](const Action &a) { return a.id.isEmpty(); });
    return l;
}
}
