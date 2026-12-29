// SPDX-License-Identifier: GPL-2.0-or-later
// "Review your time and date settings"
#include "clock.h"
#include "firststart.h"
#include "zones.h"
#include <QCheckBox>
#include <QFile>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>

namespace Setup
{
namespace
{
/// The zone of the country that was chosen in the setup. The first one in the table is the one of most people.
QString usualZone()
{
    const QByteArray set = QTimeZone::systemTimeZoneId();
    if (!set.isEmpty() && set != "UTC" && set != "Etc/UTC")
        return QString::fromUtf8(set);
    const QString land = QLocale::territoryToCode(QLocale(qEnvironmentVariable("LC_TIME", qEnvironmentVariable("LANG"))).territory());
    if (QFile file("/usr/share/zoneinfo/zone.tab"); file.open(QFile::ReadOnly)) {
        for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
            if (line.startsWith(land + '\t'))
                return line.section('\t', 2, 2);
        }
    }
    return "Europe/London";
}
}

TimePage::TimePage(Answers *answers)
    : Page("Review your time and date settings")
    , m_answers(answers)
    , m_zone(new ZoneBox)
    , m_daylight(new QCheckBox("Automatically &adjust clock for Daylight Saving Time"))
    , m_calendar(new Calendar)
    , m_clock(new Clock)
    , m_time(new TimeField)
{
    auto *zone = label("Time &zone:", 1, {}, false);
    zone->setBuddy(m_zone);
    m_zone->setFixedWidth(470);
    body()->addWidget(zone);
    body()->addWidget(m_zone, 0, Qt::AlignLeft);
    body()->addWidget(m_daylight);
    body()->addSpacing(18);
    auto *both = new QGridLayout;
    both->setHorizontalSpacing(62);
    both->setVerticalSpacing(8);
    auto *date = label("&Date:", 1, {}, false), *time = label("&Time:", 1, {}, false);
    date->setBuddy(m_calendar);
    time->setBuddy(m_time);
    both->addWidget(date, 0, 0);
    both->addWidget(time, 0, 1);
    both->addWidget(m_calendar, 1, 0, 2, 1, Qt::AlignTop);
    both->addWidget(m_clock, 1, 1);
    both->addWidget(m_time, 2, 1, Qt::AlignHCenter);
    both->setColumnStretch(2, 1);
    body()->addLayout(both);
    body()->addStretch(1);
    m_time->setDisplayFormat(QLocale().timeFormat(QLocale::ShortFormat).replace("mm", "mm:ss"));
    m_time->setMinimumWidth(104);
    addButton("&Next", true);

    m_zone->setCurrentIndex(qMax(0, m_zone->findData(usualZone())));
    m_daylight->setChecked(true);
    connect(m_zone, &QComboBox::activated, this, &TimePage::changeZone);
    connect(m_daylight, &QCheckBox::toggled, this, &TimePage::changeZone);
    connect(m_calendar, &Calendar::picked, this, [this](const QDate &day) {
        m_answers->clock += now().daysTo(QDateTime(day, now().time(), now().timeZone())) * 86400;
        tick();
    });
    connect(m_time, &QTimeEdit::userTimeChanged, this, [this](const QTime &t) {
        m_answers->clock += now().time().secsTo(t);
        tick();
    });
    auto *second = new QTimer(this);
    second->setInterval(250);
    connect(second, &QTimer::timeout, this, &TimePage::tick);
    second->start();
    changeZone();
}

void TimePage::changeZone()
{
    const QTimeZone zone(m_zone->currentData().toString().toUtf8());
    // without the change in summer only zones with whole hours can be set
    const int year = QDate::currentDate().year();
    const auto offset = [&](int month) { return zone.offsetFromUtc(QDateTime(QDate(year, month, 1), QTime(12, 0), QTimeZone::UTC)); };
    const bool summer = offset(1) != offset(7), whole = zone.standardTimeOffset(QDateTime::currentDateTimeUtc()) % 3600 == 0;
    m_daylight->setEnabled(summer && whole);
    m_answers->zone = m_zone->currentData().toString();
    m_answers->daylight = m_daylight->isChecked() || !summer || !whole;
    tick();
}

QDateTime TimePage::now() const
{
    const QTimeZone zone(m_answers->zone.toUtf8());
    const QDateTime utc = QDateTime::currentDateTimeUtc().addSecs(m_answers->clock);
    return m_answers->daylight ? utc.toTimeZone(zone) : utc.toOffsetFromUtc(zone.standardTimeOffset(utc));
}

void TimePage::shown()
{
    m_zone->setFocus();
    tick();
}

void TimePage::tick()
{
    const QDateTime t = now();
    m_clock->setTime(t.time());
    m_calendar->setDate(t.date());
    if (!m_time->hasFocus())
        m_time->setTime(t.time());
}
}
