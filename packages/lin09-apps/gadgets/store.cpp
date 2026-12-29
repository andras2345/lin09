// SPDX-License-Identifier: GPL-2.0-or-later
#include "store.h"
#include "dialogs.h"
#include "system.h"
#include <KAboutData>
#include <KPluginMetaData>
#include <KSharedConfig>
#include <KTar>
#include <KZip>
#include <QCollator>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QPushButton>
#include <QSet>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <memory>

using namespace Lin09;

namespace
{
const Bus desktop{"org.kde.plasmashell", "/Gadgets", true};
const QString OWN = "org.lin09.gadget.";

Gadget about(const KPluginMetaData &m)
{
    Gadget g;
    g.id = m.pluginId();
    g.name = m.name().isEmpty() ? g.id : m.name();
    g.text = m.description();
    g.version = m.version();
    if (!m.authors().isEmpty())
        g.publisher = m.authors().constFirst().name();
    g.site = m.website();
    g.words = m.value("X-KDE-Keywords");
    g.own = g.id.startsWith(OWN);
    if (g.own)
        g.site = "https://github.com/andras2345/lin09";
    g.picture = QIcon::fromTheme(m.iconName(), icon("lin09-gadgets"));
    return g;
}
}

QList<Gadget> Gadgets::all()
{
    QList<Gadget> l;
    QSet<QString> seen;
    const auto gone = App::config().readEntry("Uninstalled", QStringList());
    const QString mine = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + '/';
    const auto take = [&](const KPluginMetaData &m, const QString &folder) {
        Gadget g = about(m);
        // the parts of KDE's taskbar and Lin09's own shell are widgets, too
        const bool part = !folder.startsWith(mine) && (g.id.startsWith("org.kde.") || (g.id.startsWith("org.lin09.") && !g.own));
        if (g.id.isEmpty() || part || seen.contains(g.id) || (g.own && gone.contains(g.id)))
            return;
        seen.insert(g.id);
        g.removable = folder.startsWith(mine);
        const QFileInfo f(folder.isEmpty() ? m.fileName() : folder);
        g.since = f.birthTime().isValid() ? f.birthTime() : f.lastModified();
        l << g;
    };
    for (const QString &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "plasma/plasmoids", QStandardPaths::LocateDirectory))
        for (const QString &name : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (const QString folder = dir + '/' + name; QFile::exists(folder + "/metadata.json"))
                take(KPluginMetaData::fromJsonFile(folder + "/metadata.json"), folder);
    for (const auto &m : KPluginMetaData::findPlugins("plasma/applets"))
        take(m, {});
    QCollator order;
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(l.begin(), l.end(), [&](const Gadget &a, const Gadget &b) { return order.compare(a.name, b.name) < 0; });
    return l;
}

void Gadgets::add(const QString &id, std::function<void(bool)> then)
{
    desktop.later(qApp, "org.lin09.Gadgets", "Add", {id}, [then](const QDBusMessage &m) { then(m.type() == QDBusMessage::ReplyMessage && m.arguments().value(0).toBool()); });
}

void Gadgets::uninstall(QWidget *window, const Gadget &g, std::function<void()> then)
{
    if (ask(window, "Desktop Gadgets", QString("Are you sure you want to uninstall \"%1\"?").arg(g.name), g.own ? "You can get it back in the Control Panel: \"Restore desktop gadgets installed with Lin09\"." : "Its settings are deleted, too.",
            {"Uninstall", "Don't uninstall"}, 1, g.picture) != 0)
        return;
    desktop.later(qApp, "org.lin09.Gadgets", "Remove", {g.id}, [](const QDBusMessage &) {});
    if (g.removable)
        return runLater(window, "kpackagetool6", {"-t", "Plasma/Applet", "-r", g.id}, [window, g, then](int code, const QString &output) {
            if (code)
                error(window, "Desktop Gadgets", QString("\"%1\" can't be uninstalled.").arg(g.name), output.trimmed());
            then();
        });
    auto c = App::config();
    c.writeEntry("Uninstalled", c.readEntry("Uninstalled", QStringList()) << g.id);
    c.config()->syncNow();
    then();
}

void Gadgets::restore()
{
    auto c = App::config();
    c.deleteEntry("Uninstalled");
    c.config()->syncNow();
}

Gadget Gadgets::inside(const QString &file)
{
    std::unique_ptr<KArchive> a;
    if (QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchContent).inherits("application/zip"))
        a = std::make_unique<KZip>(file);
    else
        a = std::make_unique<KTar>(file);
    if (!a->open(QIODevice::ReadOnly))
        return {};
    // at the top of the archive, or in its only folder
    const KArchiveDirectory *d = a->directory();
    if (!d->entry("metadata.json") && d->entries().size() == 1)
        if (const auto *e = d->entry(d->entries().constFirst()); e && e->isDirectory())
            d = static_cast<const KArchiveDirectory *>(e);
    const auto *m = d->file("metadata.json");
    if (!m || m->size() > 1 << 20)
        return {};
    return about(KPluginMetaData(QJsonDocument::fromJson(m->data()).object(), file));
}

void Gadgets::install(QWidget *window, const QString &file, std::function<void(const QString &)> then)
{
    const Gadget g = inside(file);
    if (g.id.isEmpty() || g.id.startsWith("org.lin09."))
        return error(window, "Desktop Gadgets", "This is not a valid gadget package.", QFileInfo(file).fileName());
    Dialog d(window, "Desktop Gadgets - Security Warning");
    d.setInstruction("The publisher could not be verified. Are you sure you want to install this gadget?", icon("dialog-warning"));
    auto *facts = new QFormLayout;
    facts->setHorizontalSpacing(16);
    for (const auto &[name, value] : {std::pair{"Name:", g.name + (g.version.isEmpty() ? QString() : ' ' + g.version)}, {"Publisher:", (g.publisher.isEmpty() ? "Unknown publisher" : g.publisher + " (not verified)")}, {"From:", QDir::toNativeSeparators(file)}}) {
        auto *l = label(value);
        l->setTextFormat(Qt::PlainText);
        facts->addRow(name, l);
    }
    d.body()->addLayout(facts);
    d.body()->addSpacing(8);
    d.body()->addWidget(label("While gadgets from the Internet can be useful, a gadget is a program: it can read and change your files. Only install gadgets from people you trust."));
    d.addButton("Install");
    d.addButton("Don't install", true);
    if (d.choose() != 0)
        return;
    const bool there = QFile::exists(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/plasma/plasmoids/" + g.id);
    runLater(window, "kpackagetool6", {"-t", "Plasma/Applet", there ? "-u" : "-i", file}, [window, g, then](int code, const QString &output) {
        if (code)
            return error(window, "Desktop Gadgets", QString("\"%1\" can't be installed.").arg(g.name), output.trimmed());
        then(g.id);
    });
}
