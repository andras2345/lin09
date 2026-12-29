// SPDX-License-Identifier: GPL-2.0-or-later
// lin09-properties WINDOW [PAGE]: "Mouse Properties", "Date and Time" and the other windows that the Control Panel opens
#include "sheets.h"
#include <QPointer>
#include <QTabWidget>

using namespace Lin09;

Settings::Settings(const QString &file, const QStringList &path) : config(KSharedConfig::openConfig(file))
{
    config->reparseConfiguration();
    group = config->group(path.first());
    for (const auto &p : path.mid(1))
        group = group.group(p);
}

static QHash<QString, QPointer<QDialog>> open;

bool showWindow(const QStringList &a, bool anew)
{
    static const QHash<QString, std::function<QDialog *()>> all{
        {"mouse", mouseProperties}, {"keyboard", keyboardProperties}, {"input", [] { return inputLanguages(); }}, {"datetime", dateAndTime}, {"region", regionAndLanguage}, {"power", powerOptions},
        {"system", systemProperties}, {"performance", [] { return performanceOptions(); }}, {"internet", internetOptions}, {"indexing", indexingOptions}, {"lock", screenLock}, {"sound", soundProperties},
        {"startup", systemConfiguration}, {"recyclebin", recycleBinProperties}, {"folders", userFolders}, {"privacy", privacy},
    };
    const auto make = all.value(a.value(0));
    if (!make) {
        fprintf(stderr, "lin09-properties: there is no window '%s'\n", qPrintable(a.value(0)));
        return false;
    }
    auto &w = open[a[0]];
    const QPointer<QDialog> old = anew ? w.data() : nullptr;
    if (!w || anew) {
        w = make();
        w->setAttribute(Qt::WA_DeleteOnClose);
    }
    if (auto *s = qobject_cast<PropertySheet *>(w.data()); s && a.size() > 1)
        s->tabs()->setCurrentIndex(a[1].toInt());
    if (old)
        w->move(old->pos());
    w->show();
    w->raise();
    w->activateWindow();
    if (old)
        old->close();
    return true;
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"properties", "Properties", "Settings of this computer.", true});
    if (!showWindow(app.arguments().mid(1)))
        return 1;
    QObject::connect(&app, &App::started, &app, [](const QStringList &a) { showWindow(a); });
    return app.exec();
}
