// SPDX-License-Identifier: GPL-2.0-or-later
// The pages that Lin09 has written itself
#pragma once
#include "panel.h"
#include <QImage>
#include <QListWidget>
#include <QPushButton>

class QJsonObject;

PageView *systemPage(Panel *panel, const QString &args);
PageView *actionCenterPage(Panel *panel, const QString &args);
PageView *credentialsPage(Panel *panel, const QString &args);
PageView *credentialsOptionsPage(Panel *panel, const QString &args);
PageView *firewallPage(Panel *panel, const QString &args);
PageView *firewallProgramsPage(Panel *panel, const QString &args);
PageView *firewallSettingsPage(Panel *panel, const QString &args);
PageView *firewallDefaultsPage(Panel *panel, const QString &args);
PageView *toolsPage(Panel *panel, const QString &args);
PageView *troubleshootingPage(Panel *panel, const QString &args);
PageView *troubleshootersPage(Panel *panel, const QString &category);
PageView *troubleshootingHistoryPage(Panel *panel, const QString &args);
PageView *deviceManagerPage(Panel *panel, const QString &args);
PageView *driversPage(Panel *panel, const QString &args);
PageView *devicesPage(Panel *panel, const QString &args);
PageView *networkPage(Panel *panel, const QString &args);
PageView *powerPage(Panel *panel, const QString &args);
PageView *connectionsPage(Panel *panel, const QString &args);
PageView *wirelessPage(Panel *panel, const QString &args);
PageView *powerPlanPage(Panel *panel, const QString &args);
PageView *powerButtonsPage(Panel *panel, const QString &args);
PageView *backgroundPage(Panel *panel, const QString &args);
PageView *displayPage(Panel *panel, const QString &args);
PageView *resolutionPage(Panel *panel, const QString &args);
PageView *nightLightPage(Panel *panel, const QString &args);
PageView *defaultsPage(Panel *panel, const QString &args);
PageView *defaultProgramsPage(Panel *panel, const QString &program);
PageView *fileTypesPage(Panel *panel, const QString &args);
PageView *defaultsOfPage(Panel *panel, const QString &program);
PageView *fontsPage(Panel *panel, const QString &args);
PageView *fontSettingsPage(Panel *panel, const QString &args);
PageView *fontFamilyPage(Panel *panel, const QString &family);
PageView *usersPage(Panel *panel, const QString &args);
PageView *accountsPage(Panel *panel, const QString &args);
PageView *accountPage(Panel *panel, const QString &args);
PageView *newAccountPage(Panel *panel, const QString &args);
PageView *accountPasswordPage(Panel *panel, const QString &args);
PageView *accountNoPasswordPage(Panel *panel, const QString &args);
PageView *accountPicturePage(Panel *panel, const QString &args);
PageView *accountNamePage(Panel *panel, const QString &args);
PageView *accountTypePage(Panel *panel, const QString &args);
PageView *deleteAccountPage(Panel *panel, const QString &args);
PageView *accountControlPage(Panel *panel, const QString &args);
PageView *accessPage(Panel *panel, const QString &args);
PageView *accessSeeingPage(Panel *panel, const QString &args);
PageView *accessBlindPage(Panel *panel, const QString &args);
PageView *accessMousePage(Panel *panel, const QString &args);
PageView *accessKeyboardPage(Panel *panel, const QString &args);
PageView *accessSoundsPage(Panel *panel, const QString &args);
PageView *accessFocusPage(Panel *panel, const QString &args);
PageView *notificationsPage(Panel *panel, const QString &args);
PageView *signInPage(Panel *panel, const QString &args);
PageView *morePage(Panel *panel, const QString &args);
/// Lets lin09-accounts-helper change something; the question for the password belongs to it. The passwords go through a pipe.
void changeAccount(Sheet *page, const QJsonObject &request, std::function<void()> then);
/// "Save changes" and "Cancel" at the bottom
std::pair<QPushButton *, QPushButton *> saveAndCancel(Sheet *s);
PageView *featuresPage(Panel *panel, const QString &args);
PageView *windowsProgramsPage(Panel *panel, const QString &args);
PageView *programsPage(Panel *panel, const QString &args);
PageView *personalizationPage(Panel *panel, const QString &args);
PageView *windowColorPage(Panel *panel, const QString &args);
PageView *taskbarPage(Panel *panel, const QString &args);
PageView *trayIconsPage(Panel *panel, const QString &args);
PageView *systemIconsPage(Panel *panel, const QString &args);
PageView *autoPlayPage(Panel *panel, const QString &args);
PageView *updatePage(Panel *panel, const QString &args);
PageView *updateSettingsPage(Panel *panel, const QString &args);
PageView *updateHistoryPage(Panel *panel, const QString &args);
PageView *updateSourcesPage(Panel *panel, const QString &args);
PageView *startedPage(Panel *panel, const QString &args);

/// The networks that this computer is connected to: those at home and at work, or all others
QStringList activeNetworks(bool atHome);

bool firewallOn();
void turnOnFirewall(QWidget *window, std::function<void()> then);

/// After a new password for signing in: asks whether the vault of the credentials gets it too
void offerVaultPassword(QWidget *window);

/// Runs a script in the desktop (plasmashell); what it prints comes back.
QString desktopScript(const QString &script);

/// What lies on the desktop, see the page "Desktop Background"
struct Background {
    QStringList pictures; ///< more than one: a slide show
    QColor color;
    int every = 1800, position = 2; ///< seconds; the numbers of Qt's Image.fillMode
    bool shuffle = false;
};
Background backgroundNow();
/// How it looks on a screen with these pixels when everything is shown at that scale
QImage backgroundPicture(const Background &b, const QSize &screen, qreal scale);

/// The round sign at the right of something that unfolds
void paintFold(QPainter *p, const QPointF &middle, bool open, bool dark);

/// Large pictures with names, as tall as they need to be
class Gallery : public QListWidget
{
public:
    Gallery(const QSize &picture, const QSize &cell);

protected:
    void resizeEvent(QResizeEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
};

/// The window "Local Area Connection Status" for a connection that is on; returns "properties" when that button was pressed
QString showConnectionStatus(Panel *panel, const QString &uuid);
void showConnectionProperties(Panel *panel, const QString &uuid);
