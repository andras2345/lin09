// SPDX-License-Identifier: GPL-2.0-or-later
// AutoPlay: what happens when a drive, a disc or a phone is plugged in. The Explorer does it, see explorer/autoplay.cpp.
#include "../explorer/autoplaykinds.h"
#include "pages.h"
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
class AutoPlayPage : public Sheet
{
public:
    explicit AutoPlayPage(Panel *panel) : Sheet(panel, "Choose what happens when you insert each type of media or device")
    {
        m_on = new QCheckBox("&Use AutoPlay for all media and devices");
        m_on->setChecked(AutoPlay::on());
        add(m_on);
        part("Media", false);
        part("Devices", true);
        gap(8);
        auto *reset = new QPushButton("&Reset all defaults");
        add(reset, 0, Qt::AlignLeft);
        stretch();
        auto *f = static_cast<QHBoxLayout *>(foot()->layout());
        f->addStretch(1);
        m_save = new QPushButton("Save");
        auto *cancel = new QPushButton("Cancel");
        for (auto *b : {m_save, cancel})
            b->setMinimumWidth(84), f->addWidget(b);

        const auto look = [this] {
            for (const auto &r : std::as_const(m_rows))
                r.choice->setEnabled(m_on->isChecked());
            m_save->setEnabled(changed());
        };
        connect(m_on, &QCheckBox::toggled, this, look);
        for (const auto &r : std::as_const(m_rows))
            connect(r.choice, &QComboBox::currentIndexChanged, this, look);
        connect(reset, &QPushButton::clicked, this, [this] {
            m_on->setChecked(true);
            for (const auto &r : std::as_const(m_rows))
                r.choice->setCurrentIndex(r.choice->findData(QString()));
        });
        connect(m_save, &QPushButton::clicked, this, [this] { save(), back(); });
        connect(cancel, &QPushButton::clicked, this, [this] { m_forget = true, back(); });
        look();
    }
    bool leave() override
    {
        if (m_forget || !changed())
            return true;
        const int answer = ask(m_panel, "AutoPlay", "Do you want to save your changes?", {}, {"Save", "Don't Save", "Cancel"}, 0, icon("lin09-autoplay"));
        if (answer == 0)
            save();
        return answer == 0 || answer == 1;
    }

private:
    struct Row {
        QString kind, before;
        QComboBox *choice;
    };
    /// All kinds of media, or all kinds of devices
    void part(const QString &title, bool devices)
    {
        section(title);
        auto *g = new QGridLayout;
        g->setContentsMargins(12, 0, 0, 0);
        g->setHorizontalSpacing(10);
        g->setVerticalSpacing(6);
        g->setColumnMinimumWidth(1, 190);
        g->setColumnStretch(3, 1);
        for (const auto &k : AutoPlay::kinds()) {
            if (k.device != devices)
                continue;
            const int r = g->rowCount();
            auto *picture = new QLabel;
            picture->setPixmap(icon(k.icon).pixmap(QSize(24, 24), devicePixelRatio()));
            g->addWidget(picture, r, 0);
            g->addWidget(label(k.name, 1, {}, false), r, 1);
            auto *choice = new QComboBox;
            choice->setFixedWidth(320);
            choice->setAccessibleName(k.name);
            const auto offer = [choice](const AutoPlay::Action &a) { choice->addItem(icon(a.icon, "application-x-executable"), a.program.isEmpty() ? a.title : a.title + " using " + a.program, a.id); };
            for (const auto &a : AutoPlay::actions(k.id))
                offer(a);
            offer(AutoPlay::action("explorer", k.id));
            const auto now = AutoPlay::action(AutoPlay::chosen(k.id), k.id); // without an id when nothing was chosen, or when its program is gone
            offer(AutoPlay::action("none", k.id));
            if (!now.id.isEmpty() && choice->findData(now.id) < 0) // an action from the page "Actions for devices"
                offer(now);
            choice->addItem(icon("lin09-autoplay"), "Ask me every time", QString());
            choice->setCurrentIndex(choice->findData(now.id));
            g->addWidget(choice, r, 2);
            m_rows.append({k.id, now.id, choice});
        }
        add(g);
    }
    bool changed() const
    {
        return m_on->isChecked() != AutoPlay::on() || std::any_of(m_rows.begin(), m_rows.end(), [](const Row &r) { return r.choice->currentData().toString() != r.before; });
    }
    void save()
    {
        AutoPlay::turn(m_on->isChecked());
        for (auto &r : m_rows) {
            r.before = r.choice->currentData().toString();
            AutoPlay::choose(r.kind, r.before);
        }
        m_save->setEnabled(false);
    }
    void back() { m_panel->step(-1); }
    QCheckBox *m_on;
    QPushButton *m_save;
    QList<Row> m_rows;
    bool m_forget = false;
};
}

PageView *autoPlayPage(Panel *panel, const QString &) { return new AutoPlayPage(panel); }
