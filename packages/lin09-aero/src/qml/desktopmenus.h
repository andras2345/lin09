// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>

class QAction;
class QMenu;
class QQuickItem;
namespace Plasma
{
class Applet;
class Containment;
class Corona;
}

/// Programs that have a fixed place in the taskbar or the Start menu
namespace Pins
{
QString idOf(const QString &desktopFile); ///< "org.lin09.notepad.desktop" also for a copy on the desktop, or for "preferred://browser"
bool onTaskbar(Plasma::Corona *corona, const QString &id);
void setOnTaskbar(Plasma::Corona *corona, const QString &id, bool on);
bool inStartMenu(const QString &id);
void setInStartMenu(const QString &id, bool on);
}

/// The menus of the desktop, its icons and gadgets, the taskbar and the tray, in the order and the words of Windows 7.
/// KDE's shell makes its own menu first; this fills it anew just before it is shown. If KDE's shell changes one day,
/// its own menu is left.
class DesktopMenus : public QObject
{
    Q_OBJECT
public:
    static void start(); ///< in Plasma's shell; does nothing the second time

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    DesktopMenus();
    void fill(QMenu *m);
    void other(QMenu *m);
    void background(QMenu *m);
    void icons(QMenu *m);
    void taskbar(QMenu *m, Plasma::Applet *a); ///< @p a: the part of the taskbar under the pointer, if any
    void tray(QMenu *m, Plasma::Applet *a);
    QMenu *sub(QMenu *m, const QString &text, const QString &icon = {});
    QAction *kde(const char *name) const; ///< an action of KDE's desktop
    QList<QUrl> selected() const;
    void create(const QString &name, const QByteArray &data, bool folder);
    void renameWhenThere(const QUrl &url, int tries);
    QUrl folder() const;
    void set(const char *key, const QVariant &value);
    QVariant get(const char *key) const;

    QPointer<QObject> m_folder;
    QPointer<Plasma::Containment> m_desktop;
};
