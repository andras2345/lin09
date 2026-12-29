// SPDX-License-Identifier: GPL-2.0-or-later
// The time zones, and a field for the time
#pragma once
#include <QComboBox>
#include <QTimeEdit>

namespace Setup
{
struct Zone {
    QString id, city, text;
    int offset;
};

/// All time zones, each with one place that people know: "(UTC+01:00) Budapest, Hungary"
QList<Zone> zones();

class Places;
/// Letters look for the city, because every line begins with the offset
class ZoneBox : public QComboBox
{
public:
    ZoneBox();

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    Places *m_places;
};

/// A click marks the hours, minutes or seconds, so that the new number can be typed at once
class TimeField : public QTimeEdit
{
public:
    TimeField();
    bool eventFilter(QObject *o, QEvent *e) override;
};
}
