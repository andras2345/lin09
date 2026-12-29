// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"
#include "pages.h"
#include <QGroupBox>
#include <QScrollArea>
#include <QVBoxLayout>
#include <cmath>

using namespace Lin09;

/// "1.5 Mbps"
static QString rate(qreal bits)
{
    if (bits >= 1e9)
        return QString::number(bits / 1e9, 'g', 3) + " Gbps";
    if (bits >= 1e6)
        return QString::number(bits / 1e6, 'g', 3) + " Mbps";
    return QString::number(qRound(bits / 1e3)) + " Kbps";
}

NetworkPage::NetworkPage(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    m_area = new QWidget;
    auto *inner = new QVBoxLayout(m_area);
    inner->setContentsMargins(0, 0, 0, 0);
    area->setWidget(m_area);
    area->viewport()->setAutoFillBackground(false), m_area->setAutoFillBackground(false);
    v->addWidget(area, 3);
    m_table = new Table({{"Adapter Name", 190}, {"Network Utilization", 128, true}, {"Link Speed", 84, true}, {"State", 84}, {"Sent", 78, true}, {"Received", 78, true}}, 0, Qt::AscendingOrder);
    v->addWidget(m_table, 1);
    for (int i = 0; i < 3; ++i)
        m_shown[i] = App::config("Networking").readEntry(QString("Line%1").arg(i), true);
}

void NetworkPage::show(int line, bool on)
{
    m_shown[line] = on;
    App::config("Networking").writeEntry(QString("Line%1").arg(line), on);
    for (const auto &p : std::as_const(m_parts))
        p.graph->show(line, on);
}

void NetworkPage::refresh()
{
    const auto &l = Sampler::self()->adapters;
    // graphs for new adapters; those that are gone go
    for (auto i = m_parts.begin(); i != m_parts.end();) {
        if (std::any_of(l.cbegin(), l.cend(), [&](const Adapter &a) { return a.id == i.key(); })) {
            ++i;
            continue;
        }
        delete i->box;
        i = m_parts.erase(i);
    }
    QList<Table::Row> rows;
    for (const auto &a : l) {
        if (!m_parts.contains(a.id)) {
            auto *b = new QGroupBox(a.name);
            auto *v = new QVBoxLayout(b);
            v->setContentsMargins(6, 4, 6, 6);
            auto *g = new Graph({QColor(0, 255, 60), QColor(255, 60, 40), QColor(255, 235, 40)});
            for (int i = 0; i < 3; ++i)
                g->show(i, m_shown[i]);
            g->setMinimumHeight(86);
            v->addWidget(g);
            m_area->layout()->addWidget(b);
            m_parts[a.id] = {b, g, nullptr};
        }
        auto *g = m_parts[a.id].graph;
        g->add({a.inRate + a.outRate, a.outRate, a.inRate});
        // the scale is the next 1, 2 or 5 above the highest point
        const qreal high = qMax(g->highest(), 1e5), ten = std::pow(10, std::floor(std::log10(high)));
        const qreal top = high <= ten ? ten : high <= 2 * ten ? 2 * ten : high <= 5 * ten ? 5 * ten : 10 * ten;
        g->setTop(top, {rate(top), rate(top / 2), "0"});
        const qreal use = a.speed > 0 ? 100 * qMax(a.inRate, a.outRate) / a.speed : 0;
        rows << Table::Row{a.id, {{a.name + " (" + a.id + ")"}, {a.speed > 0 ? QString::number(use, 'f', use < 10 ? 2 : 0) + " %" : "-", use}, {a.speed > 0 ? rate(a.speed) : "-", a.speed}, {a.state}, {rate(a.outRate), a.outRate}, {rate(a.inRate), a.inRate}}, {}};
    }
    m_table->sync(rows);
}
