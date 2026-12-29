// SPDX-License-Identifier: GPL-2.0-or-later
// The window of User Account Control, and the dark desktop around it
#pragma once
#include "accounts.h"
#include "program.h"
#include "widgets.h"

class QLineEdit;
class QPushButton;

/// The contents: the question, the program, and the administrators
class Prompt : public QWidget
{
    Q_OBJECT
public:
    Prompt(const Program &program, const QString &reason, const QString &action, const QList<Lin09::Account> &people);
    void setBusy(bool busy);
    void refuse(const QString &why);                ///< it was not the right password
    void tell(const QString &text);                 ///< for example "Place your finger on the reader"
    void ask(const QString &question, bool visible); ///< one more thing that the system wants to know

Q_SIGNALS:
    void yes(const QString &login, const QString &password);
    void no();
    void settingsWanted();
    void resized(); ///< the details came or went

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    class Person;
    void fit(); ///< as high as its contents
    void choose(Person *person);
    void accept();
    QWidget *m_band, *m_foot;
    QList<Person *> m_people;
    Person *m_chosen = nullptr;
    QPushButton *m_yes, *m_no;
    bool m_known;
};

/// The whole screen gets dark, and only the window in its middle can be used
class Shade : public QWidget
{
    Q_OBJECT
public:
    explicit Shade(Prompt *prompt, QScreen *screen = nullptr); ///< without a prompt: another screen of the computer
    void appear(); ///< first the dark, then the window

Q_SIGNALS:
    void closed();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void place();
    QRect frame() const;
    QRect closeButton() const;
    Prompt *m_prompt;
    QPoint m_grab;
    qreal m_dark = 0; ///< up to 1
    bool m_pulled = false, m_hot = false, m_down = false, m_moved = false;
};
