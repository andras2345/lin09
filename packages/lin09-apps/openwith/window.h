// SPDX-License-Identifier: GPL-2.0-or-later
// "Open with": the user chooses the program for a file, in the manner of Windows 7
#pragma once
#include "dialogs.h"
#include <KService>
#include <QAbstractScrollArea>
#include <QUrl>

class QCheckBox;
class QLineEdit;

/// Programs in groups that can be closed, two in a row: a large icon, the name, and what the program is
class ProgramList : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit ProgramList(QWidget *parent = nullptr);
    void addGroup(const QString &title, const KService::List &programs, bool open);
    KService::Ptr current() const { return m_current; }
    void setCurrent(const KService::Ptr &p); ///< adds it when it is new

Q_SIGNALS:
    void currentChanged();
    void activated();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override { lay(); }
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    QSize sizeHint() const override { return {480, 210}; }

private:
    struct Place {
        QRect rect;
        int group;
        KService::Ptr program; ///< none for the title of the group
    };
    struct Group {
        QString title;
        KService::List programs;
        bool open;
    };
    void lay();
    int at(const QPoint &p) const;
    void toggle(int group);
    void show(const QRect &r);
    QList<Group> m_groups;
    QList<Place> m_places;
    KService::Ptr m_current;
    int m_under = -1; ///< the pointer is there
};

class OpenWith : public Lin09::Dialog
{
    Q_OBJECT
public:
    OpenWith(const QList<QUrl> &files, const QString &type, QWidget *parent = nullptr);
    /// Shows the window, and before it the question what to do when no program knows this kind of file. Null: the user wants none.
    static KService::Ptr choose(const QList<QUrl> &files, const QString &type, QWidget *parent = nullptr);
    /// The program that always opens a kind of file or protocol, without a file. False when the user changed nothing.
    static bool chooseDefault(const QString &type, const QString &name, QWidget *parent);

private:
    KService::Ptr finish(); ///< makes the choice permanent when that is wanted
    void browse();
    QString m_type, m_suffix;
    ProgramList *m_list;
    QCheckBox *m_always;
    QLineEdit *m_about = nullptr; ///< for a kind of file that nobody knows
    bool m_new = false; ///< nobody knows files that end like this one
    QPushButton *m_ok;
};
