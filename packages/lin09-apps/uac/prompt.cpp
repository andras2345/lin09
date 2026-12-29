// SPDX-License-Identifier: GPL-2.0-or-later
#include "prompt.h"
#include "glass.h"
#include "look.h"
#include <KModifierKeyInfo>
#include <KWindowEffects>
#include <LayerShellQt/Window>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>
#include <QWindow>

using namespace Lin09;

constexpr int Width = 470, Border = 8, Top = 30;

// ---------------------------------------------------------------- the question in its coloured band

namespace
{
class Band : public QWidget
{
public:
    Band(bool known, bool own) : m_known(known), m_own(own)
    {
        const auto question = known ? QStringLiteral("Do you want to allow the following program to make changes to this computer?")
                                    : QStringLiteral("Do you want to allow the following program from an unknown publisher to make changes to this computer?");
        setAccessibleName(question);
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(12, 7, 12, 8);
        h->setSpacing(13);
        auto *sign = new QLabel;
        sign->setPixmap(icon(!known ? "security-medium" : own ? "lin09-shield" : "lin09-shield-question").pixmap(QSize(32, 32), qApp->devicePixelRatio()));
        h->addWidget(sign, 0, Qt::AlignVCenter);
        auto *text = label(question, 1.2, known ? Qt::white : QColor(0x1a1a00));
        h->addWidget(text, 1);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QLinearGradient g(0, 0, width(), 0);
        g.setColorAt(0, m_known ? QColor(0x073f6e) : QColor(0xf4b200));
        g.setColorAt(1, m_known ? QColor(0x137698) : QColor(0xffcc45));
        p.fillRect(rect(), g);
    }

private:
    bool m_known, m_own;
};

/// "Show details" with the round arrow
class Details : public QAbstractButton
{
public:
    Details() : m_hover(new Hover(this, 120))
    {
        setCheckable(true);
        setText("Show details");
        setFocusPolicy(Qt::TabFocus);
        connect(this, &QAbstractButton::toggled, this, [this](bool on) { setText(on ? "Hide details" : "Show details"); });
    }
    QSize sizeHint() const override { return {30 + fontMetrics().horizontalAdvance("Show details") + 6, 22}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF round(1, (height() - 19) / 2., 19, 19);
        QLinearGradient g(round.topLeft(), round.bottomLeft());
        const qreal hot = m_hover->value();
        g.setColorAt(0, Look::mix(Look::c(0xffffff), Look::c(0xeaf6fd), hot));
        g.setColorAt(1, Look::mix(Look::c(0xd6d6d6), Look::c(0xa7d9f5), hot));
        p.setBrush(g);
        p.setPen(QPen(Look::mix(Look::c(0x707070), Look::c(0x3c7fb1), hot), 1));
        p.drawEllipse(round);
        p.setPen(QPen(Look::c(0x222222), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const qreal d = isChecked() ? -1 : 1;
        const QPointF c = round.center();
        p.drawPolyline(QPolygonF{c + QPointF(-3.6, -1.7 * d), c + QPointF(0, 1.9 * d), c + QPointF(3.6, -1.7 * d)});
        p.setPen(palette().color(QPalette::WindowText));
        QFont f = font();
        f.setUnderline(hasFocus());
        p.setFont(f);
        p.drawText(rect().adjusted(28, 0, 0, 0), Qt::AlignVCenter, text());
    }

private:
    Hover *m_hover;
};
}

// ---------------------------------------------------------------- the administrators

/// One of them. The field for the password belongs to the chosen one.
class Prompt::Person : public QAbstractButton
{
public:
    explicit Person(const Account &a) : account(a), m_hover(new Hover(this, 120))
    {
        setText(a.name);
        setFocusPolicy(Qt::NoFocus);
        auto *h = new QHBoxLayout(this);
        h->setContentsMargins(9, 9, 12, 9);
        h->setSpacing(15);
        m_picture = new QLabel;
        h->addWidget(m_picture, 0, Qt::AlignVCenter);
        auto *v = new QVBoxLayout;
        v->setSpacing(5);
        v->addStretch(1);
        m_name = label(a.name.toHtmlEscaped(), 1, {}, false);
        password = new QLineEdit;
        password->setEchoMode(QLineEdit::Password);
        password->setPlaceholderText("Password");
        password->setAccessibleName("Password of " + a.name);
        password->setFixedWidth(210);
        note = label({}, 1, {}, true);
        v->addWidget(m_name);
        v->addWidget(password);
        v->addWidget(note);
        v->addStretch(1);
        h->addLayout(v);
        h->addStretch(1);
        for (auto *w : std::initializer_list<QWidget *>{m_picture, m_name, note})
            w->setAttribute(Qt::WA_TransparentForMouseEvents);
        open(false);
    }
    void open(bool on)
    {
        m_open = on;
        m_picture->setPixmap(accountPicture(account, on ? 60 : 36, qApp->devicePixelRatio()));
        password->setVisible(on && account.password);
        note->setVisible(on && !note->text().isEmpty());
        setCursor(on ? Qt::ArrowCursor : Qt::PointingHandCursor);
        updateGeometry();
        update();
    }
    void say(const QString &text, bool bad)
    {
        note->setText(text.toHtmlEscaped());
        auto colors = note->palette();
        colors.setColor(QPalette::WindowText, bad ? isDark(this) ? QColor(0xff9d90) : QColor(0xb01010) : palette().color(QPalette::WindowText));
        note->setPalette(colors);
        note->setVisible(m_open && !text.isEmpty());
    }
    QSize sizeHint() const override { return layout()->sizeHint(); }
    const Account account;
    QLineEdit *password;
    QLabel *note;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (m_open) {
            // the light blue of the chosen one
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(0, 0, 0, height());
            g.setColorAt(0, Look::c(0xeff6ff)), g.setColorAt(1, Look::c(0xcde2fe));
            p.setBrush(g);
            p.setPen(Look::c(0x84acdd));
            p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 2, 2);
        } else if (m_hover->value() > 0) {
            p.setOpacity(m_hover->value());
            Look::row(&p, rect(), false, true, true);
        }
    }

private:
    QLabel *m_picture, *m_name;
    Hover *m_hover;
    bool m_open = false;
};

// ---------------------------------------------------------------- the contents

Prompt::Prompt(const Program &program, const QString &reason, const QString &action, const QList<Account> &people) : m_known(!program.publisher.isEmpty())
{
    Look::dark = isDark(nullptr);
    setFixedWidth(Width);
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(m_band = new Band(m_known, program.own()));

    auto *middle = new QVBoxLayout;
    middle->setContentsMargins(17, 18, 17, 16);
    middle->setSpacing(9);
    auto *facts = new QGridLayout;
    facts->setContentsMargins(35, 0, 0, 5);
    facts->setHorizontalSpacing(8);
    facts->setVerticalSpacing(1);
    facts->setColumnMinimumWidth(0, 44);
    facts->setColumnStretch(2, 1);
    auto *picture = new QLabel;
    picture->setPixmap(program.icon.pixmap(QSize(32, 32), qApp->devicePixelRatio()));
    facts->addWidget(picture, 0, 0, 3, 1, Qt::AlignTop);
    int row = 0;
    for (const auto &[name, value] : {std::pair{QStringLiteral("Program name:"), program.name.toHtmlEscaped()}, {m_known ? "Verified publisher:" : "Publisher:", "<b>" + (m_known ? program.publisher.toHtmlEscaped() : QStringLiteral("Unknown")) + "</b>"},
                                      {QStringLiteral("File origin:"), program.origin}}) {
        facts->addWidget(label(name, 1, {}, false), row, 1, Qt::AlignTop);
        facts->addWidget(label(value), row++, 2);
    }
    middle->addLayout(facts);

    const bool passwords = std::any_of(people.begin(), people.end(), [](const Account &a) { return a.password; });
    if (passwords || people.size() > 1) {
        auto *line = new QFrame;
        line->setFixedHeight(1);
        line->setStyleSheet("background: " + Look::c(0xdadada).name());
        middle->addWidget(line);
        middle->addWidget(label(passwords ? "To continue, type an administrator password, and then click Yes." : "To continue, choose an administrator, and then click Yes."));
        for (const auto &a : people) {
            auto *person = new Person(a);
            connect(person, &QAbstractButton::clicked, this, [this, person] { choose(person); });
            connect(person->password, &QLineEdit::returnPressed, this, &Prompt::accept);
            m_people << person;
            middle->addWidget(person);
        }
    } else if (!people.isEmpty()) {
        m_people << new Person(people[0]); // nothing to type: nobody sees it
        m_people[0]->setParent(this);
        m_people[0]->hide();
    }
    all->addLayout(middle);

    m_foot = new QWidget;
    auto *foot = new QVBoxLayout(m_foot);
    foot->setContentsMargins(10, 10, 10, 10);
    foot->setSpacing(10);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    auto *details = new Details;
    m_yes = new QPushButton("&Yes"), m_no = new QPushButton("&No");
    buttons->addWidget(details), buttons->addStretch(1);
    for (auto *b : {m_yes, m_no}) {
        b->setFixedWidth(76);
        b->setAutoDefault(true);
        buttons->addWidget(b);
    }
    foot->addLayout(buttons);
    auto *more = new QWidget;
    auto *facts2 = new QGridLayout(more);
    facts2->setContentsMargins(28, 0, 4, 0);
    facts2->setHorizontalSpacing(8);
    facts2->setVerticalSpacing(3);
    facts2->setColumnStretch(1, 1);
    row = 0;
    auto command = program.command;
    for (auto &word : command)
        if (word.contains(' '))
            word = '"' + word + '"';
    for (const auto &[name, value] : {std::pair{QStringLiteral("Program location:"), command.join(' ').left(400)}, {QStringLiteral("Reason:"), reason}, {QStringLiteral("Action:"), action}}) {
        if (value.isEmpty())
            continue;
        facts2->addWidget(label(name, 1, {}, false), row, 0, Qt::AlignTop);
        // a long path has no place to break
        auto text = value.toHtmlEscaped();
        facts2->addWidget(label(text.replace('/', "/\u200b").replace('.', ".\u200b")), row++, 1);
    }
    more->hide();
    foot->addWidget(more);
    auto *help = label("If you started this program yourself, or if you know its publisher and expected this question, click Yes. If you are not sure, click No. Nothing is changed then.");
    help->hide();
    foot->addWidget(help);
    auto *line = new QFrame;
    line->setFixedHeight(1);
    line->setStyleSheet("background: " + Look::c(0xdfdfdf).name());
    foot->addWidget(line);
    auto *last = new QHBoxLayout;
    auto *decide = new Link("Help me decide", nullptr, [this, help] { help->setVisible(!help->isVisible()), fit(); });
    decide->wrap = false;
    last->addWidget(decide), last->addStretch(1);
    if (account().administrator) {
        auto *change = new Link("Change when these notifications appear", nullptr, [this] { Q_EMIT settingsWanted(); });
        change->wrap = false;
        last->addWidget(change);
    }
    foot->addLayout(last);
    all->addWidget(m_foot);

    connect(details, &QAbstractButton::toggled, this, [this, more](bool on) { more->setVisible(on), fit(); });
    connect(m_yes, &QPushButton::clicked, this, &Prompt::accept);
    connect(m_no, &QPushButton::clicked, this, &Prompt::no);
    auto *keys = new KModifierKeyInfo(this);
    const auto look = [this, keys] {
        if (m_chosen && m_chosen->account.password)
            m_chosen->say(keys->isKeyLocked(Qt::Key_CapsLock) ? "Caps Lock is on" : QString(), false), fit();
    };
    connect(keys, &KModifierKeyInfo::keyLocked, this, [look](Qt::Key key, bool) { key == Qt::Key_CapsLock ? look() : void(); });
    if (!m_people.isEmpty())
        choose(m_people[0]);
    look();
    fit();
}

void Prompt::fit()
{
    layout()->activate();
    setFixedHeight(layout()->totalHeightForWidth(Width));
    Q_EMIT resized();
}

void Prompt::choose(Person *person)
{
    if (m_chosen == person)
        return;
    m_chosen = person;
    for (auto *p : std::as_const(m_people))
        p->open(p == person);
    if (person->account.password)
        person->password->setFocus();
    else
        m_no->setFocus();
    (person->account.password ? m_yes : m_no)->setDefault(true);
    fit();
}

void Prompt::accept()
{
    if (m_chosen && isEnabled())
        Q_EMIT yes(m_chosen->account.login, m_chosen->password->text());
}

void Prompt::setBusy(bool busy)
{
    setEnabled(!busy);
    busy ? setCursor(Qt::BusyCursor) : unsetCursor();
}

void Prompt::refuse(const QString &why)
{
    setBusy(false);
    if (!m_chosen)
        return;
    m_chosen->say(why, true);
    m_chosen->password->clear();
    m_chosen->password->setFocus();
    fit();
}

void Prompt::tell(const QString &text)
{
    if (m_chosen)
        m_chosen->say(text, false), fit();
}

void Prompt::ask(const QString &question, bool visible)
{
    setBusy(false);
    if (!m_chosen)
        return;
    auto *field = m_chosen->password;
    field->setVisible(true);
    field->clear();
    field->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
    field->setPlaceholderText(QString(question).remove(':').trimmed());
    field->setFocus();
    fit();
}

void Prompt::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Base));
    const QRect foot = m_foot->geometry();
    p.fillRect(foot, palette().color(QPalette::Window));
    p.fillRect(QRect(foot.topLeft(), QSize(foot.width(), 1)), Look::c(0xdfdfdf));
}

void Prompt::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        Q_EMIT no();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        (m_yes->isDefault() ? m_yes : m_no)->click();
    else
        QWidget::keyPressEvent(e);
}

void Prompt::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (m_chosen && m_chosen->account.password)
        m_chosen->password->setFocus();
    else
        m_no->setFocus();
}

// ---------------------------------------------------------------- the dark desktop

Shade::Shade(Prompt *prompt, QScreen *on) : m_prompt(prompt)
{
    setWindowTitle("User Account Control");
    setWindowFlags(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    if (on)
        setScreen(on);
    create();
    if (auto *l = LayerShellQt::Window::get(windowHandle())) {
        l->setLayer(LayerShellQt::Window::LayerOverlay);
        l->setAnchors({LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight});
        l->setExclusiveZone(-1);
        l->setKeyboardInteractivity(prompt ? LayerShellQt::Window::KeyboardInteractivityExclusive : LayerShellQt::Window::KeyboardInteractivityNone);
        l->setWantsToBeOnActiveScreen(!on);
        l->setScope("lin09-uac");
    }
    resize((on ? on : screen())->size());
    if (prompt) {
        prompt->setParent(this);
        prompt->hide();
        connect(prompt, &Prompt::resized, this, [this] { QMetaObject::invokeMethod(this, &Shade::place, Qt::QueuedConnection); });
        place();
    }
}

void Shade::appear()
{
    show();
    auto *a = new QVariantAnimation(this);
    a->setDuration(160);
    a->setStartValue(0.);
    a->setEndValue(1.);
    connect(a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_dark = v.toReal(), update(); });
    if (m_prompt)
        connect(a, &QVariantAnimation::finished, this, [this] {
            m_prompt->show();
            place();
            playSound("dialog-warning-auth");
        });
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

QRect Shade::frame() const { return m_prompt->geometry().adjusted(-Border, -Top, Border, Border); }
QRect Shade::closeButton() const { return {frame().right() - Border - 46, frame().top() + 1, 47, 19}; }

void Shade::place()
{
    if (!m_prompt)
        return;
    if (!m_moved)
        m_prompt->move((width() - m_prompt->width()) / 2, qMax(Top, (height() - m_prompt->height() - Top) * 2 / 5 + Top));
    QPainterPath shape;
    shape.addRoundedRect(frame(), 7, 7);
    KWindowEffects::enableBlurBehind(windowHandle(), m_prompt->isVisible() && Glass::self()->transparent(), QRegion(shape.toFillPolygon().toPolygon()));
    update();
}

void Shade::resizeEvent(QResizeEvent *) { place(); }

void Shade::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath dark;
    dark.addRect(rect());
    const QColor black(0, 0, 0, qRound(140 * m_dark));
    if (!m_prompt || !m_prompt->isVisible())
        return p.fillPath(dark, black);
    QPainterPath window;
    window.addRoundedRect(frame(), 7, 7);
    p.fillPath(dark.subtracted(window), black); // the glass shows the desktop as it is
    paintShadow(&p, frame(), 7);
    const QRect f = frame(), c = m_prompt->geometry();
    paintFrame(&p, f, c, {.active = true, .radius = 7, .pixel = 1 / devicePixelRatio()});
    p.setFont(font());
    paintGlowText(&p, QRectF(f.left() + Border + 2, f.top(), f.width() - 100, Top), windowTitle(), Qt::AlignVCenter | Qt::AlignLeft, Qt::black, 1, devicePixelRatio());
    const CaptionButtonState state{.hover = m_hot ? 1. : 0., .pressed = m_down && m_hot, .enabled = true, .active = true, .first = true, .last = true};
    paintCaptionGlow(&p, closeButton(), CaptionButton::Close, state.hover);
    paintCaptionButton(&p, closeButton(), CaptionButton::Close, state);
}

void Shade::mousePressEvent(QMouseEvent *e)
{
    const auto at = e->position().toPoint();
    if (!m_prompt || e->button() != Qt::LeftButton)
        return;
    if (closeButton().contains(at))
        m_down = true, update();
    else if (frame().contains(at))
        m_pulled = true, m_grab = at - m_prompt->pos();
    else
        playSound("bell-window-system"); // nothing else can be used now
}

void Shade::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_prompt)
        return;
    const auto at = e->position().toPoint();
    if (m_pulled) {
        m_moved = true;
        const auto to = at - m_grab;
        m_prompt->move(qBound(Border, to.x(), qMax(Border, width() - m_prompt->width() - Border)), qBound(Top, to.y(), qMax(Top, height() - m_prompt->height() - Border)));
        return place();
    }
    if (const bool hot = closeButton().contains(at); hot != m_hot)
        m_hot = hot, update();
}

void Shade::mouseReleaseEvent(QMouseEvent *e)
{
    m_pulled = false;
    if (std::exchange(m_down, false)) {
        update();
        if (closeButton().contains(e->position().toPoint()))
            Q_EMIT closed();
    }
}
