// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QMap>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QStringList>
#include <optional>

class QMenu;
class QQuickItem;
class QQuickWindow;
namespace Plasma
{
class Applet;
class Containment;
class Corona;
}

/// Gadgets on the desktop as in Windows 7. They follow the mouse from any place on them, show three small buttons at
/// their side, can be made see-through and can be hidden all together. A gadget is any widget of KDE's desktop.
/// Lin09's own ones have "X-Lin09-Sizes" in their metadata.json and an "options.qml" for the window with their settings.
class Gadgets : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lin09.Gadgets")
public:
    static Gadgets *self();
    void watch(Plasma::Corona *corona); ///< does nothing the second time
    Plasma::Corona *corona() const;

    void menu(QMenu *m, Plasma::Applet *a);
    static bool shown();
    void show(bool on);

    void configure(Plasma::Applet *a); ///< the window with its settings, beside it
    static bool hasOptions(Plasma::Applet *a);

public Q_SLOTS: // for the window with all gadgets, at /Gadgets of org.kde.plasmashell
    Q_SCRIPTABLE bool Add(const QString &plugin); ///< to a free place at the right side of the desktop
    Q_SCRIPTABLE void Remove(const QString &plugin);
    Q_SCRIPTABLE void Check(); ///< Lin09's own gadgets were uninstalled or installed

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void desktop(Plasma::Containment *c);
    void ready(QPointer<Plasma::Applet> a, int tries, bool fresh = false); ///< its item on the desktop is there
    void refresh(QQuickItem *box) const; ///< visible or not, opacity
    QQuickItem *at(QQuickWindow *w, const QPointF &p) const;
    void hover(QQuickItem *box);
    Q_SLOT void toolConfigure();
    Q_SLOT void toolResize();
    static QList<QSizeF> sizes(Plasma::Applet *a);
    static bool isLarge(QQuickItem *box);
    void resize(QQuickItem *box);        ///< between the two sizes of a gadget
    void ownSize(QQuickItem *box);       ///< KDE makes a gadget as small as possible when it is dropped on the desktop
    void put(QQuickItem *box, QRectF place); ///< there, or where it fits if that is taken
    /// The new heights of the gadgets below it so that it fits at this place, or nothing if there is no room for that
    std::optional<QMap<QQuickItem *, qreal>> makeRoom(QQuickItem *box, const QRectF &place) const;
    QRectF freePlace(const QSizeF &size, const QQuickItem *except = nullptr) const;
    void take(QQuickItem *box, const QPointF &from, bool stick);
    void drag(const QPointF &to);
    void drop(bool back = false);

    QPointer<Plasma::Corona> m_corona;
    QList<QPointer<QQuickItem>> m_boxes;
    QPointer<QQuickItem> m_hovered, m_pressed, m_moving;
    QPointer<QQuickWindow> m_options;
    QPointF m_from, m_start; ///< of the pointer in the window, and of the gadget
    bool m_stick = false; ///< follows without a pressed button, after "Move" in the menu
};
