// SPDX-License-Identifier: GPL-2.0-or-later
// "Privacy": which files are remembered as "recent", and what is sent to the people who make KDE
#include "sheets.h"
#include "system.h"
#include <KRecentDocument>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QPushButton>
#include <QRadioButton>

using namespace Lin09;

namespace
{
enum Remember { Everything, Chosen, Nothing }; ///< as the activity manager counts
const char Scoring[] = "Plugin-org.kde.ActivityManager.Resources.Scoring";
}

QDialog *privacy()
{
    auto *d = new PropertySheet(nullptr, "Privacy", icon("preferences-security"));
    auto *v = d->page("General");
    const Settings k("kactivitymanagerd-pluginsrc", Scoring);
    const int what = k.get("what-to-remember", int(Everything));
    auto *b = PropertySheet::box(v, "Recent files");
    b->addWidget(label("Lin09 remembers which files you open. They are in the Start menu, in the jump lists of the taskbar and in \"Recent Places\". This stays on your computer."));
    b->addSpacing(4);
    auto *yes = PropertySheet::radio(b, "&Remember recently opened files", what != Nothing);
    auto *time = new QComboBox;
    static const QList<QPair<QString, int>> months{{"1 month", 1}, {"3 months", 3}, {"4 months", 4}, {"6 months", 6}, {"1 year", 12}, {"Always", 0}};
    for (const auto &[text, n] : months)
        time->addItem(text, n);
    const int now = k.get("keep-history-for", 4);
    if (time->findData(now) < 0)
        time->addItem(QStringLiteral("%1 months").arg(now), now);
    time->setCurrentIndex(time->findData(now));
    PropertySheet::row(b, {PropertySheet::caption("&Keep them for:", time), time, nullptr}, 20);
    auto *no = PropertySheet::radio(b, "&Do not remember recently opened files", what == Nothing);
    time->setEnabled(yes->isChecked());
    QObject::connect(yes, &QRadioButton::toggled, time, &QWidget::setEnabled);
    b = PropertySheet::box(v, "Clear history");
    b->addWidget(label("Removes files from the lists. The files themselves are not deleted."));
    auto *since = new QComboBox;
    since->addItems({"Last hour", "Today and yesterday", "Last 4 weeks", "Everything"});
    since->setCurrentIndex(3);
    since->setProperty("quiet", true);
    PropertySheet::row(b, {PropertySheet::caption("&Time:", since), since, PropertySheet::button("&Clear...", [d, since] {
        if (ask(d, "Privacy", "Do you want to clear the list of recent files?", since->currentText() + ". This can't be undone.", {"Clear", "Cancel"}, 1) != 0)
            return;
        static const QList<QPair<int, QString>> spans{{1, "h"}, {2, "d"}, {28, "d"}, {0, "everything"}};
        const auto [count, unit] = spans[since->currentIndex()];
        Bus{"org.kde.ActivityManager", "/ActivityManager/Resources/Scoring", true}.call("org.kde.ActivityManager.ResourcesScoring", "DeleteRecentStats", {QString(), count, unit});
        if (since->currentIndex() == 3)
            KRecentDocument::clear();
        message(d, "Privacy", "The list was cleared", {});
    }), nullptr});
    v->addStretch(1);
    d->whenSaved([=] {
        Settings k("kactivitymanagerd-pluginsrc", Scoring);
        k.set("what-to-remember", no->isChecked() ? int(Nothing) : what == Chosen ? int(Chosen) : int(Everything));
        k.set("keep-history-for", time->currentData().toInt());
        Settings("kdeglobals", "RecentDocuments").set("UseRecent", yes->isChecked()); // for "Open" in programs
        return true;
    });

    v = d->page("Feedback");
    v->addWidget(label("The people who make KDE, on which the desktop of Lin09 is built, can use facts about computers to make it better. Nothing is sent unless you allow it here. It contains no names, no files and no addresses."));
    v->addSpacing(6);
    b = PropertySheet::box(v, "What may be sent to KDE");
    const int level = Settings("PlasmaUserFeedback", "Global").get("FeedbackLevel", 0);
    static const QList<QPair<QString, int>> levels{{"&Nothing (recommended)", 0}, {"&Basic system information: the version and the language", 16}, {"Also how &often programs are used", 32}, {"Also &details of the system, such as the screen and the graphics", 48}, {"Also what is used in &programs", 64}};
    QList<QRadioButton *> all;
    for (const auto &[text, n] : levels)
        all << PropertySheet::radio(b, text, n == level);
    v->addWidget(label("The people who make Lin09 receive nothing, whatever is chosen here."));
    v->addStretch(1);
    d->whenSaved([all] {
        for (int i = 0; i < all.size(); ++i)
            if (all[i]->isChecked())
                Settings("PlasmaUserFeedback", "Global").set("FeedbackLevel", levels[i].second);
        return true;
    });
    return d;
}
