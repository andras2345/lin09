// SPDX-License-Identifier: GPL-2.0-or-later
// The first start of an installed Lin09, page by page
#pragma once
#include "stage.h"
#include <QDateTime>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QProcess;
class QTimeEdit;
class QTreeWidget;

namespace Setup
{
class Calendar;
class Clock;

/// What the pages collect
struct Answers {
    QString name, login, computer; ///< "Zoë Müller", "zoemuller", "Zoe-PC"
    QString password, hint;
    QString updates = "automatic"; ///< "automatic", "important" or "ask"
    QString zone;                  ///< "Europe/Budapest"
    bool daylight = true;          ///< the clock changes in spring and autumn
    qint64 clock = 0;              ///< seconds that the clock was wrong
    QString location;              ///< "home", "work", "public", or empty without a network
};

/// "Choose a user name for your account and name your computer"
class NamePage : public Page
{
    Q_OBJECT
public:
    explicit NamePage(Answers *answers);
    void shown() override;
    bool confirm();

private:
    void change();
    Answers *m_answers;
    QLineEdit *m_name, *m_computer;
    QLabel *m_folder;
    bool m_ownComputer = false; ///< somebody has typed a computer name
};

/// "Set a password for your account"
class PasswordPage : public Page
{
    Q_OBJECT
public:
    explicit PasswordPage(Answers *answers);
    void shown() override;
    bool confirm();

private:
    Answers *m_answers;
    QLineEdit *m_password, *m_again, *m_hint;
};

/// "Help protect your computer and improve Lin09 automatically"
class UpdatesPage : public Page
{
    Q_OBJECT
public:
    explicit UpdatesPage(Answers *answers);
    void shown() override;

private:
    Choice *m_first = nullptr;
};

/// "Review your time and date settings"
class TimePage : public Page
{
    Q_OBJECT
public:
    explicit TimePage(Answers *answers);
    void shown() override;

private:
    void changeZone();
    void tick();
    QDateTime now() const; ///< with the changes of the person
    Answers *m_answers;
    QComboBox *m_zone;
    QCheckBox *m_daylight;
    Calendar *m_calendar;
    Clock *m_clock;
    QTimeEdit *m_time;
};

/// "Join a wireless network"
class WirelessPage : public Page
{
    Q_OBJECT
public:
    WirelessPage();
    static bool needed(); ///< there is a wireless adapter, and no network yet
    void shown() override;
    void join(); ///< next() follows when it is connected

private:
    void look();
    void setBusy(const QString &text);
    void connectTo(const QString &name, const QString &key, bool hidden);
    QTreeWidget *m_list;
    QLabel *m_note;
    Link *m_refresh, *m_other;
    QPointer<QProcess> m_scan;
};

/// "Select your computer's current location"
class LocationPage : public Page
{
    Q_OBJECT
public:
    explicit LocationPage(Answers *answers);
    static bool needed(); ///< there is a network
    void shown() override;

private:
    Choice *m_public;
};

/// The way through the pages
class FirstStart : public QObject
{
    Q_OBJECT
public:
    explicit FirstStart(const QStringList &helper);
    void show();

Q_SIGNALS:
    void finished(int code);

private:
    void show(Page *page);
    void afterTime();
    void afterNetwork();
    void save();
    void failed(const QString &why);
    Answers m_answers;
    QStringList m_helper;
    Stage *m_stage;
    Pane *m_pane;
    NamePage *m_name;
    PasswordPage *m_password;
    UpdatesPage *m_updates;
    TimePage *m_time;
    WirelessPage *m_wireless;
    LocationPage *m_location;
};
}
