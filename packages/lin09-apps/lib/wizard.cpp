// SPDX-License-Identifier: GPL-2.0-or-later
#include "wizard.h"
#include "widgets.h"
#include <QKeyEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVBoxLayout>

namespace Lin09
{
Wizard::Wizard(const QString &title, const QIcon &icon, QWidget *parent) : Window(parent), m_back(new QAction(this))
{
    setWindowTitle(title);
    setWindowIcon(icon);
    setCloseOnly();
    m_back->setEnabled(false);
    m_back->setShortcuts({QKeySequence(Qt::ALT | Qt::Key_Left), QKeySequence(Qt::Key_Back)});
    addAction(m_back);
    Window::setBack(m_back);
    connect(m_back, &QAction::triggered, this, [this] {
        if (const auto go = m_goBack)
            go();
    });
    setMinimumSize(560, 400);
    resize(620, 470);
}

QVBoxLayout *Wizard::page(const QString &heading, const QString &text)
{
    auto *all = new QWidget;
    auto *v = new QVBoxLayout(all);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_white = new QWidget;
    auto *body = new QVBoxLayout(m_white);
    body->setContentsMargins(38, 20, 38, 14);
    body->setSpacing(9);
    body->addWidget(label(heading.toHtmlEscaped(), 1.33, blue()));
    if (!text.isEmpty())
        body->addWidget(label(text));
    v->addWidget(m_white, 1);
    m_footer = new QWidget;
    m_foot = new QHBoxLayout(m_footer);
    m_foot->setContentsMargins(20, 10, 12, 10);
    m_foot->setSpacing(8);
    m_foot->addStretch(1);
    m_feet = 0;
    v->addWidget(m_footer);
    m_bar = nullptr;
    setBack({});
    if (auto *old = takeCentralWidget())
        old->hide(), old->deleteLater(); // one of its buttons may have brought us here
    setCentralWidget(all);
    all->setFocus();
    return body;
}

void Wizard::workPage(const QString &heading, const QString &text)
{
    auto *body = page(heading);
    body->addSpacing(24);
    body->addWidget(m_doing = label(text));
    m_bar = new QProgressBar;
    m_bar->setRange(0, 1000);
    m_bar->setTextVisible(false);
    m_bar->setFixedHeight(17);
    m_bar->setAccessibleName(heading);
    body->addWidget(m_bar);
    body->addStretch(1);
}

void Wizard::setProgress(qreal value, const QString &text)
{
    if (!m_bar)
        return;
    if (!text.isEmpty())
        m_doing->setText(text.toHtmlEscaped());
    m_bar->setMaximum(value < 0 ? 0 : 1000);
    if (value < 0)
        return;
    auto *move = m_bar->findChild<QPropertyAnimation *>();
    if (!move) {
        move = new QPropertyAnimation(m_bar, "value", m_bar);
        move->setEasingCurve(QEasingCurve::OutCubic);
    }
    const int to = qRound(qBound(0., value, 1.) * 1000);
    if (move->state() == QAbstractAnimation::Running && move->endValue().toInt() == to)
        return;
    move->stop();
    move->setDuration(300);
    move->setStartValue(m_bar->value());
    move->setEndValue(to);
    move->start();
}

QPushButton *Wizard::addButton(const QString &text, std::function<void()> action, bool isDefault)
{
    auto *b = new QPushButton(text);
    b->setMinimumWidth(84);
    b->setAutoDefault(true);
    connect(b, &QPushButton::clicked, this, std::move(action));
    m_foot->addWidget(b);
    if (isDefault) {
        b->setDefault(true);
        b->setFocus();
    }
    return b;
}

void Wizard::addFoot(QWidget *w) { m_foot->insertWidget(m_feet++, w); }

void Wizard::setBack(std::function<void()> action)
{
    m_goBack = std::move(action);
    m_back->setEnabled(bool(m_goBack));
}

void Wizard::paintEvent(QPaintEvent *e)
{
    Window::paintEvent(e);
    if (!m_white)
        return;
    QPainter p(this);
    p.fillRect(QRect(m_white->mapTo(this, QPoint()), m_white->size()), palette().base());
    const QRect foot(m_footer->mapTo(this, QPoint()), m_footer->size());
    p.fillRect(foot, palette().window());
    p.fillRect(QRect(foot.topLeft(), QSize(foot.width(), 1)), isDark(this) ? QColor(0x4a4a4a) : QColor(0xdfdfdf));
}

void Wizard::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        close();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        // the button with the focus, or the one that is meant for Enter
        const auto buttons = m_footer->findChildren<QPushButton *>();
        for (auto *b : buttons)
            if (b->isEnabled() && (b->hasFocus() || (b->isDefault() && !qobject_cast<QPushButton *>(focusWidget()))))
                return b->animateClick();
    } else
        Window::keyPressEvent(e);
}
}
