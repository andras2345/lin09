// SPDX-License-Identifier: GPL-2.0-or-later
#include "propertysheet.h"
#include "look.h"
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QGroupBox>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>

namespace Lin09
{
PropertySheet::PropertySheet(QWidget *parent, const QString &title, const QIcon &icon) : Dialog(parent, title), m_tabs(new QTabWidget)
{
    if (!icon.isNull())
        setWindowIcon(icon);
    setSheet();
    body()->addWidget(m_tabs, 1);
    auto *ok = addButton("OK", true);
    auto *cancel = addButton("Cancel");
    m_apply = addButton("&Apply");
    m_apply->setEnabled(false);
    for (auto *b : {ok, m_apply}) // these decide themselves whether the window closes
        b->disconnect(this);
    connect(ok, &QPushButton::clicked, this, [this] {
        if (apply())
            accept();
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_apply, &QPushButton::clicked, this, &PropertySheet::apply);
}

void PropertySheet::onlyClose()
{
    const auto l = findChildren<QPushButton *>();
    for (auto *b : l)
        if (b->text() == "OK")
            b->setText("Close");
        else if (b->text() == "Cancel" || b == m_apply)
            b->hide();
}

QVBoxLayout *PropertySheet::page(const QString &name)
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(12, 12, 12, 12);
    v->setSpacing(9);
    addPage(name, w);
    return v;
}

void PropertySheet::addPage(const QString &name, QWidget *page)
{
    page->setBackgroundRole(QPalette::Base);
    page->setAutoFillBackground(true);
    m_tabs->addTab(page, name);
    m_pages << Page{page, {}, false};
}

void PropertySheet::setChanged(QWidget *inside)
{
    if (m_quiet || !isVisible())
        return;
    for (auto &p : m_pages)
        if (p.save && (p.widget == inside || p.widget->isAncestorOf(inside)))
            p.changed = true, m_apply->setEnabled(true);
}

void PropertySheet::quietly(const std::function<void()> &f)
{
    ++m_quiet;
    f();
    --m_quiet;
}

/// Everything on the pages that can have another value. What only leads somewhere, such as a list to choose from, has the property "quiet".
void PropertySheet::watch(QWidget *w)
{
    const auto changed = [this, w] { setChanged(w); };
    if (w->property("quiet").toBool())
        return;
    if (auto *x = qobject_cast<QAbstractButton *>(w); x && x->isCheckable())
        connect(x, &QAbstractButton::toggled, this, changed);
    else if (auto *x = qobject_cast<QGroupBox *>(w); x && x->isCheckable())
        connect(x, &QGroupBox::toggled, this, changed);
    else if (auto *x = qobject_cast<QComboBox *>(w))
        connect(x, &QComboBox::currentIndexChanged, this, changed), connect(x, &QComboBox::editTextChanged, this, changed);
    else if (auto *x = qobject_cast<QSlider *>(w))
        connect(x, &QSlider::valueChanged, this, changed);
    else if (auto *x = qobject_cast<QSpinBox *>(w))
        connect(x, &QSpinBox::valueChanged, this, changed);
    else if (auto *x = qobject_cast<QDateTimeEdit *>(w))
        connect(x, &QDateTimeEdit::dateTimeChanged, this, changed);
    else if (auto *x = qobject_cast<QLineEdit *>(w); x && !qobject_cast<QComboBox *>(w->parentWidget()) && !qobject_cast<QAbstractSpinBox *>(w->parentWidget()))
        connect(x, &QLineEdit::textEdited, this, changed);
    else if (auto *x = qobject_cast<QAbstractItemView *>(w); x && x->model() && !qobject_cast<QComboBox *>(w->window()))
        connect(x->model(), &QAbstractItemModel::dataChanged, this, [changed](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
            if (roles.isEmpty() || roles.contains(Qt::CheckStateRole))
                changed();
        });
}

void PropertySheet::showEvent(QShowEvent *e)
{
    if (!property("watched").toBool()) {
        setProperty("watched", true);
        for (const auto &p : std::as_const(m_pages))
            for (auto *w : p.widget->findChildren<QWidget *>())
                watch(w);
        // as wide as the titles of the pages, so that none hides behind arrows
        m_tabs->setMinimumWidth(qMax(m_tabs->minimumWidth(), m_tabs->tabBar()->sizeHint().width() + 6));
    }
    Dialog::showEvent(e);
}

bool PropertySheet::apply()
{
    for (auto &p : m_pages)
        if (p.changed) {
            if (p.save && !p.save()) {
                m_tabs->setCurrentWidget(p.widget);
                return false;
            }
            p.changed = false;
        }
    m_apply->setEnabled(false);
    Q_EMIT applied();
    return true;
}

void PropertySheet::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter(this).fillRect(rect(), Look::c(0xf0f0f0));
}

// ---------------------------------------------------------------- parts

static QLayout *indented(QWidget *w, int by)
{
    auto *h = new QHBoxLayout;
    h->setContentsMargins(by, 0, 0, 0);
    h->addWidget(w);
    return h;
}

QVBoxLayout *PropertySheet::box(QVBoxLayout *in, const QString &title, QGroupBox **made)
{
    auto *b = new QGroupBox(title);
    auto *v = new QVBoxLayout(b);
    v->setSpacing(7);
    in->addWidget(b);
    if (made)
        *made = b;
    return v;
}

QHBoxLayout *PropertySheet::row(QVBoxLayout *in, const QList<QWidget *> &widgets, int indent)
{
    auto *h = new QHBoxLayout;
    h->setContentsMargins(indent, 0, 0, 0);
    h->setSpacing(8);
    for (auto *w : widgets)
        w ? h->addWidget(w) : h->addStretch(1);
    in->addLayout(h);
    return h;
}

QCheckBox *PropertySheet::check(QVBoxLayout *in, const QString &text, bool on, int indent)
{
    auto *b = new QCheckBox(text);
    b->setChecked(on);
    in->addLayout(indented(b, indent));
    return b;
}

QRadioButton *PropertySheet::radio(QVBoxLayout *in, const QString &text, bool on, int indent)
{
    auto *b = new QRadioButton(text);
    b->setChecked(on);
    indent ? in->addLayout(indented(b, indent)) : in->addWidget(b);
    return b;
}

QLabel *PropertySheet::caption(const QString &text, QWidget *of, bool wrap)
{
    auto *l = label(text, 1, {}, wrap);
    l->setBuddy(of);
    return l;
}

QSlider *PropertySheet::slider(QVBoxLayout *in, const QString &name, const QString &left, const QString &right, int from, int to, int value, int indent)
{
    auto *s = new QSlider(Qt::Horizontal);
    s->setRange(from, to);
    s->setTickPosition(QSlider::TicksBelow);
    s->setTickInterval(qMax(1, (to - from) / 10));
    s->setPageStep(qMax(1, (to - from) / 10));
    s->setValue(value);
    s->setAccessibleName(QString(name).remove('&'));
    QList<QWidget *> l{label(left, 1, {}, false), s, label(right, 1, {}, false)};
    if (!name.isEmpty())
        l.prepend(caption(name, s));
    row(in, l, indent)->setStretch(name.isEmpty() ? 1 : 2, 1);
    return s;
}

QPushButton *PropertySheet::button(const QString &text, std::function<void()> f, bool admin)
{
    auto *b = new QPushButton(text);
    b->setAutoDefault(false);
    if (admin)
        b->setIcon(icon("lin09-shield", "security-high"));
    if (f)
        QObject::connect(b, &QPushButton::clicked, b, [f] { f(); });
    return b;
}
}
