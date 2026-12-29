// SPDX-License-Identifier: GPL-2.0-or-later
// The screens of the computer: how they lie beside each other, and which way is up
#pragma once
#include <KScreen/Config>
#include <KScreen/Output>
#include <QObject>

enum class Layout { ComputerOnly, Duplicate, Extend, ProjectorOnly };

class Screens : public QObject
{
    Q_OBJECT
public:
    explicit Screens(QObject *parent);
    QList<KScreen::OutputPtr> connected() const;
    KScreen::OutputPtr computer() const; ///< the built-in screen, else the main one
    Layout layout() const;
    QString set(Layout l); ///< empty, or what went wrong
    QString rotate();      ///< a quarter turn to the left

Q_SIGNALS:
    void changed();

private:
    QString apply(const KScreen::ConfigPtr &c);
    KScreen::ConfigPtr m_config;
};
