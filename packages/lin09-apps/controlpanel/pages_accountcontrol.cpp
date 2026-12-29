// SPDX-License-Identifier: GPL-2.0-or-later
// User Account Control Settings: when Lin09 asks before something changes the computer
#include "admin.h"
#include "look.h"
#include "pages.h"
#include "system.h"
#include <QHBoxLayout>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
struct Level {
    const char *title;
    QStringList points;
    const char *sign, *advice;
};
/// The order is that of Notify
const Level levels[] = {
    {"Never notify me when:", {"Programs try to install software or make changes to my computer", "I make changes to Lin09 settings"}, "security-low", "Not recommended. Every program that an administrator starts can then change the whole computer, without a password."},
    {"Notify me only when programs try to make changes to my computer (do not dim my desktop)", {"Don't notify me when I make changes to Lin09 settings"}, "security-low", "Not recommended. Choose this only if it takes a long time to dim the desktop on your computer."},
    {"Default - Notify me only when programs try to make changes to my computer", {"Don't notify me when I make changes to Lin09 settings"}, "dialog-information", "Recommended if you use familiar programs and visit familiar websites."},
    {"Always notify me when:", {"Programs try to install software or make changes to my computer", "I make changes to Lin09 settings"}, "dialog-information", "Recommended if you routinely install new software and visit unfamiliar websites."},
};
}

PageView *accountControlPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Choose when to be notified about changes to your computer", "User Account Control helps prevent potentially harmful programs from making changes to your computer.");
    s->pane = false;
    s->body()->setContentsMargins(40, 22, 40, 20);
    s->action("Tell me more about User Account Control settings", [] { help("accountcontrol"); });
    s->gap(12);

    auto *scale = new QVBoxLayout;
    auto *slider = new QSlider(Qt::Vertical);
    slider->setRange(int(Notify::Never), int(Notify::Always));
    slider->setPageStep(1);
    slider->setTickInterval(1);
    slider->setTickPosition(QSlider::TicksBothSides);
    slider->setFixedHeight(224);
    slider->setAccessibleName("When to notify");
    scale->addWidget(label("Always notify", 1, {}, false), 0, Qt::AlignHCenter);
    scale->addWidget(slider, 0, Qt::AlignHCenter);
    scale->addWidget(label("Never notify", 1, {}, false), 0, Qt::AlignHCenter);

    auto *box = new QFrame;
    box->setObjectName("level");
    box->setStyleSheet(QString("QFrame#level { border: 1px solid %1; }").arg(Look::c(0xc8c8c8).name()));
    box->setFixedSize(330, 262);
    auto *v = new QVBoxLayout(box);
    v->setContentsMargins(20, 18, 20, 18);
    v->setSpacing(12);
    auto *name = label({});
    auto *points = new QGridLayout;
    points->setColumnStretch(1, 1);
    points->setHorizontalSpacing(12);
    points->setVerticalSpacing(8);
    QLabel *texts[2], *dots[2];
    for (int i = 0; i < 2; ++i) {
        points->addWidget(dots[i] = label("  \u2022", 1, {}, false), i, 0, Qt::AlignTop);
        points->addWidget(texts[i] = label({}), i, 1);
    }
    auto *sign = new QLabel;
    auto *advice = label({});
    auto *last = new QHBoxLayout;
    last->setSpacing(12);
    last->addWidget(sign, 0, Qt::AlignTop), last->addWidget(advice, 1);
    v->addWidget(name), v->addLayout(points), v->addStretch(1), v->addLayout(last);

    auto *h = new QHBoxLayout;
    h->setContentsMargins(6, 0, 0, 0);
    h->setSpacing(26);
    h->addLayout(scale), h->addWidget(box, 0, Qt::AlignVCenter), h->addStretch(1);
    s->add(h);
    s->stretch();

    const auto show = [=](int level) {
        const auto &l = levels[level];
        name->setText(QString("<b>%1</b>").arg(l.title));
        for (int i = 0; i < 2; ++i) {
            texts[i]->setText(l.points.value(i));
            texts[i]->setVisible(i < l.points.size()), dots[i]->setVisible(i < l.points.size());
        }
        sign->setPixmap(icon(l.sign).pixmap(QSize(16, 16), panel->devicePixelRatio()));
        advice->setText(l.advice);
        slider->setAccessibleDescription(QString(l.title) + ' ' + l.points.join(". "));
    };
    QObject::connect(slider, &QSlider::valueChanged, s, show);
    slider->setValue(int(notifyLevel()));
    show(slider->value());

    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    foot->addStretch(1);
    auto *ok = new QPushButton(icon("lin09-shield", "security-high"), "OK"), *cancel = new QPushButton("Cancel");
    for (auto *b : {ok, cancel})
        b->setMinimumWidth(84), foot->addWidget(b);
    QObject::connect(cancel, &QPushButton::clicked, s, [panel] { panel->go("users"); });
    QObject::connect(ok, &QPushButton::clicked, s, [=] {
        if (slider->value() == int(notifyLevel()))
            return panel->go("users");
        runLater(s, "pkexec", {"/usr/libexec/lin09-uac-level", QString::number(slider->value())}, [=](int code, const QString &out) {
            if (code == 0)
                panel->go("users");
            else if (code != 126 && code != 127)
                error(s, "User Account Control", "The setting could not be saved", out.toHtmlEscaped());
        });
    });
    s->setFocusProxy(slider);
    return s;
}
