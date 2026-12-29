// SPDX-License-Identifier: GPL-2.0-or-later
// More Settings: the pages of KDE for things that Windows 7 did not have, and pages of programs that were installed later
#include "pages.h"

PageView *morePage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "More settings", "Settings of the desktop for people who like to change everything. The other pages of the Control Panel have what most people need.");
    s->tabs = false;
    static const QList<std::pair<QString, QStringList>> sections{
        {"Windows and desktops", {"kcm_kwinoptions", "kcm_kwintabbox", "kcm_kwinscreenedges", "kcm_kwin_virtualdesktops", "kcm_kwinrules", "kcm_activities", "kcm_workspace", "kcm_kwin_effects", "kcm_kwin_scripts"}},
        {"Look", {"kcm_lookandfeel", "kcm_colors", "kcm_style", "kcm_desktoptheme", "kcm_kwindecoration", "kcm_icons", "kcm_splashscreen", "kcm_landingpage"}},
        {"Keyboard and devices", {"kcm_keys", "kcm_virtualkeyboard", "kcm_plasmakeyboard", "kcm_solid_actions", "kcm_device_automounter", "kcm_audiocd", "kcm_cddb", "kcm_kamera", "kcm_bolt"}},
        {"Programs and accounts", {"kcm_app-permissions", "kcm_kwinxwayland", "kcm_kaccounts"}},
        {"For developers", {"kcm_kded", "kcm_debugsettings", "kcm_qtquicksettings"}},
    };
    const auto *all = Catalog::item("more");
    QStringList placed;
    const auto section = [&](const QString &title, const QStringList &modules) {
        QList<QWidget *> links;
        for (const auto &m : modules)
            for (const auto &t : all->tabs)
                if (t.module == m && Catalog::module(m).isValid())
                    links << new Lin09::Link(t.text, nullptr, [panel, m] { panel->go("kcm:" + m); });
        if (links.isEmpty())
            return;
        s->section(title);
        auto *g = new QGridLayout;
        g->setContentsMargins(12, 2, 0, 6);
        g->setHorizontalSpacing(28), g->setVerticalSpacing(7);
        const int rows = (links.size() + 1) / 2;
        for (int i = 0; i < links.size(); ++i)
            g->addWidget(links[i], i % rows, i / rows, Qt::AlignLeft);
        g->setColumnStretch(0, 1), g->setColumnStretch(1, 1);
        s->add(g);
    };
    for (const auto &[title, modules] : sections)
        section(title, modules), placed += modules;
    QStringList rest;
    for (const auto &t : all->tabs)
        if (!t.module.startsWith("own:") && !placed.contains(t.module))
            rest << t.module;
    section("Settings of other programs", rest);
    s->stretch();
    return s;
}
