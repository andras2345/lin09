// SPDX-License-Identifier: GPL-2.0-or-later
// Shadows behind menus, lists and tooltips. KWin draws them outside of the window.
#pragma once
#include <QHash>
#include <QObject>
#include <KWindowShadow>
#include <memory>

class QWidget;
class PopupShadows : public QObject
{
    Q_OBJECT
public:
    explicit PopupShadows(QObject *parent);
    static bool wants(const QWidget *w);
    void add(QWidget *w);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void install(QWidget *w);
    QHash<QObject *, KWindowShadow *> m_shadows;
    KWindowShadowTile::Ptr m_tiles[8];
};
