// SPDX-License-Identifier: GPL-2.0-or-later
// Snipping Tool: pictures of the screen or a part of it, with pen and highlighter
#include "dialogs.h"
#include "look.h"
#include "window.h"
#include <LayerShellQt/Window>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

using namespace Lin09;
using Look::c;

enum Mode { FreeForm, Rectangular, WindowSnip, FullScreen };

/// Asks the window manager for a picture. @p done gets a null image when that failed or was cancelled.
static void capture(QObject *parent, const QString &method, const QVariantList &before, std::function<void(const QImage &, const QString &)> done)
{
    int fd[2];
    if (pipe2(fd, O_CLOEXEC) != 0)
        return done({}, "no pipe");
    QVariantMap options{{"native-resolution", true}, {"include-cursor", false}, {"include-decoration", true}, {"include-shadow", false}};
    QDBusMessage m = QDBusMessage::createMethodCall("org.kde.KWin", "/org/kde/KWin/ScreenShot2", "org.kde.KWin.ScreenShot2", method);
    m.setArguments(before + QVariantList{options, QVariant::fromValue(QDBusUnixFileDescriptor(fd[1]))});
    auto w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10 * 60 * 1000), parent);
    ::close(fd[1]);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, parent, [w, done, in = fd[0], parent] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> r = *w;
        if (r.isError()) {
            ::close(in);
            return done({}, r.error().name().contains("Cancelled") ? QString() : r.error().message());
        }
        const QVariantMap v = r.value();
        const int width = v["width"].toInt(), height = v["height"].toInt(), stride = v["stride"].toInt();
        const auto format = QImage::Format(v["format"].toUInt());
        const qreal scale = v.value("scale", 1.0).toDouble();
        // the picture arrives through the pipe
        auto t = QThread::create([=] {
            QByteArray d;
            d.reserve(qsizetype(stride) * height);
            char buf[65536];
            pollfd p{in, POLLIN, 0};
            while (d.size() < qsizetype(stride) * height && poll(&p, 1, 5000) > 0) {
                const ssize_t n = read(in, buf, sizeof buf);
                if (n <= 0) break;
                d.append(buf, n);
            }
            ::close(in);
            QImage i;
            if (width > 0 && height > 0 && d.size() >= qsizetype(stride) * height) {
                i = QImage(reinterpret_cast<const uchar *>(d.constData()), width, height, stride, format).copy();
                i.setDevicePixelRatio(scale);
            }
            QMetaObject::invokeMethod(parent, [done, i] { done(i, i.isNull() ? QString("The picture did not arrive.") : QString()); });
        });
        QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
        t->start();
    });
}

/// Covers one screen with its own picture under a white veil, and lets the user cut out a part.
class Cover : public QWidget
{
    Q_OBJECT
public:
    Cover(const QImage &all, const QRect &area, QScreen *s, Mode mode) : m_mode(mode)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setScreen(s);
        const qreal k = all.devicePixelRatio();
        const QRect r = s->geometry().translated(-area.topLeft());
        m_img = all.copy(QRect(r.topLeft() * k, r.size() * k));
        m_img.setDevicePixelRatio(k);
        setCursor(Qt::CrossCursor);
        setWindowFlags(Qt::FramelessWindowHint);
        resize(s->size());
        create();
        if (auto l = LayerShellQt::Window::get(windowHandle())) {
            l->setLayer(LayerShellQt::Window::LayerOverlay);
            l->setAnchors({LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight});
            l->setExclusiveZone(-1);
            l->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
            l->setScope("on-screen-display"); // a kind of window that the window manager does not animate
            l->setScreen(s);
        }
        auto a = new QVariantAnimation(this);
        a->setDuration(160);
        a->setStartValue(0.), a->setEndValue(1.);
        connect(a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_veil = v.toReal(); update(); });
        a->start();
    }
Q_SIGNALS:
    void taken(const QImage &i);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawImage(0, 0, m_img);
        const QColor veil(255, 255, 255, int(118 * m_veil));
        if (m_path.isEmpty()) {
            p.fillRect(rect(), veil);
            return;
        }
        QPainterPath cut;
        m_mode == FreeForm ? cut.addPath(m_path) : cut.addRect(QRectF(m_from, m_to).normalized());
        if (m_mode == FreeForm)
            cut.closeSubpath();
        QPainterPath all;
        all.addRect(rect());
        p.fillPath(all.subtracted(cut), veil);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(App::config().readEntry("InkColor", QColor(0xff3030)), 2));
        p.setBrush(Qt::NoBrush);
        m_mode == FreeForm ? p.drawPath(m_path) : p.drawRect(QRectF(m_from, m_to).normalized());
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) {
            Q_EMIT cancelled();
            return;
        }
        m_from = m_to = e->position();
        m_path = QPainterPath(m_from);
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton) || m_path.elementCount() == 0)
            return;
        m_to = e->position();
        m_path.lineTo(m_to);
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_path.elementCount() < 2)
            return;
        const qreal k = m_img.devicePixelRatio();
        const QRectF r = (m_mode == FreeForm ? m_path.boundingRect() : QRectF(m_from, m_to).normalized()) & QRectF(rect());
        if (r.width() < 3 || r.height() < 3) {
            m_path = {};
            return update();
        }
        const QRect px(qRound(r.x() * k), qRound(r.y() * k), qRound(r.width() * k), qRound(r.height() * k));
        QImage o = m_img.copy(px);
        o.setDevicePixelRatio(1);
        if (m_mode == FreeForm) {
            QImage n(o.size(), QImage::Format_ARGB32_Premultiplied);
            n.fill(Qt::transparent);
            QPainter p(&n);
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath cut = QTransform().scale(k, k).translate(-r.x(), -r.y()).map(m_path);
            cut.closeSubpath();
            p.setClipPath(cut);
            p.drawImage(0, 0, o);
            o = n;
        }
        o.setDevicePixelRatio(k);
        Q_EMIT taken(o);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape)
            Q_EMIT cancelled();
    }

private:
    QImage m_img;
    Mode m_mode;
    QPainterPath m_path;
    QPointF m_from, m_to;
    qreal m_veil = 0;
};

/// The finished picture. Pen and highlighter write on it.
class Sheet : public QWidget
{
    Q_OBJECT
public:
    enum Tool { Pen, Highlighter, Eraser };
    Tool tool = Pen;
    QColor penColor{0xe02020};
    int penWidth = 3;
    void setImage(const QImage &i)
    {
        m_img = i;
        m_lines.clear();
        setFixedSize((QSizeF(i.size()) / i.devicePixelRatio()).toSize() + QSize(2, 2));
        update();
    }
    bool isEmpty() const { return m_img.isNull(); }
    bool written() const { return !m_lines.isEmpty(); }
    QImage image(bool white = false) const
    {
        QImage o = m_img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (white || !m_img.hasAlphaChannel()) {
            QImage w(o.size(), QImage::Format_RGB32);
            w.setDevicePixelRatio(o.devicePixelRatio());
            w.fill(Qt::white);
            QPainter(&w).drawImage(0, 0, o);
            o = w;
        }
        QPainter p(&o);
        lines(&p);
        p.end();
        o.setDevicePixelRatio(1);
        return o;
    }
Q_SIGNALS:
    void changed();

protected:
    struct Line {
        QPainterPath path;
        QColor color;
        qreal width;
        bool mark;
    };
    void lines(QPainter *p) const
    {
        p->setRenderHint(QPainter::Antialiasing);
        for (const Line &l : m_lines) {
            p->setCompositionMode(l.mark ? QPainter::CompositionMode_Multiply : QPainter::CompositionMode_SourceOver);
            p->setPen(QPen(l.color, l.width, Qt::SolidLine, l.mark ? Qt::FlatCap : Qt::RoundCap, Qt::RoundJoin));
            p->drawPath(l.path);
        }
        p->setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);
        p.drawImage(1, 1, m_img);
        p.save();
        p.translate(1, 1);
        lines(&p);
        p.restore();
        p.setPen(QColor(0xb0b8c4));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const QPointF q = e->position() - QPointF(1, 1);
        if (e->button() != Qt::LeftButton)
            return e->ignore();
        if (tool == Eraser)
            return erase(q);
        m_lines << Line{QPainterPath(q), tool == Pen ? penColor : QColor(0xffff00), tool == Pen ? qreal(penWidth) : 14., tool == Highlighter};
        m_lines.last().path.lineTo(q + QPointF(.1, 0));
        m_last = q;
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!(e->buttons() & Qt::LeftButton))
            return;
        const QPointF q = e->position() - QPointF(1, 1);
        if (tool == Eraser)
            return erase(q);
        if (m_lines.isEmpty())
            return;
        // a curve through the middle of each step: the points of the mouse are its corners
        m_lines.last().path.quadTo(m_last, (m_last + q) / 2);
        m_last = q;
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && tool != Eraser && !m_lines.isEmpty())
            m_lines.last().path.lineTo(m_last);
        update();
        Q_EMIT changed();
    }
    void erase(const QPointF &q)
    {
        for (int i = m_lines.size() - 1; i >= 0; i--) {
            QPainterPathStroker s;
            s.setWidth(m_lines[i].width + 8);
            if (s.createStroke(m_lines[i].path).contains(q)) {
                m_lines.removeAt(i);
                update();
                return;
            }
        }
    }

private:
    QImage m_img;
    QList<Line> m_lines;
    QPointF m_last;
};

class Tool : public Window
{
    Q_OBJECT
public:
    Tool()
    {
        setWindowTitle("Snipping Tool");
        mode = Mode(qBound(0, App::config().readEntry("Mode", int(Rectangular)), 3));
        auto box = new QWidget(this);
        auto v = new QVBoxLayout(box);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        bar = new CommandBar(this);
        auto nm = new QMenu(this);
        auto g = new QActionGroup(nm);
        const char *n[] = {"&Free-form Snip", "&Rectangular Snip", "&Window Snip", "Full-&screen Snip"};
        const char *ic[] = {"edit-select-lasso", "select-rectangular", "window", "computer"};
        for (int i = 0; i < 4; i++) {
            auto a = nm->addAction(icon(ic[i], "select-rectangular"), n[i]);
            a->setCheckable(true), a->setChecked(i == mode);
            g->addAction(a);
            connect(a, &QAction::triggered, this, [this, i] { mode = Mode(i); App::config().writeEntry("Mode", i); start(); });
        }
        make = act("New", "org.lin09.snippingtool", QKeySequence::New, [this] { start(); });
        auto b = bar->add(make);
        b->setMenu(nm);
        b->setPopupMode(QToolButton::MenuButtonPopup);
        cancel = act("Cancel", "dialog-cancel", QKeySequence(Qt::Key_Escape), [this] { stop(); });
        small << bar->add(cancel);
        small << bar->add(act("Options", "configure", {}, [this] { options(); }));
        saveAction = act("Save Snip", "document-save", QKeySequence::Save, [this] { save(); });
        large << bar->add(saveAction, false);
        large << bar->add(act("Copy", "edit-copy", QKeySequence::Copy, [this] { toClipboard(); }), false);
        large << bar->add(act("Print", "document-print", QKeySequence::Print, [this] { print(); }), false);
        large << bar->add(act("Send Snip", "mail-send", {}, [this] { send(); }), false);
        if (hasProgram("lin09-paint"))
            large << bar->add(act("Edit in Paint", "org.lin09.paint", {}, [this] { paint(); }), false);
        auto pens = new QMenu(this);
        for (const auto &x : QList<QPair<QString, QRgb>>{{"Red Pen", 0xe02020}, {"Blue Pen", 0x2050d0}, {"Black Pen", 0x101010}, {"Green Pen", 0x209030}})
            connect(pens->addAction(dot(QColor::fromRgb(x.second)), x.first), &QAction::triggered, this, [this, x] { sheet->penColor = QColor::fromRgb(x.second); choose(Sheet::Pen); });
        connect(pens->addAction("Custom Pen..."), &QAction::triggered, this, [this] { const QColor k = QColorDialog::getColor(sheet->penColor, this); if (k.isValid()) sheet->penColor = k, choose(Sheet::Pen); });
        pens->addSeparator();
        for (int w : {2, 3, 5, 8})
            connect(pens->addAction(w == 2 ? "Fine Point" : w == 3 ? "Medium Point" : w == 5 ? "Broad Point" : "Marker"), &QAction::triggered, this, [this, w] { sheet->penWidth = w; choose(Sheet::Pen); });
        const QList<QPair<QString, QString>> tl = {{"Pen", "draw-freehand"}, {"Highlighter", "draw-highlight"}, {"Eraser", "draw-eraser"}};
        for (int i = 0; i < 3; i++) {
            auto a = act(tl[i].first, tl[i].second, {}, [this, i] { choose(Sheet::Tool(i)); });
            a->setCheckable(true);
            tools << a;
            auto q = bar->add(a, false);
            if (i == 0)
                q->setMenu(pens), q->setPopupMode(QToolButton::MenuButtonPopup);
            large << q;
        }
        bar->addStretch();
        bar->addHelp("snippingtool");
        v->addWidget(bar);
        hint = label("Select a snip type from the menu\nor click the New button.", 1, QColor(), false);
        hint->setContentsMargins(12, 8, 12, 12);
        hint->setAlignment(Qt::AlignCenter);
        v->addWidget(hint);
        area = new QScrollArea;
        area->setAlignment(Qt::AlignCenter);
        area->setFrameShape(QFrame::NoFrame);
        sheet = new Sheet;
        sheet->setCursor(Qt::CrossCursor);
        area->setWidget(sheet);
        area->hide();
        v->addWidget(area, 1);
        setCentralWidget(box);
        connect(sheet, &Sheet::changed, this, [this] { dirty = true; });
        choose(Sheet::Pen);
        look(false);
    }
    void start() { m_key = false, start(mode, false); }
    /// From the keyboard: Print Screen and the others. The window comes only with the picture.
    void startOnce(Mode m, bool active) { m_key = true, start(m, active); }

private:
    void start(Mode mode, bool active)
    {
        if (!maybeSave())
            return;
        stop();
        hide();
        // the window needs a moment to leave the screen
        QTimer::singleShot(m_key ? 0 : 260, this, [this, mode, active] {
            const auto fail = [this](const QString &why) {
                giveUp();
                if (!why.isEmpty())
                    error(this, "Snipping Tool", "The picture of the screen could not be taken.", why);
            };
            if (active)
                return capture(this, "CaptureActiveWindow", {}, [this, fail](const QImage &i, const QString &why) { i.isNull() ? fail(why) : done(i); });
            if (mode == WindowSnip)
                return capture(this, "CaptureInteractive", {0u}, [this, fail](const QImage &i, const QString &why) { i.isNull() ? fail(why) : done(i); });
            capture(this, "CaptureWorkspace", {}, [this, mode, fail](const QImage &i, const QString &why) {
                if (i.isNull())
                    return fail(why);
                if (mode == FullScreen)
                    return done(i);
                QRect all;
                for (QScreen *s : QGuiApplication::screens())
                    all |= s->geometry();
                for (QScreen *s : QGuiApplication::screens()) {
                    auto c = new Cover(i, all, s, mode);
                    covers << c;
                    connect(c, &Cover::taken, this, [this](const QImage &k) { closeCovers(); done(k); });
                    connect(c, &Cover::cancelled, this, [this] { closeCovers(), giveUp(); });
                    c->show();
                }
            });
        });
    }
    /// Nothing was taken
    void giveUp()
    {
        if (m_key && !dirty)
            return close(), void();
        show();
    }

public:
    bool open(const QString &f)
    {
        QImage i(f);
        if (i.isNull())
            return false;
        done(i, false);
        return true;
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (!maybeSave())
            return e->ignore();
        Window::closeEvent(e);
    }

private:
    static QIcon dot(const QColor &k)
    {
        QPixmap p(16, 16);
        p.fill(Qt::transparent);
        QPainter q(&p);
        q.setRenderHint(QPainter::Antialiasing);
        q.setPen(Qt::NoPen);
        q.setBrush(k);
        q.drawEllipse(3, 3, 10, 10);
        return p;
    }
    QAction *act(const QString &t, const QString &ic, const QKeySequence &key, std::function<void()> f)
    {
        auto a = new QAction(icon(ic), t, this);
        a->setShortcut(key);
        a->setToolTip(key.isEmpty() ? t : t + " (" + key.toString(QKeySequence::NativeText) + ")");
        connect(a, &QAction::triggered, this, f);
        addAction(a);
        return a;
    }
    void look(bool picture)
    {
        for (QWidget *w : large) w->setVisible(picture);
        for (QWidget *w : small) w->setVisible(!picture);
        hint->setVisible(!picture && App::config().readEntry("Hint", true));
        area->setVisible(picture);
        cancel->setEnabled(!covers.isEmpty());
        if (picture) {
            const QSize max = screen()->availableSize() * .85, want = sheet->size() + QSize(60, 90);
            setMinimumSize(430, 200), setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            resize(want.expandedTo({460, 260}).boundedTo(max));
        } else {
            setMinimumSize(0, 0);
            QTimer::singleShot(0, this, [this] { adjustSize(); setFixedSize(sizeHint().expandedTo({350, 0})); });
        }
    }
    void choose(Sheet::Tool t)
    {
        sheet->tool = t;
        for (int i = 0; i < 3; i++)
            tools[i]->setChecked(i == t);
    }
    void closeCovers()
    {
        for (const auto &c : covers)
            if (c) c->close();
        covers.clear();
    }
    void stop()
    {
        closeCovers();
        show();
    }
    void done(const QImage &i, bool fresh = true)
    {
        sheet->setImage(i);
        dirty = fresh;
        look(true);
        show();
        activateWindow();
        if (fresh && App::config().readEntry("Copy", true))
            QTimer::singleShot(150, this, [this] { toClipboard(); });
    }
    void toClipboard() { QApplication::clipboard()->setImage(sheet->image()); }
    bool save()
    {
        if (sheet->isEmpty())
            return false;
        const QString dir = App::config().readEntry("Folder", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        QFileDialog d(this, "Save As", dir, "Portable Network Graphic file (PNG) (*.png);;JPEG file (*.jpg *.jpeg);;WebP file (*.webp);;PDF document (*.pdf)");
        d.setAcceptMode(QFileDialog::AcceptSave);
        d.setDefaultSuffix("png");
        d.selectFile("Capture " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".png");
        if (!d.exec() || d.selectedFiles().isEmpty())
            return false;
        const QString f = d.selectedFiles().constFirst(), s = QFileInfo(f).suffix().toLower();
        bool ok;
        if (s == "pdf") {
            QPrinter p(QPrinter::HighResolution);
            p.setOutputFormat(QPrinter::PdfFormat);
            p.setOutputFileName(f);
            ok = paintOn(&p);
        } else
            ok = sheet->image(s.startsWith("jp")).save(f, nullptr, s.startsWith("jp") || s == "webp" ? 92 : -1);
        if (!ok) {
            error(this, "Snipping Tool", "The snip could not be saved.", f);
            return false;
        }
        dirty = false;
        App::config().writeEntry("Folder", QFileInfo(f).path());
        return true;
    }
    bool paintOn(QPrinter *p)
    {
        const QImage i = sheet->image(true);
        p->setPageOrientation(i.width() > i.height() ? QPageLayout::Landscape : QPageLayout::Portrait);
        QPainter q(p);
        if (!q.isActive())
            return false;
        const QRect page = p->pageLayout().paintRectPixels(p->resolution());
        QSizeF s = QSizeF(i.size()) * (p->resolution() / 96. / sheetScale());
        if (s.width() > page.width() || s.height() > page.height())
            s.scale(page.size(), Qt::KeepAspectRatio);
        q.drawImage(QRectF(QPointF(0, 0), s), i);
        return true;
    }
    qreal sheetScale() const { return qMax(1., qreal(sheet->image().width()) / qMax(1, sheet->width() - 2)); }
    void print()
    {
        QPrinter p(QPrinter::HighResolution);
        p.setDocName("Capture");
        QPrintDialog d(&p, this);
        d.setProperty("document", "Capture");
        if (d.exec())
            paintOn(&p);
    }
    QString temporary()
    {
        const QString f = QDir::tempPath() + "/Capture-" + QString::number(QDateTime::currentSecsSinceEpoch()) + ".png";
        return sheet->image().save(f) ? f : QString();
    }
    void send()
    {
        if (const auto f = temporary(); !f.isEmpty())
            sendMail(this, {f}, "Capture");
    }
    void paint()
    {
        const QString f = temporary();
        if (!f.isEmpty())
            run("lin09-paint", {f});
    }
    bool maybeSave()
    {
        if (!dirty || !App::config().readEntry("Ask", !m_key)) // a picture made with a key is in the clipboard, too
            return true;
        const Save r = askSave(this, "Capture");
        return r == Save::Discard || (r == Save::Save && save());
    }
    void options()
    {
        Dialog d(this, "Snipping Tool Options");
        d.body()->addWidget(new Heading("Application"));
        const struct { const char *text, *key; bool on; } o[] = {{"Hide instruction text", "Hint", true}, {"Always copy snips to the Clipboard", "Copy", true}, {"Prompt to save snips before exiting", "Ask", true}};
        QList<QCheckBox *> boxes;
        for (int i = 0; i < 3; i++) {
            auto k = new QCheckBox(o[i].text);
            const bool v = App::config().readEntry(o[i].key, o[i].on);
            k->setChecked(i == 0 ? !v : v);
            d.body()->addWidget(k);
            boxes << k;
        }
        d.body()->addWidget(new Heading("Selection"));
        auto row = new QHBoxLayout;
        row->addWidget(new QLabel("Ink Color:"));
        auto k = new QComboBox;
        const QList<QPair<QString, QRgb>> cs = {{"Red", 0xff3030}, {"Blue", 0x2060e0}, {"Black", 0x101010}, {"Green", 0x20a040}, {"Orange", 0xff8a10}};
        for (const auto &x : cs)
            k->addItem(dot(QColor::fromRgb(x.second)), x.first, QColor::fromRgb(x.second));
        k->setCurrentIndex(qMax(0, k->findData(App::config().readEntry("InkColor", QColor(0xff3030)))));
        row->addWidget(k), row->addStretch();
        d.body()->addLayout(row);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        for (int i = 0; i < 3; i++)
            App::config().writeEntry(o[i].key, i == 0 ? !boxes[i]->isChecked() : boxes[i]->isChecked());
        App::config().writeEntry("InkColor", k->currentData().value<QColor>());
        look(false);
    }

    Mode mode;
    CommandBar *bar;
    QAction *make, *cancel, *saveAction;
    QList<QWidget *> small, large;
    QList<QAction *> tools;
    QLabel *hint;
    QScrollArea *area;
    Sheet *sheet;
    QList<QPointer<Cover>> covers;
    bool dirty = false, m_key = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"snippingtool", "Snipping Tool", "Takes pictures of the screen, of a window or of any part."});
    app.setQuitOnLastWindowClosed(false);
    auto w = new Tool;
    QObject::connect(w, &QObject::destroyed, &app, &QCoreApplication::quit);
    const QStringList a = app.arguments();
    const QStringList files = app.files(a.mid(1));
    if (!files.isEmpty() && w->open(files.first()))
        return app.exec();
    for (const auto &[name, mode, active] : {std::tuple("--screen", FullScreen, false), std::tuple("--window", WindowSnip, true), std::tuple("--rectangle", Rectangular, false), std::tuple("--freeform", FreeForm, false)})
        if (a.contains(name)) {
            w->startOnce(mode, active);
            return app.exec();
        }
    w->show();
    if (a.contains("--now"))
        QTimer::singleShot(200, w, [w] { w->start(); });
    return app.exec();
}
#include "main.moc"
