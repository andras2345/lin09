// SPDX-License-Identifier: GPL-2.0-or-later
#include "zones.h"
#include <QCollator>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QTimeZone>
#include <QTimer>
#include <algorithm>

namespace Setup
{
QList<Zone> zones()
{
    QFile file("/usr/share/zoneinfo/zone.tab");
    QList<Zone> list;
    if (!file.open(QFile::ReadOnly))
        return list;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        const QStringList part = line.split('\t');
        if (line.startsWith('#') || part.size() < 3)
            continue;
        const QTimeZone zone(part[2].toUtf8());
        if (!zone.isValid())
            continue;
        const int offset = zone.standardTimeOffset(now), minutes = qAbs(offset) / 60;
        QString city = part[2].section('/', 1);
        city = city.section('/', -1).replace('_', ' ');
        QString text = QString("(UTC%1%2:%3) %4").arg(QChar(offset < 0 ? '-' : '+')).arg(minutes / 60, 2, 10, QChar('0')).arg(minutes % 60, 2, 10, QChar('0')).arg(city);
        if (const auto land = QLocale::codeToTerritory(part[0]); land != QLocale::AnyTerritory)
            text += ", " + QLocale::territoryToString(land);
        if (part.size() > 3)
            text += " - " + part[3];
        list.append({part[2], city, text, offset});
    }
    QCollator order;
    std::sort(list.begin(), list.end(), [&order](const Zone &a, const Zone &b) { return a.offset != b.offset ? a.offset < b.offset : order.compare(a.text, b.text) < 0; });
    return list;
}

class Places : public QListView
{
public:
    explicit Places(QComboBox *box) : m_box(box) { }
    int find(const QString &letters, int from) const
    {
        for (int i = 0; i < m_box->count(); i++) {
            const int row = (from + i) % m_box->count();
            if (m_box->itemData(row, Qt::UserRole + 1).toString().startsWith(letters, Qt::CaseInsensitive))
                return row;
        }
        return -1;
    }
    bool typing() const { return m_since.isValid() && m_since.elapsed() < 1200; }
    int typed(const QString &letters)
    {
        const bool again = typing();
        m_typed = again ? m_typed + letters : letters;
        m_since.start();
        const int row = view(m_box) ? currentIndex().row() : m_box->currentIndex();
        return find(m_typed, qMax(0, row) + (m_typed.size() == 1 ? 1 : 0));
    }
    void keyboardSearch(const QString &letters) override
    {
        if (const int row = typed(letters); row >= 0)
            setCurrentIndex(model()->index(row, 0));
    }

private:
    static bool view(const QComboBox *box) { return box->view()->isVisible(); }
    QComboBox *m_box;
    QString m_typed;
    QElapsedTimer m_since;
};

ZoneBox::ZoneBox() : m_places(new Places(this))
{
    setView(m_places);
    setMaxVisibleItems(16);
    for (const Zone &z : zones()) {
        addItem(z.text, z.id);
        setItemData(count() - 1, z.city, Qt::UserRole + 1);
    }
}

void ZoneBox::keyPressEvent(QKeyEvent *e)
{
    const QString letters = e->text();
    if (letters.isEmpty() || !(letters[0].isLetter() || (letters == " " && m_places->typing())) || e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))
        return QComboBox::keyPressEvent(e);
    if (const int row = m_places->typed(letters); row >= 0) {
        setCurrentIndex(row);
        Q_EMIT activated(row);
    }
}

TimeField::TimeField() { lineEdit()->installEventFilter(this); }
bool TimeField::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::MouseButtonRelease)
        QTimer::singleShot(0, this, [this] { setSelectedSection(currentSection()); });
    return QTimeEdit::eventFilter(o, e);
}
}
