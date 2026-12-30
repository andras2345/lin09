// SPDX-License-Identifier: GPL-2.0-or-later
#include "pages.h"
#include "system.h"
#include <QPainter>
#include <QWheelEvent>

PageView *ownPage(const QString &name, Panel *panel, const QString &args)
{
    static const QHash<QString, PageView *(*)(Panel *, const QString &)> all{
        {"system", systemPage}, {"actioncenter", actionCenterPage}, {"firewall", firewallPage}, {"firewallprograms", firewallProgramsPage}, {"firewallsettings", firewallSettingsPage}, {"firewalldefaults", firewallDefaultsPage}, {"tools", toolsPage}, {"troubleshooting", troubleshootingPage}, {"troubleshooters", troubleshootersPage}, {"troubleshootinghistory", troubleshootingHistoryPage},
        {"devicemanager", deviceManagerPage}, {"drivers", driversPage}, {"devices", devicesPage}, {"network", networkPage}, {"power", powerPage}, {"connections", connectionsPage}, {"wireless", wirelessPage}, {"powerplan", powerPlanPage}, {"powerbuttons", powerButtonsPage}, {"users", usersPage}, {"accounts", accountsPage}, {"account", accountPage}, {"newaccount", newAccountPage}, {"accountpassword", accountPasswordPage}, {"accountnopassword", accountNoPasswordPage},
        {"accountpicture", accountPicturePage}, {"accountname", accountNamePage}, {"accounttype", accountTypePage}, {"deleteaccount", deleteAccountPage}, {"accountcontrol", accountControlPage}, {"access", accessPage}, {"accessseeing", accessSeeingPage}, {"accessblind", accessBlindPage}, {"accessmouse", accessMousePage}, {"accesskeyboard", accessKeyboardPage}, {"accesssounds", accessSoundsPage}, {"accessfocus", accessFocusPage},
        {"notifications", notificationsPage}, {"signin", signInPage}, {"more", morePage},
        {"credentials", credentialsPage}, {"credentialsoptions", credentialsOptionsPage}, {"features", featuresPage}, {"windowsprograms", windowsProgramsPage}, {"programs", programsPage}, {"personalization", personalizationPage}, {"windowcolor", windowColorPage}, {"taskbar", taskbarPage}, {"trayicons", trayIconsPage}, {"systemicons", systemIconsPage},
        {"background", backgroundPage}, {"display", displayPage}, {"resolution", resolutionPage}, {"nightlight", nightLightPage}, {"defaults", defaultsPage}, {"defaultprograms", defaultProgramsPage}, {"filetypes", fileTypesPage}, {"defaultsof", defaultsOfPage}, {"fonts", fontsPage}, {"fontsettings", fontSettingsPage}, {"fontfamily", fontFamilyPage},
        {"autoplay", autoPlayPage}, {"update", updatePage}, {"updatesettings", updateSettingsPage}, {"updatehistory", updateHistoryPage}, {"updatesources", updateSourcesPage}, {"started", startedPage},
    };
    const auto f = all.value(name);
    return f ? f(panel, args) : nullptr;
}

QString desktopScript(const QString &script)
{
    return Lin09::Bus{"org.kde.plasmashell", "/PlasmaShell", true}.ask("org.kde.PlasmaShell", "evaluateScript", {script}, 6000).toString().trimmed();
}

void paintFold(QPainter *p, const QPointF &middle, bool open, bool dark)
{
    p->setPen(QPen(dark ? QColor(0x8a97a8) : QColor(0x8aa0bb), 1));
    p->setBrush(dark ? QColor(0x3a4554) : QColor(0xf6fafe));
    p->drawEllipse(middle, 8.5, 8.5);
    p->setPen(QPen(dark ? QColor(0xdfe8f3) : QColor(0x33475f), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal d = open ? -1 : 1;
    p->drawPolyline(QPolygonF{middle + QPointF(-3.5, -1.8 * d), middle + QPointF(0, 1.9 * d), middle + QPointF(3.5, -1.8 * d)});
}

Gallery::Gallery(const QSize &picture, const QSize &cell)
{
    setViewMode(IconMode);
    setMovement(Static);
    setResizeMode(Adjust);
    setIconSize(picture);
    setGridSize(cell);
    setWordWrap(true);
    setFrameShape(NoFrame);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setTextElideMode(Qt::ElideRight);
}
void Gallery::resizeEvent(QResizeEvent *e)
{
    QListWidget::resizeEvent(e);
    const int n = qMax(1, viewport()->width() / gridSize().width());
    setFixedHeight(qMax(1, (count() + n - 1) / n) * gridSize().height() + 4);
}
void Gallery::wheelEvent(QWheelEvent *e) { e->ignore(); }
