// SPDX-License-Identifier: GPL-2.0-or-later
// Sticky Notes: colored paper on the desktop. The KWin script lin09-windows puts the notes back in their places.
#include "app.h"
#include "look.h"
#include "widgets.h"
#include <KSharedConfig>
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDBusConnection>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextEdit>
#include <QTextList>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include "dialogs.h"

using namespace Lin09;

struct Paper {
    const char *name;
    QRgb top, bottom, strip;
};
static const Paper papers[] = {{"Blue", 0xd7eefb, 0xb6dcf5, 0xa5cfee}, {"Green", 0xd6f4d0, 0xb7e8b0, 0xa4dc9d}, {"Pink", 0xf7d4f3, 0xeeb6ea, 0xe4a3df}, {"Purple", 0xe0d6fb, 0xc9b9f4, 0xb9a7ea}, {"White", 0xffffff, 0xececec, 0xdedede}, {"Yellow", 0xfdfdc9, 0xf8f59f, 0xf0ec88}};
static const int margin = 9; // room for the shadow

/// "+" and "×", shown while the note is in use
class NoteButton : public QAbstractButton
{
    Q_OBJECT
public:
    NoteButton(bool plus, QWidget *p) : QAbstractButton(p), m_plus(plus), m_hover(new Hover(this))
    {
        setFixedSize(22, 20);
        setFocusPolicy(Qt::NoFocus);
        setToolTip(plus ? "New Note (Ctrl+N)" : "Delete Note (Ctrl+D)");
        setAccessibleName(plus ? "New Note" : "Delete Note");
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(60, 60, 60, 110 + 145 * m_hover->value()), isDown() ? 2.4 : 1.8, Qt::SolidLine, Qt::RoundCap));
        const QPointF c(11, 10);
        const qreal r = m_plus ? 4.5 : 3.6;
        if (m_plus)
            p.drawLine(c - QPointF(r, 0), c + QPointF(r, 0)), p.drawLine(c - QPointF(0, r), c + QPointF(0, r));
        else
            p.drawLine(c - QPointF(r, r), c + QPointF(r, r)), p.drawLine(c + QPointF(-r, r), c + QPointF(r, -r));
    }

private:
    bool m_plus;
    Hover *m_hover;
};

class Note : public QWidget
{
    Q_OBJECT
public:
    Note(int id, const QJsonObject &o) : id(id)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setWindowTitle(QString("Sticky Note %1").arg(id));
        setMouseTracking(true);
        setMinimumSize(130 + 2 * margin, 90 + 2 * margin);
        color = o.contains("color") ? qBound(0, o["color"].toInt(), 5) : 5;
        known = o.contains("x");
        place = {o["x"].toInt(), o["y"].toInt()};
        auto v = new QVBoxLayout(this);
        v->setContentsMargins(margin + 1, margin + 3, margin + 1, margin + 12);
        v->setSpacing(0);
        auto h = new QHBoxLayout;
        h->setContentsMargins(3, 0, 3, 0);
        plus = new NoteButton(true, this), cross = new NoteButton(false, this);
        h->addWidget(plus), h->addStretch(), h->addWidget(cross);
        v->addLayout(h);
        text = new QTextEdit(this);
        text->setFrameShape(QFrame::NoFrame);
        text->viewport()->setAutoFillBackground(false);
        text->setStyleSheet("QTextEdit { background: transparent; color: #222222; }");
        text->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        text->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QFont f("Patrick Hand");
        f.setPointSizeF(13);
        text->document()->setDefaultFont(f);
        text->document()->setDocumentMargin(5);
        if (o.contains("html"))
            text->setHtml(o["html"].toString());
        text->installEventFilter(this);
        v->addWidget(text);
        text->setContextMenuPolicy(Qt::NoContextMenu);
        resize(o.contains("w") ? QSize(o["w"].toInt(), o["h"].toInt()) : QSize(212 + 2 * margin, 196 + 2 * margin));
        connect(text, &QTextEdit::textChanged, this, &Note::changed);
        connect(plus, &QAbstractButton::clicked, this, [this] { Q_EMIT another(this); });
        connect(cross, &QAbstractButton::clicked, this, [this] { Q_EMIT remove(this); });
        shortcut("Ctrl+N", [this] { Q_EMIT another(this); });
        shortcut("Ctrl+D", [this] { Q_EMIT remove(this); });
        shortcut("Ctrl+B", [this] { text->setFontWeight(text->fontWeight() >= QFont::DemiBold ? QFont::Normal : QFont::Bold); });
        shortcut("Ctrl+I", [this] { text->setFontItalic(!text->fontItalic()); });
        shortcut("Ctrl+U", [this] { text->setFontUnderline(!text->fontUnderline()); });
        shortcut("Ctrl+T", [this] { QTextCharFormat c; c.setFontStrikeOut(!text->currentCharFormat().fontStrikeOut()); text->mergeCurrentCharFormat(c); });
        shortcut("Ctrl+Shift+L", [this] {
            QTextCursor c = text->textCursor();
            if (QTextList *l = c.currentList()) {
                l->remove(c.block());
                QTextBlockFormat b;
                b.setIndent(0);
                c.mergeBlockFormat(b);
            } else
                c.createList(QTextListFormat::ListDisc);
        });
        shortcut("Ctrl+Shift+>", [this] { zoom(1.15); });
        shortcut("Ctrl+Shift+<", [this] { zoom(1 / 1.15); });
        for (auto [k, a] : {std::pair{"Ctrl+L", Qt::AlignLeft}, {"Ctrl+E", Qt::AlignHCenter}, {"Ctrl+R", Qt::AlignRight}})
            shortcut(k, [this, a = a] { text->setAlignment(a); });
        active(false);
    }
    QJsonObject save() const
    {
        QJsonObject o{{"color", color}, {"w", width()}, {"h", height()}, {"html", text->toHtml()}};
        if (known)
            o["x"] = place.x(), o["y"] = place.y();
        return o;
    }
    const int id;
    int color;
    bool known;
    QPoint place;
    QTextEdit *text;

Q_SIGNALS:
    void changed();
    void another(Note *from);
    void remove(Note *n);

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(margin, margin, -margin, -margin);
        for (int i = margin; i > 0; i--) { // soft shadow, a little below
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 0, 0, (isActiveWindow() ? 9 : 6)));
            p.drawRoundedRect(r.adjusted(-i + 1, -i + 3, i - 1, i - 1), i, i);
        }
        const Paper &k = papers[color];
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, QColor::fromRgb(k.top)), g.setColorAt(1, QColor::fromRgb(k.bottom));
        p.setRenderHint(QPainter::Antialiasing, false);
        p.fillRect(r, g);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), 24), QColor::fromRgb(k.strip));
        p.setRenderHint(QPainter::Antialiasing);
        if (isActiveWindow()) { // the corner for the size
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(90, 90, 60, 110));
            for (int i = 0; i < 3; i++)
                for (int j = 0; j <= i; j++)
                    p.drawEllipse(QPointF(r.right() - 4 - 4 * j, r.bottom() - 12 + 4 * i), 1, 1);
        }
    }
    Qt::Edges edges(const QPointF &p) const
    {
        Qt::Edges e;
        if (p.x() < margin + 4) e |= Qt::LeftEdge;
        if (p.x() > width() - margin - 5) e |= Qt::RightEdge;
        if (p.y() < margin + 3) e |= Qt::TopEdge;
        if (p.y() > height() - margin - 5) e |= Qt::BottomEdge;
        if (p.x() > width() - margin - 15 && p.y() > height() - margin - 15) e = Qt::RightEdge | Qt::BottomEdge;
        return e;
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const Qt::Edges d = edges(e->position());
        const bool h = d & (Qt::LeftEdge | Qt::RightEdge), v = d & (Qt::TopEdge | Qt::BottomEdge);
        setCursor(h && v ? (d & Qt::LeftEdge) == bool(d & Qt::TopEdge) || d == (Qt::RightEdge | Qt::BottomEdge) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor : h ? Qt::SizeHorCursor : v ? Qt::SizeVerCursor : Qt::ArrowCursor);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        const Qt::Edges d = edges(e->position());
        d ? windowHandle()->startSystemResize(d) : windowHandle()->startSystemMove();
    }
    void contextMenuEvent(QContextMenuEvent *e) override
    {
        QMenu m(this);
        const bool sel = text->textCursor().hasSelection();
        auto add = [&](const char *t, const char *ic, bool on, std::function<void()> f) {
            auto a = m.addAction(icon(ic), t);
            a->setEnabled(on);
            connect(a, &QAction::triggered, this, f);
        };
        add("Cu&t", "edit-cut", sel, [this] { text->cut(); });
        add("&Copy", "edit-copy", sel, [this] { text->copy(); });
        add("&Paste", "edit-paste", text->canPaste(), [this] { text->paste(); });
        add("&Delete", "edit-delete", sel, [this] { text->textCursor().removeSelectedText(); });
        m.addSeparator();
        add("Select &All", "edit-select-all", true, [this] { text->selectAll(); });
        m.addSeparator();
        for (int i = 0; i < 6; i++) {
            auto a = m.addAction(papers[i].name);
            a->setCheckable(true), a->setChecked(i == color);
            connect(a, &QAction::triggered, this, [this, i] { color = i; update(); Q_EMIT changed(); });
        }
        m.exec(e->globalPos());
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::ContextMenu) {
            contextMenuEvent(static_cast<QContextMenuEvent *>(e));
            return true;
        }
        return QWidget::eventFilter(o, e);
    }
    void changeEvent(QEvent *e) override
    {
        if (e->type() == QEvent::ActivationChange)
            active(isActiveWindow());
        QWidget::changeEvent(e);
    }
    void resizeEvent(QResizeEvent *) override { Q_EMIT changed(); }

private:
    void shortcut(const char *key, std::function<void()> f)
    {
        auto a = new QAction(this);
        a->setShortcut(QKeySequence(key));
        connect(a, &QAction::triggered, this, f);
        addAction(a);
    }
    void zoom(qreal k)
    {
        QTextCharFormat c;
        const qreal now = text->fontPointSize() > 0 ? text->fontPointSize() : text->document()->defaultFont().pointSizeF();
        c.setFontPointSize(qBound(7., now * k, 60.));
        text->mergeCurrentCharFormat(c);
    }
    void active(bool on)
    {
        plus->setVisible(on), cross->setVisible(on);
        layout()->activate();
        static_cast<QVBoxLayout *>(layout())->setContentsMargins(margin + 1, margin + (on ? 3 : 26), margin + 1, margin + 12);
        text->setVerticalScrollBarPolicy(on ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        update();
    }
    NoteButton *plus, *cross;
};

class Notes : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lin09.Notes")
public:
    Notes()
    {
        file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lin09/stickynotes.json";
        QDir().mkpath(QFileInfo(file).path());
        timer.setSingleShot(true);
        timer.setInterval(700);
        connect(&timer, &QTimer::timeout, this, &Notes::save);
        connect(qApp, &QGuiApplication::commitDataRequest, this, &Notes::save);
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { if (timer.isActive()) save(); });
    }
    void open()
    {
        QFile f(file);
        if (f.open(QFile::ReadOnly))
            for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array())
                add(v.toObject());
    }
    Note *add(const QJsonObject &o)
    {
        auto n = new Note(++last, o);
        list << n;
        connect(n, &Note::changed, &timer, qOverload<>(&QTimer::start));
        connect(n, &Note::another, this, [this](Note *from) {
            QJsonObject o{{"color", from->color}};
            if (from->known) o["x"] = from->place.x() + 34, o["y"] = from->place.y() + 34;
            Note *k = add(o);
            k->text->setFocus();
            timer.start();
        });
        connect(n, &Note::remove, this, [this](Note *k) {
            if (!k->text->document()->isEmpty() && App::config().readEntry("Ask", true)) {
                const int r = ask(k, "Sticky Notes", "Are you sure you want to delete this note?", {}, {"Yes", "Always delete", "No"}, 0, icon("dialog-warning"));
                if (r == 1) App::config().writeEntry("Ask", false);
                if (r != 0 && r != 1) return;
            }
            list.removeAll(k);
            save();
            k->close();
        });
        connect(n, &QObject::destroyed, this, [this, n] { list.removeAll(n); });
        n->show();
        return n;
    }
    void raise()
    {
        for (Note *n : list)
            n->showNormal(), n->raise(), n->activateWindow();
    }
    QList<Note *> list;

public Q_SLOTS:
    Q_SCRIPTABLE bool place(const QString &title, int &x, int &y)
    {
        for (Note *n : list)
            if (title.endsWith(' ' + QString::number(n->id))) {
                x = n->place.x(), y = n->place.y();
                return n->known;
            }
        return false;
    }
    Q_SCRIPTABLE void moved(const QString &title, int x, int y)
    {
        for (Note *n : list)
            if (title.endsWith(' ' + QString::number(n->id))) {
                n->place = {x, y}, n->known = true;
                timer.start();
            }
    }

private:
    void save()
    {
        QJsonArray a;
        for (Note *n : list)
            a << n->save();
        QSaveFile f(file);
        if (f.open(QFile::WriteOnly)) {
            f.write(QJsonDocument(a).toJson());
            f.commit();
        }
        KConfigGroup c = App::config();
        c.writeEntry("Open", !list.isEmpty()); // the autostart file looks at this
        c.config()->syncNow();
    }
    QString file;
    QTimer timer;
    int last = 0;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"stickynotes", "Sticky Notes", "Notes that stay on the desktop until you delete them.", true});
    Notes notes;
    QDBusConnection::sessionBus().registerObject("/Notes", &notes, QDBusConnection::ExportScriptableSlots);
    notes.open();
    if (notes.list.isEmpty()) {
        if (app.arguments().contains("--session"))
            return 0;
        notes.add({});
    }
    QObject::connect(&app, &App::started, &notes, [&notes] {
        if (notes.list.isEmpty())
            notes.add({});
        notes.raise();
    });
    return app.exec();
}
#include "main.moc"
