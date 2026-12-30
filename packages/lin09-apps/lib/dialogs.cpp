// SPDX-License-Identifier: GPL-2.0-or-later
#include "dialogs.h"
#include <KApplicationTrader>
#include <KService>
#include "look.h"
#include "window.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>

namespace Lin09
{
using Look::c;

Dialog::Dialog(QWidget *parent, const QString &title) : QDialog(parent)
{
    setWindowTitle(title);
    auto v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto white = new QWidget(this);
    m_top = new QHBoxLayout(white);
    m_top->setContentsMargins(14, 14, 16, 16);
    m_top->setSpacing(12);
    m_body = new QVBoxLayout;
    m_body->setSpacing(9);
    m_top->addLayout(m_body, 1);
    v->addWidget(white, 1);
    m_footer = new QWidget(this);
    m_foot = new QHBoxLayout(m_footer);
    m_foot->setContentsMargins(14, 10, 12, 10);
    m_foot->addStretch(1);
    v->addWidget(m_footer);
}
void Dialog::setSheet()
{
    m_top->setContentsMargins(7, 7, 7, 0);
    m_foot->setContentsMargins(8, 9, 7, 9);
}

void Dialog::showEvent(QShowEvent *e)
{
    m_footer->setVisible(m_foot->count() > 1); // no grey strip under links alone
    // when there is something to write, writing starts there
    if (auto *edit = findChild<QLineEdit *>(); edit && edit->isEnabled() && !edit->isReadOnly() && (!focusWidget() || qobject_cast<QPushButton *>(focusWidget())))
        edit->setFocus();
    if (!testAttribute(Qt::WA_Resized) && layout()->hasHeightForWidth()) { // Qt guesses too much room for texts with several lines
        const int w = qBound(minimumWidth(), sizeHint().width(), maximumWidth());
        resize(w, qMax(minimumHeight(), layout()->totalHeightForWidth(w)));
    }
    QDialog::showEvent(e);
}

void Dialog::setInstruction(const QString &text, const QIcon &icon)
{
    if (!icon.isNull()) {
        auto l = new QLabel;
        l->setPixmap(icon.pixmap(QSize(32, 32), devicePixelRatio()));
        l->setAlignment(Qt::AlignTop);
        m_top->insertWidget(0, l);
    }
    auto l = label(text, 1.22, blue());
    m_body->insertWidget(0, l);
}
QPushButton *Dialog::addButton(const QString &text, bool isDefault)
{
    auto b = new QPushButton(text, m_footer);
    b->setMinimumWidth(84);
    b->setAutoDefault(true);
    const int n = m_count++;
    connect(b, &QPushButton::clicked, this, [this, n] { m_clicked = true; done(n); });
    m_foot->addWidget(b);
    if (isDefault) {
        b->setDefault(true);
        b->setFocus();
    }
    return b;
}
/// Y for "Yes", N for "No": a letter alone is enough when no text field has the focus
void Dialog::keyPressEvent(QKeyEvent *e)
{
    if (const auto letter = e->text(); letter.size() == 1 && letter[0].isLetter() && !(e->modifiers() & ~Qt::ShiftModifier))
        for (auto *b : m_footer->findChildren<QPushButton *>())
            if (b->isEnabled() && b->text().remove('&').startsWith(letter, Qt::CaseInsensitive)) {
                b->animateClick();
                return;
            }
    if (!turnPage(this, e))
        QDialog::keyPressEvent(e);
}
int Dialog::choose()
{
    m_clicked = false;
    const int r = exec();
    return m_clicked ? r : -1;
}
void Dialog::addFooter(QWidget *w) { m_foot->insertWidget(m_foot->count() - 1 - m_count, w); }
void Dialog::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    const QRect f = m_footer->geometry();
    p.fillRect(f, c(0xf0f0f0));
    p.fillRect(QRect(0, f.top(), width(), 1), c(0xdfdfdf));
}

CommandLink::CommandLink(const QString &title, const QString &text, QWidget *parent, const QIcon &icon) : QAbstractButton(parent), m_text(text), m_hover(new Hover(this))
{
    setText(title);
    setIcon(icon);
    setIconSize(QSize(icon.isNull() ? 20 : 32, icon.isNull() ? 20 : 32));
    setFocusPolicy(Qt::StrongFocus);
    QSizePolicy s(QSizePolicy::Expanding, QSizePolicy::Preferred);
    s.setHeightForWidth(true);
    setSizePolicy(s);
}
int CommandLink::heightForWidth(int w) const
{
    const int left = iconSize().width() + 18;
    const int t = QFontMetrics(big(1.22)).height(), b = m_text.isEmpty() ? 0 : QFontMetrics(font()).boundingRect(QRect(0, 0, qMax(60, w - left - 10), 2000), Qt::TextWordWrap, m_text).height() + 3;
    return qMax(t + b, iconSize().height()) + 18;
}
QSize CommandLink::sizeHint() const { return {330, heightForWidth(330)}; }
void CommandLink::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        click();
    else if (e->key() == Qt::Key_Down)
        focusNextChild();
    else if (e->key() == Qt::Key_Up)
        focusPreviousChild();
    else
        QAbstractButton::keyPressEvent(e);
}
void CommandLink::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    const qreal h = m_hover->value();
    if (isDown())
        Look::paint(&p, rect(), Look::plate(0xb8c8d8, 0xeff4f9, 0xeaf0f6, 0xe6edf4, 0xe9eff6));
    else if (h > 0 || hasFocus()) {
        p.setOpacity(qMax(h, hasFocus() ? .6 : 0.0));
        Look::paint(&p, rect(), Look::plate(0xc9d7e6, 0xffffff, 0xfcfdfe, 0xf4f7fa, 0xf2f5f9));
        p.setOpacity(1);
    }
    const int s = iconSize().width();
    if (icon().isNull()) { // the green arrow
        p.setRenderHint(QPainter::Antialiasing);
        p.save();
        p.translate(10, 11);
        QLinearGradient g(0, 0, 0, 18);
        g.setColorAt(0, QColor(0x7fd06a)), g.setColorAt(.5, QColor(0x37a32c)), g.setColorAt(1, QColor(0x1c7f1c));
        p.setBrush(g);
        p.setPen(QPen(QColor(0x1b6b1b), 1));
        p.drawPolygon(QPolygonF({QPointF(1, 6.5), QPointF(9, 6.5), QPointF(9, 2), QPointF(17.5, 9.5), QPointF(9, 17), QPointF(9, 12.5), QPointF(1, 12.5)}));
        p.restore();
    } else
        icon().paint(&p, QRect(9, 9, s, s), Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
    const QFont f = big(1.22);
    const QFontMetrics fm(f);
    const int left = s + 18;
    p.setFont(f);
    p.setPen(!isEnabled() ? c(0xa0a0a0) : h > .5 ? (Look::dark ? blue().lighter(110) : QColor(0x0754c8)) : blue());
    const bool one = m_text.isEmpty();
    p.drawText(QRect(left, one ? 0 : 8, width() - left - 8, one ? height() : fm.height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    if (!one) {
        p.setFont(font());
        p.setPen(isEnabled() ? c(0x1f2f4a) : c(0xa0a0a0));
        p.drawText(QRect(left, 8 + fm.height() + 1, width() - left - 10, height()), Qt::TextWordWrap | Qt::AlignTop, m_text);
    }
}

int ask(QWidget *parent, const QString &title, const QString &instruction, const QString &text, const QStringList &buttons, int def, const QIcon &icon)
{
    Dialog d(parent, title);
    d.setInstruction(instruction, icon);
    if (!text.isEmpty())
        d.body()->addWidget(label(text));
    for (int i = 0; i < buttons.size(); i++)
        d.addButton(buttons[i], i == def);
    d.setMinimumWidth(qMin(480, qMax(340, QFontMetrics(big(1.22)).horizontalAdvance(instruction) + (icon.isNull() ? 40 : 90))));
    if (icon.name().startsWith("dialog-") && icon.name() != "dialog-question")
        playSound(icon.name());
    return d.choose();
}
void message(QWidget *parent, const QString &title, const QString &instruction, const QString &text) { ask(parent, title, instruction, text, {"OK"}, 0, icon("dialog-information")); }
void error(QWidget *parent, const QString &title, const QString &instruction, const QString &text) { ask(parent, title, instruction, text, {"OK"}, 0, icon("dialog-error")); }
Save askSave(QWidget *parent, const QString &document)
{
    const int r = ask(parent, App::self()->info().name, QString("Do you want to save changes to %1?").arg(document), {}, {"Save", "Don't Save", "Cancel"});
    return r == 0 ? Save::Save : r == 1 ? Save::Discard : Save::Cancel;
}

bool canSaveTo(QWidget *parent, const QString &path)
{
    const QFileInfo f(path);
    if (!f.exists() || f.isWritable())
        return true;
    message(parent, App::self()->info().name, f.fileName() + " is read-only", "Save it with another name or in another folder.");
    return false;
}

QString folderFor(const QString &path, QStandardPaths::StandardLocation usual, bool toSave)
{
    const auto folder = QFileInfo(path).path();
    // the Explorer brings files from phones and archives to a folder that is emptied the next day
    const bool copy = folder.startsWith(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation));
    return path.isEmpty() || copy || (toSave && !QFileInfo(folder).isWritable()) ? QStandardPaths::writableLocation(usual) : folder;
}

class Banner : public QWidget
{
public:
    explicit Banner(QWidget *p) : QWidget(p) { setFixedHeight(76); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, width(), height());
        g.setColorAt(0, QColor(0x0f3f8f)), g.setColorAt(.55, QColor(0x2f86d8)), g.setColorAt(1, QColor(0x8fd6f4));
        p.fillRect(rect(), g);
        QPainterPath s;
        s.moveTo(width() * .35, 0), s.lineTo(width() * .6, 0), s.lineTo(width() * .42, height()), s.lineTo(width() * .1, height());
        p.fillPath(s, QColor(255, 255, 255, 26));
        icon("lin09-logo-icon", "start-here").paint(&p, QRect(18, 12, 52, 52));
        QFont f = big(2.3);
        p.setFont(f);
        p.setPen(Qt::white);
        const int w = QFontMetrics(f).horizontalAdvance("Lin");
        p.drawText(QRect(84, 0, 200, height()), Qt::AlignVCenter, "Lin");
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRect(84 + w, 0, 200, height()), Qt::AlignVCenter, "09");
        p.fillRect(0, height() - 1, width(), 1, QColor(0x1c5ca8));
    }
};

void about(QWidget *parent)
{
    const AppInfo &i = App::self()->info();
    Dialog d(parent, "About " + i.name);
    static_cast<QVBoxLayout *>(d.layout())->insertWidget(0, new Banner(&d));
    d.body()->addWidget(label(i.name, 1.3, blue()));
    d.body()->addWidget(label(QString("Version 1.0 on %1<br>%2").arg(QSysInfo::prettyProductName().toHtmlEscaped(), i.text.toHtmlEscaped())));
    d.body()->addWidget(label("Free software under the GNU General Public License, version 2 or later. You may use it, look at how it works, change it and pass it on."));
    d.addButton("OK", true);
    d.setFixedWidth(430);
    d.exec();
}

namespace
{
/// An open list of suggestions keeps the key Enter and only closes. This presses the default button of the window too.
class EnterKey : public QObject
{
public:
    explicit EnterKey(QComboBox *box) : QObject(box), m_box(box) { box->completer()->popup()->installEventFilter(this); }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::KeyPress)
            if (const int key = static_cast<QKeyEvent *>(e)->key(); key == Qt::Key_Return || key == Qt::Key_Enter)
                QTimer::singleShot(0, this, &EnterKey::press); // after the list has put the chosen line into the box
        return false;
    }

private:
    void press()
    {
        for (auto *b : m_box->window()->findChildren<QPushButton *>())
            if (b->isDefault())
                return b->click();
    }
    QComboBox *m_box;
};
}

void typeInto(QComboBox *box, bool suggestions)
{
    box->setEditable(true);
    box->setInsertPolicy(QComboBox::NoInsert);
    if (!suggestions)
        return box->setCompleter(nullptr);
    box->completer()->setCompletionMode(QCompleter::PopupCompletion);
    box->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    new EnterKey(box);
}

void sendMail(QWidget *parent, const QStringList &files, const QString &subject, const QString &text)
{
    if (!KApplicationTrader::preferredService("x-scheme-handler/mailto")) {
        switch (ask(parent, "E-mail", "There is no e-mail program on this computer", "You can find one in Get Programs, for example Thunderbird. If there is one already, choose it in Default Programs.", {"Get Programs", "Default Programs", "Close"}, 0, icon("internet-mail"))) {
        case 0: run("lin09-getprograms", {"--search", "Thunderbird"}); break;
        case 1: run("lin09-controlpanel", {"defaults"}); break;
        }
        return;
    }
    QStringList a;
    if (!subject.isEmpty())
        a << "--subject" << subject;
    if (!text.isEmpty())
        a << "--body" << text;
    for (const auto &f : files)
        a << "--attach" << f;
    run("xdg-email", a);
}
}
