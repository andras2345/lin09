// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QPointer>
#include <QColor>
#include <QHash>
#include <QIcon>
#include <QJSValue>
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QWindow>
#include <functional>
#include <qqmlregistration.h>

class QMenu;
class QQuickItem;

/// What the taskbar, the Start menu and the gadgets need from the system.
class ShellHelper : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Shell)
    QML_SINGLETON
    /// The window over the taskbar that is open; there is never more than one
    Q_PROPERTY(QObject *popup READ popup WRITE setPopup NOTIFY popupChanged)
public:
    explicit ShellHelper(QObject *parent = nullptr);

    /// Aero Peek: only these windows stay, all others turn into glass. An empty list ends it.
    Q_INVOKABLE void peek(const QVariantList &windowIds);
    /// The same for the desktop: all windows turn into glass.
    Q_INVOKABLE void peekDesktop(bool on);

    /// The colour that a program's taskbar button lights up in, taken from its icon.
    Q_INVOKABLE QColor iconColor(const QVariant &icon) const;
    /// The sign of a program on a light surface. A white one could not be seen there, so its greys are turned round: white gets the
    /// colour of the ink. All other signs stay as they are.
    Q_INVOKABLE QVariant onLight(const QVariant &icon, const QColor &ink) const;

    /// Entries for the jump list: [{title, items: [{text, icon, key, tip}]}]
    Q_INVOKABLE QVariantList jumpList(const QUrl &launcher);
    Q_INVOKABLE void runJump(const QString &key);

    Q_INVOKABLE void launch(const QString &desktopId, const QStringList &urls = {});
    Q_INVOKABLE void open(const QUrl &url);
    Q_INVOKABLE void command(const QString &program, const QStringList &args = {});
    Q_INVOKABLE QUrl folder(const QString &name) const; ///< documents, pictures, music, videos, home, downloads, projects
    Q_INVOKABLE bool exists(const QString &desktopId) const;
    Q_INVOKABLE QString name(const QString &desktopId) const;
    Q_INVOKABLE QString icon(const QString &desktopId) const;

    /// Puts a popup window at a place on the screen, measured from its lower left corner. Call before it is shown.
    Q_INVOKABLE void place(QWindow *window, qreal left, qreal bottom, bool keyboard, const QString &scope);
    Q_INVOKABLE void move(QWindow *window, qreal left, qreal bottom);
    Q_INVOKABLE void toScreenOf(QWindow *window, QQuickItem *item) const;
    Q_INVOKABLE void keyboard(QWindow *window); ///< a window that was placed without the keyboard gets it after all

    Q_INVOKABLE void play(const QString &sound);
    Q_INVOKABLE void showVolume(int percent); ///< the display in the middle of the screen, 0 = muted

    /// Calls then({place, automatic}) for a connection of NetworkManager. The place is "home", "work" or "public".
    Q_INVOKABLE void networkSettings(const QString &connection, const QJSValue &then);

    Q_INVOKABLE QString program(const QString &launcher) const; ///< the desktop id behind "applications:..." or "preferred://browser", empty if it is no program
    Q_INVOKABLE QVariantList actions(const QString &desktopId) const; ///< what the program offers itself: [{text, icon, name}]
    Q_INVOKABLE void runAction(const QString &desktopId, const QString &name);

    /// A menu that looks like all others, at a place in @p item. @p entries: {text, key, icon, bold, enabled, checked, items},
    /// anything else is a line. Calls then(key) when it closes; the key is empty if nothing was chosen.
    Q_INVOKABLE void menu(QQuickItem *item, qreal x, qreal y, const QVariantList &entries, const QJSValue &then);

    Q_INVOKABLE QVariantList timeZones() const; ///< [{id, text: "(UTC+01:00) Budapest"}], from west to east
    Q_INVOKABLE void ready(QObject *applet); ///< the taskbar is there: looks after the gadgets on the desktop from now on

    /// Programs with a fixed place in the taskbar. @p applet is the caller's "Plasmoid".
    Q_INVOKABLE bool onTaskbar(QObject *applet, const QString &id) const;
    Q_INVOKABLE void setOnTaskbar(QObject *applet, const QString &id, bool on);

    QObject *popup() const { return m_popup; }
    void setPopup(QObject *popup);

Q_SIGNALS:
    void popupChanged();
    void volumeKeyPressed(); ///< one of the volume keys; the volume changes a moment later

private Q_SLOTS:
    void soundKey(const QString &component, const QString &key);

private:
    void fill(QMenu *menu, const QVariantList &entries, QString *chosen);
    QPointer<QObject> m_popup;
    QHash<QString, std::function<void()>> m_jumps;
};
