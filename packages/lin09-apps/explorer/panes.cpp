// SPDX-License-Identifier: GPL-2.0-or-later
#include "panes.h"
#include "look.h"
#include <KIO/FileSystemFreeSpaceJob>
#include <KIO/ListJob>
#include <KIO/PreviewJob>
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/SyntaxHighlighter>
#include <KSyntaxHighlighting/Theme>
#include <QAudioOutput>
#include <QCheckBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QImageReader>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QThreadPool>
#include <QVBoxLayout>
#include <QVideoWidget>
#include <Solid/Device>
#include <Solid/GenericInterface>
#include <cmath>

using namespace Lin09;

// ---------------------------------------------------------------- signs

static void photo(QPainter *p, const QRectF &r)
{
    p->setPen(QPen(QColor(0x6f8299), 1));
    p->setBrush(Qt::white);
    p->drawRect(r);
    const QRectF i = r.adjusted(1.2, 1.2, -1.2, -1.2);
    QLinearGradient g(i.topLeft(), i.bottomLeft());
    g.setColorAt(0, QColor(0x4aa3ec)), g.setColorAt(.6, QColor(0xbfe2fb)), g.setColorAt(.61, QColor(0x74b84a)), g.setColorAt(1, QColor(0x3f8f2d));
    p->fillRect(i, g);
}

static void lines(QPainter *p, const QRectF &r, int n)
{
    for (int k = 0; k < n; ++k)
        p->fillRect(QRectF(r.x(), r.y() + k * r.height() / n, r.width() * (k % 2 ? .75 : 1), 1), k ? QColor(0x9aa9bb) : QColor(0x4a5f7a));
}

QIcon viewSign(int which, qreal dpr)
{
    QPixmap m(QSize(16, 16) * dpr);
    m.setDevicePixelRatio(dpr);
    m.fill(Qt::transparent);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    switch (which) {
    case 0: photo(&p, {.5, 1.5, 15, 13}); break;
    case 1: photo(&p, {2.5, 3.5, 11, 9}); break;
    case 2: photo(&p, {.5, 4.5, 7, 6}); photo(&p, {8.5, 4.5, 7, 6}); break;
    case 3:
        for (int k = 0; k < 4; ++k) {
            photo(&p, {k % 2 * 8 + .5, k / 2 * 7 + 2.5, 4, 4});
            lines(&p, {k % 2 * 8 + 5.6, k / 2 * 7 + 4., 2.2, 2}, 1);
        }
        break;
    case 4:
        for (int k = 0; k < 6; ++k) {
            p.fillRect(QRectF(k / 3 * 8 + 1, k % 3 * 5 + 1.5, 2.5, 2.5), QColor(0x3f8fdc));
            p.fillRect(QRectF(k / 3 * 8 + 4.5, k % 3 * 5 + 2.2, 3, 1), QColor(0x4a5f7a));
        }
        break;
    case 5:
        p.fillRect(QRectF(0, 1, 16, 2.5), QColor(0xb9cfe8));
        for (int k = 0; k < 4; ++k) {
            p.fillRect(QRectF(1, k * 3 + 4.6, 2, 2), QColor(0x3f8fdc));
            p.fillRect(QRectF(4.4, k * 3 + 5.1, 5, 1), QColor(0x4a5f7a));
            p.fillRect(QRectF(10.6, k * 3 + 5.1, 4.4, 1), QColor(0x9aa9bb));
        }
        break;
    case 6:
        for (int k = 0; k < 2; ++k) {
            photo(&p, {.5, k * 7 + 1.5, 6, 5});
            lines(&p, {8, k * 7 + 2.3, 7, 4.8}, 3);
        }
        break;
    case 7:
        for (int k = 0; k < 2; ++k) {
            photo(&p, {.5, k * 7 + 1.5, 5, 5});
            lines(&p, {7, k * 7 + 2.3, 9, 3.4}, 2);
            p.fillRect(QRectF(0, k * 7 + 7.6, 16, .7), QColor(0xc5d3e3));
        }
        break;
    case 8:
        p.setPen(QPen(QColor(0x5a6f8a), 1));
        p.setBrush(QColor(0xffffff));
        p.drawRect(QRectF(.5, 2.5, 15, 11));
        QLinearGradient g(0, 3, 0, 13);
        g.setColorAt(0, QColor(0x9ccdf5)), g.setColorAt(1, QColor(0x4d95dc));
        p.fillRect(QRectF(10, 3, 5, 10), g);
        p.fillRect(QRectF(9.4, 3, .8, 10), QColor(0x5a6f8a));
        break;
    }
    return QIcon(m);
}

// ---------------------------------------------------------------- the slider

static constexpr int rowH = 28, padY = 8, trackX = 22;
static const char *viewNames[] = {"Extra Large Icons", "Large Icons", "Medium Icons", "Small Icons", "List", "Details", "Tiles", "Content"};

ViewPopup::ViewPopup(FileView::Mode m, int px, QWidget *parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setFixedSize(76 + fontMetrics().horizontalAdvance(viewNames[0]) + 24, 8 * rowH + 2 * padY);
    switch (m) {
    case FileView::Icons: m_pos = px >= 96 ? (256 - px) / 160. : px >= 48 ? 1 + (96 - px) / 48. : 2 + (48 - px) / 32.; break;
    case FileView::Small: m_pos = 3; break;
    case FileView::List: m_pos = 4; break;
    case FileView::Details: m_pos = 5; break;
    case FileView::Tiles: m_pos = 6; break;
    case FileView::Content: m_pos = 7; break;
    }
    m_row = qRound(m_pos);
}

void ViewPopup::showAt(const QPoint &p)
{
    move(p - QPoint(width(), 0));
    show();
    setFocus();
}

void ViewPopup::set(qreal pos, bool send)
{
    pos = qBound(0.0, pos, 7.0);
    if (pos > 2.5)
        pos = std::round(pos);
    else if (std::abs(pos - std::round(pos)) < .08)
        pos = std::round(pos);
    if (pos == m_pos)
        return;
    m_pos = pos;
    m_row = qRound(pos);
    update();
    if (!send)
        return;
    if (pos < 3)
        Q_EMIT picked(FileView::Icons, qRound(pos <= 1 ? 256 - 160 * pos : pos <= 2 ? 96 - 48 * (pos - 1) : 48 - 32 * (pos - 2)));
    else
        Q_EMIT picked(pos == 3 ? FileView::Small : pos == 4 ? FileView::List : pos == 5 ? FileView::Details : pos == 6 ? FileView::Tiles : FileView::Content, 0);
}

void ViewPopup::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
    p.setPen(Look::c(0x8c98a8));
    QLinearGradient g(r.topLeft(), r.topRight());
    g.setColorAt(0, Look::c(0xeaf1f9)), g.setColorAt(.24, Look::c(0xf4f8fc)), g.setColorAt(.25, Look::c(0xffffff)), g.setColorAt(1, Look::c(0xffffff));
    p.setBrush(g);
    p.drawRoundedRect(r, 2, 2);
    const auto y = [](qreal pos) { return padY + rowH / 2. + pos * rowH; };
    // the track with its steps
    p.setPen(QPen(Look::c(0x9fb2c8), 1));
    p.setBrush(Look::c(0xffffff));
    p.drawRoundedRect(QRectF(trackX - 2, y(0) - 4, 4, 7 * rowH + 8), 2, 2);
    p.setPen(QPen(Look::c(0xb9c8da), 1));
    for (int k = 0; k < 8; ++k)
        p.drawLine(QPointF(trackX + 9, std::floor(y(k)) + .5), QPointF(trackX + 13, std::floor(y(k)) + .5));
    for (int k = 0; k < 8; ++k) {
        const QRectF row(44, padY + k * rowH + 1, width() - 50, rowH - 2);
        if (k == m_row || k == m_hover)
            Look::row(&p, row, k == m_row, k == m_hover, true);
        viewSign(k, devicePixelRatio()).paint(&p, QRect(52, int(y(k)) - 8, 16, 16));
        p.setPen(Look::c(0x000000));
        p.drawText(row.adjusted(32, 0, 0, 0), Qt::AlignVCenter, viewNames[k]);
    }
    // the handle points to the right
    const qreal c = y(m_pos);
    QPainterPath h;
    h.moveTo(trackX - 9, c - 5.5), h.lineTo(trackX + 3, c - 5.5), h.lineTo(trackX + 9, c), h.lineTo(trackX + 3, c + 5.5), h.lineTo(trackX - 9, c + 5.5), h.closeSubpath();
    QLinearGradient f(0, c - 5, 0, c + 5);
    const auto l = m_drag ? Look::down() : m_hover < 0 && underMouse() ? Look::hot() : Look::normal();
    f.setColorAt(0, l.a), f.setColorAt(.49, l.b), f.setColorAt(.5, l.c), f.setColorAt(1, l.d);
    p.setPen(l.border);
    p.setBrush(f);
    p.drawPath(h);
}

void ViewPopup::mousePressEvent(QMouseEvent *e)
{
    if (!rect().contains(e->position().toPoint()))
        return QWidget::mousePressEvent(e);
    m_drag = e->position().x() < 42;
    if (m_drag)
        set((e->position().y() - padY - rowH / 2.) / rowH);
    update();
}

void ViewPopup::mouseMoveEvent(QMouseEvent *e)
{
    const auto p = e->position();
    if (m_drag)
        return set((p.y() - padY - rowH / 2.) / rowH);
    const int h = p.x() < 42 || p.x() > width() || p.y() < padY || p.y() >= height() - padY ? -1 : int(p.y() - padY) / rowH;
    if (h != m_hover) {
        m_hover = h;
        update();
    }
}

void ViewPopup::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_drag && m_hover >= 0 && rect().contains(e->position().toPoint())) {
        set(m_hover);
        close();
    }
    m_drag = false;
    update();
}

void ViewPopup::wheelEvent(QWheelEvent *e) { set(m_pos + (e->angleDelta().y() < 0 ? 1 : -1) * (m_pos < 2 || (m_pos == 2 && e->angleDelta().y() > 0) ? .25 : 1)); }

void ViewPopup::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)
        set(std::round(m_pos) + (e->key() == Qt::Key_Down ? 1 : -1));
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space)
        close();
    else
        QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- libraries

LibraryHeader::LibraryHeader(QWidget *parent) : QWidget(parent), m_link(new Link({}, this)), m_arrange(new QToolButton(this)), m_by(label("Arrange by:", 1, QColor(0x5a6b84), false))
{
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(14, 0, 14, 5);
    m_link->wrap = false;
    m_link->setFocusPolicy(Qt::NoFocus);
    auto *in = new QHBoxLayout;
    m_includes = label("Includes:", 1, QColor(0x45576f), false);
    in->addWidget(m_includes);
    in->addWidget(m_link);
    l->addLayout(in);
    l->setAlignment(in, Qt::AlignBottom);
    l->addStretch(1);
    auto *by = new QHBoxLayout;
    by->addWidget(m_by, 0, Qt::AlignVCenter);
    by->addWidget(m_arrange, 0, Qt::AlignVCenter);
    l->addLayout(by);
    l->setAlignment(by, Qt::AlignBottom);
    m_arrange->setAutoRaise(true);
    m_arrange->setPopupMode(QToolButton::InstantPopup);
    m_arrange->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_arrange->setFocusPolicy(Qt::NoFocus);
    auto *menu = new QMenu(m_arrange);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        if (fillMenu)
            fillMenu(menu);
    });
    m_arrange->setMenu(menu);
    connect(m_link, &QAbstractButton::clicked, this, &LibraryHeader::locations);
    setFixedHeight(big(1.5).pointSizeF() > 0 ? QFontMetrics(big(1.5)).height() + QFontMetrics(font()).height() + 20 : 60);
}

void LibraryHeader::show(const QString &title, int places, const QString &arranged)
{
    m_title = title;
    m_link->setText(places == 0 ? "Include a folder" : places == 1 ? "1 location" : QStringLiteral("%1 locations").arg(places));
    m_includes->setVisible(places > 0);
    m_arrange->setText(arranged);
    m_link->updateGeometry();
    update();
}

void LibraryHeader::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, Look::c(0xffffff)), g.setColorAt(1, Look::c(0xf3f7fc));
    p.fillRect(rect(), g);
    p.fillRect(0, height() - 1, width(), 1, Look::c(0xd9e3ef));
    p.setFont(big(1.5));
    p.setPen(blue());
    p.drawText(QRect(14, 7, width() - 28, QFontMetrics(p.font()).height()), Qt::AlignVCenter, m_title);
}

AgainBar::AgainBar(QWidget *parent) : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(16, 9, 16, 10);
    v->setSpacing(6);
    v->addWidget(label("Search again in:", 1, QColor(0x45576f), false));
    auto *h = new QHBoxLayout;
    h->setSpacing(22);
    const struct {
        const char *text, *icon;
        int what;
    } all[] = {{"Libraries", "folder-library", 0}, {"Computer", "computer", 1}, {"Internet", "applications-internet", 2}, {"File Contents", "text-x-generic", 3}};
    for (const auto &a : all) {
        auto *l = new Link(a.text, this, [this, w = a.what] { Q_EMIT again(w); });
        l->wrap = false;
        l->setIcon(icon(a.icon));
        l->setIconSize({16, 16});
        h->addWidget(l);
    }
    h->addStretch(1);
    v->addLayout(h);
}

void AgainBar::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Base));
    p.fillRect(QRect(12, 0, width() - 24, 1), Look::c(0xd5dfe5));
}

void renameLibrary(const QString &id, const QString &name, QWidget *window, std::function<void()> changed)
{
    if (Places::renameLibrary(id, name))
        changed();
    else
        error(window, "Rename Library", "The library can't be called \"" + name + "\".", name.contains('/') ? "A name can't contain the character \"/\"." : "There is already a library with this name.");
}

void deleteLibrary(const QString &id, QWidget *window, std::function<void()> changed)
{
    if (ask(window, "Delete Library", "Do you want to delete the library \"" + id.toHtmlEscaped() + "\"?", "The folders and files in it stay where they are.", {"Delete", "Cancel"}, 0, icon("folder-library")) != 0)
        return;
    Places::removeLibrary(id);
    changed();
}

void editLibrary(const QString &id, QWidget *window, std::function<void()> changed)
{
    auto lib = Places::library(id);
    if (lib.id.isEmpty())
        return;
    Dialog d(window, id + " Library Locations");
    d.setInstruction("Change how this library gathers its contents");
    d.body()->addWidget(label("When you include a folder in a library, the files appear in the library, but continue to be stored in their original locations."));
    auto *row = new QHBoxLayout;
    auto *list = new QListWidget;
    list->setIconSize({32, 32});
    list->setMinimumSize(330, 190);
    auto *side = new QVBoxLayout;
    auto *add = new QPushButton("Add..."), *remove = new QPushButton("Remove"), *first = new QPushButton("Set save location");
    for (auto *b : {add, remove, first})
        side->addWidget(b);
    side->addStretch(1);
    row->addWidget(list, 1);
    row->addLayout(side);
    d.body()->addWidget(label("Library locations", 1, blue()));
    d.body()->addLayout(row);
    const auto fill = [&](int at) {
        list->clear();
        for (int n = 0; n < lib.folders.size(); ++n) {
            const auto &u = lib.folders[n];
            auto *i = new QListWidgetItem(icon(Places::iconName(u), "folder"), Places::name(u) + (n == 0 ? "    (Default save location)" : "") + '\n' + Places::toText(u));
            list->addItem(i);
        }
        list->setCurrentRow(qBound(0, at, int(lib.folders.size()) - 1));
    };
    const auto enable = [&] {
        remove->setEnabled(list->currentRow() >= 0);
        first->setEnabled(list->currentRow() > 0);
    };
    QObject::connect(list, &QListWidget::currentRowChanged, &d, enable);
    QObject::connect(add, &QPushButton::clicked, &d, [&] {
        const auto u = QFileDialog::getExistingDirectoryUrl(&d, "Include Folder in " + id, Places::home());
        if (!u.isValid())
            return;
        for (const auto &f : lib.folders)
            if (Places::same(f, u))
                return;
        lib.folders << Places::clean(u);
        fill(lib.folders.size() - 1);
    });
    QObject::connect(remove, &QPushButton::clicked, &d, [&] {
        lib.folders.removeAt(list->currentRow());
        fill(list->currentRow());
        enable();
    });
    QObject::connect(first, &QPushButton::clicked, &d, [&] {
        lib.folders.move(list->currentRow(), 0);
        fill(0);
    });
    fill(0);
    enable();
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return;
    Places::save(lib);
    changed();
}

// ---------------------------------------------------------------- a drive

class Pie : public QWidget
{
public:
    explicit Pie(double used) : m_used(used) { setFixedSize(190, 104); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF top(10, 6, 170, 72);
        const int deep = 16;
        const double a = m_used * 360; // the used part starts at the right and goes down along the front
        const QColor used(0x3d7de0), usedDark(0x24539f), empty(0xd24ad0), emptyDark(0x8f2c92);
        const auto side = [&](double from, double span, const QColor &c) { // only the front half has a visible side
            const double s = qMax(180.0, from), e = qMin(360.0, from + span);
            if (e <= s)
                return;
            QPainterPath w;
            w.arcMoveTo(top, s);
            w.arcTo(top, s, e - s);
            w.lineTo(w.currentPosition() + QPointF(0, deep));
            w.arcTo(top.translated(0, deep), e, s - e);
            w.closeSubpath();
            QLinearGradient g(top.left(), 0, top.right(), 0);
            g.setColorAt(0, c.lighter(118)), g.setColorAt(.4, c.lighter(128)), g.setColorAt(1, c.darker(125));
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawPath(w);
        };
        side(360 - a, a, usedDark);
        side(0, 360 - a, emptyDark);
        const auto part = [&](double from, double span, const QColor &c) {
            QRadialGradient g(top.center() - QPointF(20, 20), 130);
            g.setColorAt(0, c.lighter(135)), g.setColorAt(1, c);
            p.setBrush(g);
            p.setPen(QPen(QColor(255, 255, 255, 120), 1));
            span >= 359.9 ? p.drawEllipse(top) : p.drawPie(top, qRound(from * 16), qRound(span * 16));
        };
        part(0, 360 - a, empty);
        part(360 - a, a, used);
    }

private:
    double m_used;
};

/// "Properties" of a drive: its picture and name, and lines below
class DriveSheet : public Dialog
{
public:
    DriveSheet(const Drive &drive, QWidget *window) : Dialog(window, drive.name + " Properties"), m_grid(new QGridLayout)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        m_grid->setHorizontalSpacing(14);
        m_grid->setVerticalSpacing(7);
        auto *pic = new QLabel;
        pic->setPixmap(icon(drive.icon, "drive-harddisk").pixmap(QSize(48, 48), window ? window->devicePixelRatio() : 1));
        m_grid->addWidget(pic, 0, 0);
        m_grid->addWidget(text(drive.name, 1.25), 0, 1, 1, 3);
        body()->addLayout(m_grid);
        rule();
    }
    void rule() { m_grid->addWidget(new Heading(""), m_row++, 0, 1, 4); }
    void line(const QString &name, const QString &value, const QString &more = {}, const QColor &color = {})
    {
        const bool colored = color.isValid();
        if (colored) {
            QPixmap m(11, 11);
            m.fill(color);
            auto *w = new QLabel;
            w->setPixmap(m);
            m_grid->addWidget(w, m_row, 0, Qt::AlignRight);
        }
        m_grid->addWidget(text(name), m_row, colored ? 1 : 0);
        m_grid->addWidget(text(value), m_row, 2, colored ? Qt::AlignRight : Qt::AlignLeft);
        if (!more.isEmpty())
            m_grid->addWidget(text(more), m_row, 3, Qt::AlignRight);
        ++m_row;
    }
    static QLabel *text(const QString &t, qreal size = 1) ///< names of drives can hold any signs
    {
        auto *l = label(t, size, {}, false);
        l->setTextFormat(Qt::PlainText);
        return l;
    }

private:
    QGridLayout *m_grid;
    int m_row = 1;
};

/// A phone or a camera. How much room there is in each of its storages comes a little later.
static void showDevice(const Drive &drive, QWidget *window)
{
    const Solid::Device device(drive.id);
    auto *d = new DriveSheet(drive, window);
    d->setMinimumWidth(360);
    d->line("Type:", drive.type);
    const auto *more = device.as<Solid::GenericInterface>();
    const QList<QPair<QString, QString>> facts{{"Manufacturer:", device.vendor()}, {"Model:", device.product()}, {"Serial number:", more ? more->property("ID_SERIAL_SHORT").toString() : QString()}};
    for (const auto &[name, value] : facts)
        if (!value.isEmpty())
            d->line(name, value);
    d->addButton("OK", true);
    d->show();
    auto *storages = KIO::listDir(drive.url, KIO::HideProgressInfo);
    QObject::connect(storages, &KIO::ListJob::entries, d, [d, url = drive.url](KIO::Job *, const KIO::UDSEntryList &l) {
        for (const auto &e : l) {
            const auto name = e.stringValue(KIO::UDSEntry::UDS_NAME);
            if (!e.isDir() || name.startsWith('.'))
                continue;
            QUrl u = url;
            u.setPath(u.path() + '/' + name);
            auto *space = KIO::fileSystemFreeSpace(u);
            QObject::connect(space, &KJob::result, d, [d, space, u] {
                if (space->error() || !space->size())
                    return;
                if (!d->property("storages").toBool())
                    d->rule();
                d->setProperty("storages", true);
                d->line(Places::name(u) + ':', QStringLiteral("%1 free of %2").arg(sizeText(space->availableSize()), sizeText(space->size())));
            });
        }
    });
}

static void showDrive(const Drive &drive, QWidget *window)
{
    const auto &space = drive.space;
    auto *d = new DriveSheet(drive, window);
    d->line("Type:", drive.type);
    d->line("File system:", space.fileSystem);
    d->line("Location:", drive.url.toLocalFile());
    d->line("Device:", space.device);
    d->rule();
    const auto bytes = [](qint64 b) { return QLocale().toString(b) + " bytes"; };
    const qint64 total = qMax(0ll, space.total), free = qMax(0ll, space.free), used = total - free;
    d->line("Used space:", bytes(used), sizeText(used), QColor(0x3d7de0));
    d->line("Free space:", bytes(free), sizeText(free), QColor(0xd24ad0));
    d->rule();
    d->line("Capacity:", bytes(total), sizeText(total));
    auto *mid = new QHBoxLayout;
    mid->addStretch(1);
    mid->addWidget(new Pie(total > 0 ? double(used) / total : 0));
    mid->addStretch(1);
    d->body()->addLayout(mid);
    auto *more = new QHBoxLayout;
    more->addWidget(DriveSheet::text(drive.name), 1, Qt::AlignCenter);
    if (Places::writable(drive.url)) {
        auto *cleanup = new QPushButton("Disk Cleanup");
        QObject::connect(cleanup, &QPushButton::clicked, d, [path = drive.url.toLocalFile()] { run("lin09-cleanup", {path}); });
        more->addWidget(cleanup);
    }
    d->body()->addLayout(more);
    d->addButton("OK", true);
    d->show();
}
void driveProperties(const Drive &drive, QWidget *window)
{
    if (drive.kind == Drive::Device)
        return showDevice(drive, window);
    Drives::self()->measure(drive, window, [window](const Drive &d) { showDrive(d, window); });
}

bool chooseColumns(QList<int> &columns, QWidget *window)
{
    Dialog d(window, "Choose Details");
    d.setInstruction("Select the details you want to display for the items in this folder");
    auto *row = new QHBoxLayout;
    auto *list = new QListWidget;
    list->setMinimumSize(280, 300);
    QList<int> all = columns;
    for (int c = 0; c < Columns; ++c)
        if (!all.contains(c) && c != Total && c != Free)
            all << c;
    for (int c : all) {
        auto *i = new QListWidgetItem(columnTitle(c) == "#" ? QStringLiteral("# (track number)") : columnTitle(c), list);
        i->setData(Qt::UserRole, c);
        i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | (c == Name ? Qt::NoItemFlags : Qt::ItemIsUserCheckable));
        i->setCheckState(columns.contains(c) ? Qt::Checked : Qt::Unchecked);
    }
    auto *side = new QVBoxLayout;
    auto *up = new QPushButton("Move Up"), *down = new QPushButton("Move Down");
    side->addWidget(up);
    side->addWidget(down);
    side->addStretch(1);
    row->addWidget(list, 1);
    row->addLayout(side);
    d.body()->addLayout(row);
    const auto move = [list](int by) {
        const int r = list->currentRow(), to = r + by;
        if (r < 1 || to < 1 || to >= list->count())
            return;
        list->insertItem(to, list->takeItem(r));
        list->setCurrentRow(to);
    };
    QObject::connect(up, &QPushButton::clicked, &d, [move] { move(-1); });
    QObject::connect(down, &QPushButton::clicked, &d, [move] { move(1); });
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return false;
    columns.clear();
    for (int n = 0; n < list->count(); ++n)
        if (list->item(n)->checkState() == Qt::Checked)
            columns << list->item(n)->data(Qt::UserRole).toInt();
    return true;
}

// ---------------------------------------------------------------- preview

/// A picture with a white edge and a soft shadow
class Picture : public QWidget
{
public:
    explicit Picture(QWidget *p) : QWidget(p) {}
    QPixmap pix;

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (pix.isNull())
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSizeF room(width() - 24, height() - 24);
        QSizeF s = pix.deviceIndependentSize();
        if (s.width() > room.width() || s.height() > room.height())
            s.scale(room, Qt::KeepAspectRatio);
        const QRectF r(std::round((width() - s.width()) / 2), std::round((height() - s.height()) / 2), std::round(s.width()), std::round(s.height()));
        if (!pix.hasAlphaChannel()) {
            for (int k = 0; k < 5; ++k)
                p.fillRect(r.adjusted(-k, -k + 1, k + 1, k + 2), QColor(0, 20, 50, 14));
            p.fillRect(r.adjusted(-4, -4, 4, 4), Qt::white);
            p.setPen(QColor(0xb7c3d0));
            p.drawRect(r.adjusted(-4.5, -4.5, 3.5, 3.5));
        }
        p.drawPixmap(r, pix, pix.rect());
    }
};

PreviewPane::PreviewPane(QWidget *parent) : QWidget(parent), m_stack(new QStackedWidget(this)), m_text(label("Select a file to preview.", 1, QColor(0x45576f))), m_picture(new Picture(this)), m_plain(new QPlainTextEdit(this))
{
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(1, 0, 0, 0);
    l->addWidget(m_stack);
    m_text->setAlignment(Qt::AlignCenter);
    m_plain->setReadOnly(true);
    m_plain->setFrameShape(QFrame::NoFrame);
    m_plain->setLineWrapMode(QPlainTextEdit::NoWrap);
    for (QWidget *w : {static_cast<QWidget *>(m_text), m_picture, static_cast<QWidget *>(m_plain)})
        m_stack->addWidget(w);
    m_later.setSingleShot(true);
    m_later.setInterval(120);
    connect(&m_later, &QTimer::timeout, this, &PreviewPane::load);
}

void PreviewPane::paintEvent(QPaintEvent *)
{
    Look::dark = isDark(this);
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, Look::c(0xf7fafd)), g.setColorAt(1, Look::c(0xeef4fb));
    p.fillRect(rect(), g);
    p.fillRect(0, 0, 1, height(), Look::c(0xcad7e6));
}

void PreviewPane::say(const QString &t)
{
    m_text->setText(t);
    m_stack->setCurrentWidget(m_text);
}

void PreviewPane::stop()
{
    if (m_player) {
        m_player->stop();
        m_player->setSource({});
    }
}

void PreviewPane::show(const Entry *e, int selected)
{
    if (!e || selected != 1 || !e->isFile() || e->item.isDir()) {
        m_url = QUrl();
        ++m_asked;
        stop();
        m_later.stop();
        say(!selected ? "Select a file to preview." : selected > 1 ? QStringLiteral("%1 items selected.").arg(selected) : "No preview available.");
        return;
    }
    if (e->url == m_url)
        return;
    m_url = e->url;
    m_item = e->item;
    stop();
    m_later.start();
}

void PreviewPane::picture(const QImage &i)
{
    m_image = i;
    auto *p = static_cast<Picture *>(m_picture);
    p->pix = QPixmap::fromImage(i);
    p->pix.setDevicePixelRatio(devicePixelRatio());
    p->update();
    m_stack->setCurrentWidget(m_picture);
}

void PreviewPane::load()
{
    const int id = ++m_asked;
    const auto mime = m_item.determineMimeType();
    const QString path = m_item.localPath();
    if (path.isEmpty() || m_item.isDesktopFile())
        return say("No preview available.");
    if (mime.name().startsWith("image/") && QImageReader::supportedMimeTypes().contains(mime.name().toUtf8())) {
        const QSize room = size() * devicePixelRatio();
        const QPointer<PreviewPane> self = this;
        QThreadPool::globalInstance()->start([=] {
            QImageReader r(path);
            r.setAutoTransform(true);
            const QSize s = r.size();
            const bool turned = r.transformation() & QImageIOHandler::TransformationRotate90;
            const QSize fit = turned ? room.transposed() : room;
            if (s.isValid() && (s.width() > fit.width() || s.height() > fit.height()))
                r.setScaledSize(s.scaled(fit, Qt::KeepAspectRatio));
            const QImage i = r.read();
            QMetaObject::invokeMethod(qApp, [=] {
                if (self && self->m_asked == id)
                    i.isNull() ? self->say("This picture can't be shown.") : self->picture(i);
            });
        });
        return;
    }
    if (mime.name().startsWith("audio/") || mime.name().startsWith("video/")) {
        if (!m_player) {
            m_player = new QMediaPlayer(this);
            m_player->setAudioOutput(new QAudioOutput(m_player));
            m_media = new QWidget(this);
            auto *v = new QVBoxLayout(m_media);
            v->setContentsMargins(12, 12, 12, 10);
            m_video = new QVideoWidget(m_media);
            m_video->setMinimumHeight(60);
            v->addWidget(m_video, 1);
            auto *h = new QHBoxLayout;
            auto *play = new RoundButton(Sign::Play, "Play", 40, true, m_media);
            auto *seek = new SeekBar(m_media);
            h->addWidget(play);
            h->addWidget(seek, 1);
            v->addLayout(h);
            connect(play, &QAbstractButton::clicked, this, [this] { m_player->isPlaying() ? m_player->pause() : m_player->play(); });
            connect(m_player, &QMediaPlayer::playbackStateChanged, play, [play](QMediaPlayer::PlaybackState s) { play->setSign(s == QMediaPlayer::PlayingState ? Sign::Pause : Sign::Play); });
            connect(m_player, &QMediaPlayer::durationChanged, seek, &SeekBar::setRange);
            connect(m_player, &QMediaPlayer::positionChanged, seek, &SeekBar::setValue);
            connect(seek, &SeekBar::moved, m_player, &QMediaPlayer::setPosition);
            m_stack->addWidget(m_media);
        }
        m_player->setVideoOutput(m_video);
        m_player->setSource(m_url);
        if (mime.name().startsWith("video/"))
            m_player->pause(); // shows the first picture
        m_stack->setCurrentWidget(m_media);
        return;
    }
    if (mime.inherits("text/plain") && m_item.size() < 20 * 1024 * 1024) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return say("No preview available.");
        const QByteArray data = f.read(200 * 1024);
        m_plain->setPlainText(QString::fromUtf8(data));
        QFont font("Consolas");
        font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        m_plain->setFont(font);
        namespace K = KSyntaxHighlighting;
        static K::Repository *repo = nullptr;
        if (mime.name() != "text/plain" && !repo)
            repo = new K::Repository;
        delete m_plain->findChild<K::SyntaxHighlighter *>();
        delete m_plain->document()->findChild<K::SyntaxHighlighter *>();
        if (repo) {
            const auto def = repo->definitionForFileName(path);
            if (def.isValid()) {
                auto *h = new K::SyntaxHighlighter(m_plain->document());
                h->setTheme(repo->defaultTheme(isDark(this) ? K::Repository::DarkTheme : K::Repository::LightTheme));
                h->setDefinition(def);
            }
        }
        m_stack->setCurrentWidget(m_plain);
        return;
    }
    static const QStringList plugins = KIO::PreviewJob::availablePlugins();
    auto *job = KIO::filePreview({m_item}, QSize(qMax(256, width() - 24), qMax(256, height() - 24)), &plugins);
    job->setDevicePixelRatio(devicePixelRatio());
    job->setIgnoreMaximumSize(true);
    connect(job, &KIO::PreviewJob::gotPreview, this, [this, id](const KFileItem &, const QPixmap &p) {
        if (m_asked == id)
            picture(p.toImage());
    });
    connect(job, &KIO::PreviewJob::failed, this, [this, id] {
        if (m_asked == id)
            say("No preview available.");
    });
}

void PreviewPane::resizeEvent(QResizeEvent *)
{
    if (m_url.isValid() && m_stack->currentWidget() == m_picture && !m_image.isNull() && (width() * devicePixelRatio() > m_image.width() + 40))
        m_later.start();
}
