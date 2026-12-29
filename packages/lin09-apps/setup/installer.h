// SPDX-License-Identifier: GPL-2.0-or-later
// The setup: its pages and the way through them
#pragma once
#include "choices.h"
#include "engine.h"
#include "stage.h"
#include <QJsonArray>

class QCheckBox;
class QComboBox;
class QProgressBar;
class QSlider;
class QSpinBox;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

namespace Setup
{
/// What the person chose
struct Plan {
    QString language, formats, keyboard;
    QJsonObject target; ///< where: see engine/install.py
    bool windows = false;
};

/// "Language to install", "Time and currency format", "Keyboard or input method"
class LanguagePage : public QWidget
{
    Q_OBJECT
public:
    explicit LanguagePage(Plan *plan);

Q_SIGNALS:
    void next();

private:
    void save();
    Plan *m_plan;
    QComboBox *m_language, *m_formats, *m_keyboard;
};

/// "Install now" and "Try Lin09 without installing"
class StartPage : public QWidget
{
    Q_OBJECT
public:
    explicit StartPage(bool fromDesktop);
    void setBusy(const QString &text); ///< "Setup is starting..."

Q_SIGNALS:
    void install();
    void tryOut();
    void repair();

private:
    QWidget *m_buttons;
    QLabel *m_busy;
};

class LicensePage : public Page
{
    Q_OBJECT
public:
    LicensePage();
    void shown() override;

private:
    QTextBrowser *m_text;
};

/// "Which type of installation do you want?"
class TypePage : public Page
{
    Q_OBJECT
public:
    TypePage();
    void setSystems(const QJsonObject &nextTo);

Q_SIGNALS:
    void nextTo();
    void custom();

private:
    Choice *m_nextTo, *m_custom;
};

/// The new sizes when another system makes room
class SizePage : public Page
{
    Q_OBJECT
public:
    SizePage(Plan *plan, Engine *engine);
    void setPlaces(const QJsonObject &nextTo, const QJsonArray &drives);
    void shown() override;
    bool confirm(); ///< the last question before a partition becomes smaller

private:
    void choose(int place);
    void update();
    Plan *m_plan;
    Engine *m_engine;
    QJsonObject m_nextTo;
    QJsonArray m_places, m_drives;
    QList<QJsonObject> m_rooms;
    QLabel *m_explain, *m_note, *m_problem;
    QComboBox *m_place;
    QWidget *m_sizes;
    QSlider *m_slider;
    QSpinBox *m_size;
    class Picture;
    Picture *m_picture;
};

/// "Where do you want to install Lin09?"
class DrivesPage : public Page
{
    Q_OBJECT
public:
    DrivesPage(Plan *plan, Engine *engine);
    void setDrives(const QJsonArray &drives);
    void shown() override;
    bool confirm();

Q_SIGNALS:
    void refresh();
    void special(); ///< Fedora's own installer

private:
    QJsonObject current() const;
    void updateTools();
    void change(const QString &what, const QJsonObject &values, const QString &text);
    void showSize(const QString &what, qint64 largest);
    Plan *m_plan;
    Engine *m_engine;
    QTreeWidget *m_list;
    QLabel *m_note;
    QWidget *m_tools, *m_advanced, *m_size;
    Link *m_options, *m_delete, *m_format, *m_new, *m_extend, *m_erase;
    QSpinBox *m_mb;
    QLabel *m_mbLabel;
    QString m_sizeFor;
    QJsonArray m_drives;
};

/// "Installing Lin09..." with its list of steps
class ProgressPage : public Page
{
    Q_OBJECT
public:
    ProgressPage();
    void setStep(int step, double percent); ///< percent below 0: not known
    static QStringList steps();

private:
    void update();
    QList<QLabel *> m_marks, m_texts;
    int m_step = 0;
    double m_percent = -1;
    int m_dots = 0;
};

/// "Lin09 needs to restart to continue"
class RestartPage : public Page
{
    Q_OBJECT
public:
    RestartPage();
    void shown() override;

Q_SIGNALS:
    void restart();

private:
    QLabel *m_text;
    QProgressBar *m_bar;
    QTimer *m_timer;
    int m_left = 15 * 10;
};

/// Something went wrong
class ProblemPage : public Page
{
    Q_OBJECT
public:
    ProblemPage();
    void setText(const QString &text) { m_text->setText(text); }

private:
    QLabel *m_text;
};

/// "System Recovery Options"
class RepairPage : public Page
{
    Q_OBJECT
public:
    explicit RepairPage(Engine *engine);
    void setSystems(const QJsonArray &systems);

Q_SIGNALS:
    void tryOut();

private:
    void repair();
    Engine *m_engine;
    QTreeWidget *m_list;
    QLabel *m_note;
    Choice *m_startup;
    QJsonArray m_systems;
};

class Installer : public QObject
{
    Q_OBJECT
public:
    /// @p atStart: from the stick, before there is a desktop
    Installer(const QStringList &engine, bool atStart);
    void show();

Q_SIGNALS:
    void finished(int code); ///< 0: open the desktop

private:
    void scan(const std::function<void(const QJsonObject &)> &then);
    void useScan(const QJsonObject &scan);
    void show(QWidget *page, qreal part = 0);
    void install();
    void special(); ///< Fedora's own installer instead of these pages
    void openDesktop();
    void leave();
    bool m_atStart, m_installing = false, m_changed = false;
    Plan m_plan;
    Engine *m_engine;
    Stage *m_stage;
    Pane *m_blue, *m_white;
    LanguagePage *m_language;
    StartPage *m_start;
    LicensePage *m_license;
    TypePage *m_type;
    SizePage *m_size;
    DrivesPage *m_drives;
    ProgressPage *m_progress;
    RestartPage *m_restart;
    ProblemPage *m_problem;
    RepairPage *m_repair;
};

/// "465.7 GB", as in the list of drives
QString gigabytes(double bytes);
/// "Disk 0 Partition 2: Windows 11"
QString placeName(const QJsonArray &drives, const QString &path);
}
