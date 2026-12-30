// SPDX-License-Identifier: GPL-2.0-or-later
// Photo Viewer: one picture after another, in the manner of Windows Photo Viewer
#include "again.h"
#include "canvas.h"
#include "codecs.h"
#include "dialogs.h"
#include "look.h"
#include "slides.h"
#include "system.h"
#include "window.h"
#include <KApplicationTrader>
#include <KIO/ApplicationLauncherJob>
#include <KIO/CopyJob>
#include <KIO/DeleteJob>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenFileManagerWindowJob>
#include <QClipboard>
#include <QCollator>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QImageReader>
#include <QLabel>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPainter>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <cmath>

using namespace Lin09;
using Look::c;

static QStringList picturesIn(const QString &dir)
{
    static const auto endings = [] {
        QSet<QString> s;
        for (const auto &f : QImageReader::supportedImageFormats())
            s << QString::fromLatin1(f).toLower();
        for (const auto *no : {"pdf", "svgz", "ani", "cur"})
            s.remove(no);
        return s << "svg" << "jpg" << "heic" << "heif"; // the last two are only supported with more codecs, and the viewer offers these
    }();
    QStringList l;
    for (const auto &i : QDir(dir).entryInfoList(QDir::Files | QDir::Readable))
        if (endings.contains(i.suffix().toLower()))
            l << i.filePath();
    QCollator order;
    order.setNumericMode(true);
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(l.begin(), l.end(), [&](const QString &a, const QString &b) { return order.compare(QFileInfo(a).fileName(), QFileInfo(b).fileName()) < 0; });
    return l;
}

/// Prints a picture as large as the sheet allows, turned when that makes it larger
static bool printPicture(QWidget *parent, const QImage &image, const QString &name)
{
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(name);
    if (image.width() > image.height())
        printer.setPageOrientation(QPageLayout::Landscape);
    QPrintDialog d(&printer, parent);
    if (d.exec() != QDialog::Accepted)
        return false;
    QPainter p(&printer);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF page = printer.pageRect(QPrinter::DevicePixel);
    const auto s = QSizeF(image.size()).scaled(page.size(), Qt::KeepAspectRatio);
    p.drawImage(QRectF(QPointF((page.width() - s.width()) / 2, (page.height() - s.height()) / 2), s), image);
    return true;
}

/// The buttons below the picture
class Controls : public QWidget
{
public:
    Controls()
    {
        const auto sign = [this](Sign s, const QString &tip, int w = 30, bool white = false) {
            auto *b = new SignButton(s, tip, false, this, w);
            b->white = white;
            return b;
        };
        zoom = sign(Sign::Zoom, "Change the display size", 34);
        fit = sign(Sign::Actual, "Actual size (Ctrl+Alt+0)");
        back = sign(Sign::Previous, "Previous (Left arrow)", 40, true);
        next = sign(Sign::Next, "Next (Right arrow)", 40, true);
        show = new RoundButton(Sign::Slideshow, "Play slide show (F11)", 46, true, this);
        show->setFixedSize(46, 46);
        show->setFocusPolicy(Qt::NoFocus);
        left = sign(Sign::RotateLeft, "Rotate counterclockwise (Ctrl+,)");
        right = sign(Sign::RotateRight, "Rotate clockwise (Ctrl+.)");
        remove = sign(Sign::Delete, "Delete (Del)");
        int x = 16;
        for (auto *b : {(QAbstractButton *)zoom, (QAbstractButton *)fit, (QAbstractButton *)back, (QAbstractButton *)show, (QAbstractButton *)next, (QAbstractButton *)left, (QAbstractButton *)right, (QAbstractButton *)remove}) {
            if (b == back || b == left)
                m_lines << x + (b == back ? 7.5 : 8.5), x += b == back ? 16 : 18;
            if (b == remove)
                m_lines << x + 5.5, x += 11;
            b->move(x, b == show ? 1 : 11);
            x += b->width() - (b == back || b == show ? 2 : 0);
        }
        setFixedSize(x + 16, 48);
    }
    SignButton *zoom, *fit, *back, *next, *left, *right, *remove;
    RoundButton *show;

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        paintCapsule(&p, {1, 8, width() - 2., 32}, m_lines);
        paintPill(&p, QRectF(back->x() - 1, 11, next->geometry().right() - back->x() + 3, 26));
    }

private:
    QList<qreal> m_lines;
};

class Below : public QWidget
{
protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, c(0xf7fbff)), g.setColorAt(.45, c(0xe2ecf7)), g.setColorAt(.46, c(0xd3e1f1)), g.setColorAt(1, c(0xe4eef9));
        p.fillRect(rect(), g);
        p.fillRect(0, 0, width(), 1, c(0xa9bfd8));
    }
};

/// In the place of a picture that needs more codecs
class Offer : public QWidget
{
public:
    Offer()
    {
        setContextMenuPolicy(Qt::CustomContextMenu);
        auto *column = new QWidget;
        column->setMaximumWidth(460);
        auto *v = new QVBoxLayout(column);
        v->setSpacing(12);
        m_title = label({}, 1.22, blue());
        m_text = label({});
        m_bar = new QProgressBar;
        m_bar->setRange(0, 0);
        m_bar->setTextVisible(false);
        download = new QPushButton("Download");
        download->setMinimumWidth(100);
        v->addStretch(1);
        for (auto *l : {m_title, m_text})
            l->setAlignment(Qt::AlignCenter), v->addWidget(l);
        v->addWidget(m_bar);
        v->addWidget(download, 0, Qt::AlignHCenter);
        v->addStretch(1);
        auto *h = new QHBoxLayout(this);
        h->addStretch(1), h->addWidget(column, 100), h->addStretch(1);
        setWorks(false);
    }
    void setWorks(bool on)
    {
        m_title->setText(on ? "Downloading codecs..." : "More codecs are needed to show this picture");
        m_text->setText(on ? QStringLiteral("This might take a few minutes. Then Photo Viewer starts again and shows the picture.")
                           : "It is in the format HEIC, which iPhones use, and Lin09 has no codec for that yet. Do you want to download more codecs for pictures, videos and music?<br><br>" + Codecs::about());
        m_bar->setVisible(on), download->setVisible(!on);
    }
    QPushButton *download;

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter(this).fillRect(rect(), c(0xeef3fa));
    }

private:
    QLabel *m_title, *m_text;
    QProgressBar *m_bar;
};

class Viewer : public Window
{
public:
    /// @p again: the program has already begun anew to use more codecs
    explicit Viewer(bool again) : m_again(again)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAcceptDrops(true);
        auto *w = new QWidget;
        setCentralWidget(w);
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_bar = new CommandBar;
        v->addWidget(m_bar);
        m_pages = new QStackedWidget;
        m_pages->addWidget(m_canvas = new Canvas);
        m_pages->addWidget(m_offer = new Offer);
        v->addWidget(m_pages, 1);
        auto *below = new Below;
        auto *h = new QHBoxLayout(below);
        h->setContentsMargins(0, 3, 0, 5);
        m_controls = new Controls;
        h->addStretch(1), h->addWidget(m_controls), h->addStretch(1);
        v->addWidget(below);
        makeActions();
        connect(m_controls->zoom, &SignButton::tapped, this, [this] { zoomMenu(); });
        connect(m_controls->fit, &SignButton::tapped, this, [this] { m_canvas->isFit() ? m_canvas->actual() : m_canvas->fit(); });
        connect(m_controls->back, &SignButton::tapped, this, [this] { step(-1); });
        connect(m_controls->back, &SignButton::held, this, [this] { step(-1); });
        connect(m_controls->next, &SignButton::tapped, this, [this] { step(1); });
        connect(m_controls->next, &SignButton::held, this, [this] { step(1); });
        connect(m_controls->show, &QAbstractButton::clicked, this, [this] { slides(); });
        connect(m_controls->left, &SignButton::tapped, this, [this] { turn(-90); });
        connect(m_controls->right, &SignButton::tapped, this, [this] { turn(90); });
        connect(m_controls->remove, &SignButton::tapped, this, [this] { remove(false); });
        connect(m_canvas, &Canvas::zoomChanged, this, [this] {
            const bool f = m_canvas->isFit();
            m_controls->fit->setSign(f ? Sign::Actual : Sign::Fit);
            m_controls->fit->setToolTip(f ? "Actual size (Ctrl+Alt+0)" : "Fit to window (Ctrl+0)");
        });
        connect(m_canvas, &Canvas::swiped, this, [this](int by) { step(by); });
        connect(m_canvas, &Canvas::shown, this, [this] { refresh(), offerCodecs(); });
        for (auto *w : {static_cast<QWidget *>(m_canvas), static_cast<QWidget *>(m_offer)})
            connect(w, &QWidget::customContextMenuRequested, this, [this, w](const QPoint &p) { menu(w->mapToGlobal(p)); });
        connect(m_offer->download, &QPushButton::clicked, this, [this] { getCodecs(); });
        connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { m_later.start(); });
        m_later.setSingleShot(true), m_later.setInterval(400);
        connect(&m_later, &QTimer::timeout, this, [this] { look(); });
        setFrame(true, true);
        setStartSize({880, 660});
        refresh();
    }

    void open(const QString &path)
    {
        if (!saveTurn())
            return;
        const QFileInfo i(path);
        if (!m_watch.directories().isEmpty())
            m_watch.removePaths(m_watch.directories());
        m_dir = i.isDir() ? i.filePath() : i.path();
        m_watch.addPath(m_dir);
        m_list = picturesIn(m_dir);
        m_file = i.isDir() ? m_list.value(0) : i.absoluteFilePath();
        if (!m_file.isEmpty() && !m_list.contains(m_file))
            m_list.prepend(m_file); // a format whose name we don't know
        load();
    }
    void slides()
    {
        if (m_list.isEmpty() || !saveTurn())
            return;
        auto *s = new Slides(m_list, m_file, this);
        connect(s, &Slides::closed, this, [this](const QString &at) {
            m_file = at;
            load();
        });
    }
    void print()
    {
        if (!m_canvas->image().isNull())
            printPicture(this, m_canvas->image(), QFileInfo(m_file).fileName());
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (saveTurn())
            Window::closeEvent(e);
        else
            e->ignore();
    }
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (e->mimeData()->hasUrls() && e->mimeData()->urls().first().isLocalFile())
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override
    {
        open(e->mimeData()->urls().first().toLocalFile());
        e->acceptProposedAction();
    }

private:
    void makeActions()
    {
        using K = QKeySequence;
        const auto make = [this](const QString &text, const QList<K> &keys, const std::function<void()> &f, const QString &pic = {}) {
            auto *a = new QAction(text, this);
            a->setShortcuts(keys);
            if (!pic.isEmpty())
                a->setIcon(icon(pic));
            connect(a, &QAction::triggered, this, f);
            addAction(a);
            return a;
        };
        a_open = make("Open...", {K("Ctrl+O")}, [this] {
            const auto f = QFileDialog::getOpenFileName(this, "Open", m_dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) : m_dir, "Pictures (*.jpg *.jpeg *.png *.gif *.bmp *.webp *.avif *.heic *.heif *.jxl *.tif *.tiff *.svg *.ico);;All files (*)");
            if (!f.isEmpty())
                open(f);
        }, "document-open");
        a_delete = make("Delete", {K("Delete")}, [this] { remove(false); }, "edit-delete");
        a_forever = make("Delete permanently", {K("Shift+Delete")}, [this] { remove(true); });
        a_copyTo = make("Make a copy...", {K("Ctrl+Shift+S")}, [this] { copyTo(); });
        a_copy = make("Copy", {K("Ctrl+C")}, [this] {
            auto *m = new QMimeData;
            m->setUrls({QUrl::fromLocalFile(m_file)});
            m->setImageData(m_canvas->image());
            QApplication::clipboard()->setMimeData(m);
        }, "edit-copy");
        a_print = make("Print...", {K("Ctrl+P")}, [this] { print(); }, "document-print");
        a_mail = make("E-mail", {}, [this] { sendMail(this, {m_file}, QFileInfo(m_file).fileName()); });
        a_wallpaper = make("Set as desktop background", {}, [this] {
            if (saveTurn())
                runLater(this, "plasma-apply-wallpaperimage", {m_file}, [this](int code, const QString &out) {
                    if (code)
                        error(this, App::self()->info().name, "The background can't be changed", out.toHtmlEscaped());
                });
        }, "preferences-desktop-wallpaper");
        a_folder = make("Open file location", {K("Ctrl+Return")}, [this] { KIO::highlightInFileManager({QUrl::fromLocalFile(m_file)}); });
        a_properties = make("Properties", {K("Alt+Return")}, [this] { run("lin09-explorer", {"--do", "properties", m_file}); });
        a_exit = make("Exit", {K("Ctrl+W"), K("Ctrl+Q"), K("Esc")}, [this] { close(); });
        a_left = make("Rotate counterclockwise", {K("Ctrl+,")}, [this] { turn(-90); });
        a_right = make("Rotate clockwise", {K("Ctrl+.")}, [this] { turn(90); });
        a_slides = make("Slide show", {K("F11"), K("F5")}, [this] { slides(); });
        make({}, {K("Left"), K("PgUp"), K("Backspace")}, [this] { step(-1); });
        make({}, {K("Right"), K("PgDown"), K("Space")}, [this] { step(1); });
        make({}, {K("Home")}, [this] { to(m_list.value(0)); });
        make({}, {K("End")}, [this] { to(m_list.value(m_list.size() - 1)); });
        make({}, {K("Ctrl++"), K("Ctrl+="), K("+")}, [this] { m_canvas->zoomBy(1.25); });
        make({}, {K("Ctrl+-"), K("-")}, [this] { m_canvas->zoomBy(.8); });
        make({}, {K("Ctrl+0")}, [this] { m_canvas->fit(); });
        make({}, {K("Ctrl+Alt+0")}, [this] { m_canvas->actual(); });
        make({}, {K("F1")}, [] { help("photoviewer"); });
        auto *file = new QMenu(this);
        file->addAction(a_open);
        file->addSeparator();
        file->addActions({a_delete, a_copyTo, a_copy});
        file->addSeparator();
        file->addActions({a_wallpaper, a_folder, a_properties});
        file->addSeparator();
        file->addAction(a_exit);
        m_bar->addMenu("File", file);
        auto *print = new QMenu(this);
        print->addAction(a_print);
        m_bar->addMenu("Print", print);
        m_bar->add(a_mail);
        m_with = new QMenu(this);
        connect(m_with, &QMenu::aboutToShow, this, [this] { fillWith(m_with); });
        m_bar->addMenu("Open", m_with);
        m_bar->addStretch();
        m_bar->addHelp("photoviewer");
    }

    void fillWith(QMenu *m)
    {
        m->clear();
        const auto mime = QMimeDatabase().mimeTypeForFile(m_file).name();
        for (const auto &s : KApplicationTrader::queryByMimeType(mime))
            if (s->desktopEntryName() != "org.lin09.photoviewer")
                m->addAction(QIcon::fromTheme(s->icon()), s->name(), this, [this, s] {
                    if (!saveTurn())
                        return;
                    auto *j = new KIO::ApplicationLauncherJob(s, this);
                    j->setUrls({QUrl::fromLocalFile(m_file)});
                    j->start();
                });
        if (!m->isEmpty())
            m->addSeparator();
        m->addAction("Choose program...", this, [this] {
            auto *j = new KIO::ApplicationLauncherJob(this);
            j->setUrls({QUrl::fromLocalFile(m_file)});
            j->setUiDelegate(KIO::createDefaultJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled, this));
            j->start();
        });
    }

    void menu(const QPoint &where)
    {
        if (m_file.isEmpty())
            return;
        QMenu m;
        auto *with = m.addMenu("Open with");
        fillWith(with);
        m.addAction(a_wallpaper);
        m.addSeparator();
        m.addActions({a_right, a_left});
        m.addSeparator();
        m.addActions({a_copy, a_copyTo, a_delete});
        m.addSeparator();
        m.addActions({a_slides, a_folder, a_properties});
        m.exec(where);
    }

    /// The upright slider above the magnifying glass
    void zoomMenu()
    {
        auto *m = new QMenu(this);
        m->setAttribute(Qt::WA_DeleteOnClose);
        auto *a = new QWidgetAction(m);
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(8, 8, 8, 8);
        auto *s = new QSlider(Qt::Vertical);
        s->setFixedHeight(130);
        s->setRange(0, 1000);
        s->setPageStep(125);
        // equal steps feel equal
        const qreal low = std::log(m_canvas->smallest()), high = std::log(m_canvas->largest());
        const auto now = [=, this] { return int((std::log(m_canvas->zoom()) - low) / (high - low) * 1000); };
        s->setValue(now());
        v->addWidget(s, 0, Qt::AlignHCenter);
        connect(s, &QSlider::valueChanged, m_canvas, [=, this](int x) { m_canvas->setZoom(std::exp(low + (high - low) * x / 1000)); });
        a->setDefaultWidget(w);
        m->addAction(a);
        const auto at = m_controls->zoom->mapToGlobal(QPoint(m_controls->zoom->width() / 2, 0));
        const auto z = m->sizeHint();
        m->popup(at - QPoint(z.width() / 2, z.height() + 4));
    }

    // ---- the pictures of the folder

    void look()
    {
        const auto l = picturesIn(m_dir);
        const int i = m_list.indexOf(m_file);
        const bool gone = !QFileInfo::exists(m_file);
        if (l == m_list && !gone)
            return m_canvas->reloadIfChanged();
        m_list = l;
        if (!gone && !m_list.contains(m_file))
            m_list.prepend(m_file);
        if (gone) {
            m_turn = 0;
            m_file = m_list.value(qBound(0, i, qMax(0, int(m_list.size()) - 1)));
            load();
        } else
            refresh();
    }
    void load()
    {
        m_turn = 0;
        const int i = m_list.indexOf(m_file), n = m_list.size();
        // the neighbours are read ahead, so that the next one is there at once
        m_canvas->load(m_file, n > 1 ? QStringList{m_list[(i + 1) % n], m_list[(i + n - 1) % n]} : QStringList());
        refresh();
    }
    void to(const QString &file)
    {
        if (file.isEmpty() || file == m_file || !saveTurn())
            return;
        m_file = file;
        load();
    }
    void step(int by)
    {
        if (m_list.size() > 1)
            to(m_list[(m_list.indexOf(m_file) + by + m_list.size()) % m_list.size()]);
    }
    void refresh()
    {
        const bool any = !m_file.isEmpty(), good = any && !m_canvas->image().isNull();
        setWindowTitle(any ? QFileInfo(m_file).fileName() + " - " + App::self()->info().name : App::self()->info().name);
        setWindowFilePath(m_file);
        for (auto *a : {a_delete, a_forever, a_copyTo, a_folder, a_properties, a_mail})
            a->setEnabled(any);
        for (auto *a : {a_copy, a_print, a_wallpaper, a_left, a_right, a_slides})
            a->setEnabled(good);
        for (auto *b : {(QWidget *)m_controls->zoom, (QWidget *)m_controls->fit, (QWidget *)m_controls->left, (QWidget *)m_controls->right, (QWidget *)m_controls->show})
            b->setEnabled(good);
        m_controls->remove->setEnabled(any);
        m_controls->back->setEnabled(m_list.size() > 1), m_controls->next->setEnabled(m_list.size() > 1);
        m_canvas->empty = m_dir.isEmpty() ? "" : "There are no pictures in this folder.";
    }

    // ---- pictures that need more codecs

    void offerCodecs()
    {
        const bool needs = m_canvas->failed() && !m_again && Codecs::neededForPicture(m_file);
        if (needs && Codecs::there()) { // they came while this window was open
            startAgain({"--again", m_file});
            close();
            return;
        }
        m_pages->setCurrentIndex(needs);
    }
    void getCodecs()
    {
        m_offer->setWorks(true);
        Codecs::turn(this, true, [this](const QString &e) {
            m_offer->setWorks(false);
            if (!e.isEmpty() && e != cancelled)
                error(this, App::self()->info().name, "The codecs could not be downloaded", e.toHtmlEscaped());
            offerCodecs(); // or another picture is open now, and Photo Viewer starts again when it comes to the next one that needs them
        });
    }

    // ---- turning, copying, deleting

    void turn(int by)
    {
        if (m_canvas->image().isNull())
            return;
        m_canvas->turn(by);
        m_turn = (m_turn + by + 360) % 360;
    }
    /// A turned picture is saved when the next one comes, as Windows Photo Viewer does it
    bool saveTurn()
    {
        const int by = std::exchange(m_turn, 0);
        if (!by)
            return true;
        const auto why = turnFile(m_file, by);
        if (why.isEmpty()) {
            m_canvas->forget(m_file);
            return true;
        }
        return ask(this, App::self()->info().name, "The turned picture can't be saved", why, {"Continue without saving", "Cancel"}, 0, icon("dialog-warning")) == 0;
    }
    void copyTo()
    {
        if (!saveTurn())
            return;
        const QFileInfo i(m_file);
        const auto to = QFileDialog::getSaveFileName(this, "Make a Copy", i.path() + "/" + i.completeBaseName() + " - Copy." + i.suffix());
        if (to.isEmpty() || to == m_file)
            return;
        auto *j = KIO::copyAs(QUrl::fromLocalFile(m_file), QUrl::fromLocalFile(to), KIO::Overwrite | KIO::HideProgressInfo);
        connect(j, &KJob::result, this, [this](KJob *j) {
            if (j->error())
                QTimer::singleShot(0, this, [this, why = j->errorString()] { error(this, App::self()->info().name, "The copy was not made", why.toHtmlEscaped()); });
        });
    }
    void remove(bool final)
    {
        if (m_file.isEmpty())
            return;
        const auto name = QFileInfo(m_file).fileName().toHtmlEscaped();
        if (ask(this, "Delete File", final ? "Are you sure you want to permanently delete this file?" : "Are you sure you want to move this file to the Recycle Bin?", name, {"Yes", "No"}, 0, icon(final ? "dialog-warning" : "user-trash-full")) != 0)
            return;
        m_turn = 0;
        const QUrl u = QUrl::fromLocalFile(m_file);
        KJob *j = final ? static_cast<KJob *>(KIO::del(u, KIO::HideProgressInfo)) : static_cast<KJob *>(KIO::trash({u}, KIO::HideProgressInfo));
        connect(j, &KJob::result, this, [this](KJob *j) {
            if (j->error())
                QTimer::singleShot(0, this, [this, why = j->errorString()] { error(this, "Delete File", "The file was not deleted", why.toHtmlEscaped()); });
            look();
        });
    }

    CommandBar *m_bar;
    QStackedWidget *m_pages;
    Canvas *m_canvas;
    Offer *m_offer;
    Controls *m_controls;
    QMenu *m_with;
    QStringList m_list;
    QString m_file, m_dir;
    QFileSystemWatcher m_watch;
    QTimer m_later;
    int m_turn = 0;
    const bool m_again;
    QAction *a_open, *a_delete, *a_forever, *a_copyTo, *a_copy, *a_print, *a_mail, *a_wallpaper, *a_folder, *a_properties, *a_exit, *a_left, *a_right, *a_slides;
};

static int program(int &argc, char **argv)
{
    App app(argc, argv, {"photoviewer", "Photo Viewer", "Shows your pictures.", false});
    const auto args = app.arguments().mid(1);
    const auto files = app.files(args);
    if (args.contains("--print")) { // the file manager's "Print"
        for (const auto &f : files) {
            QImageReader r(f);
            r.setAutoTransform(true);
            const auto i = r.read();
            if (i.isNull())
                error(nullptr, app.info().name, "This picture can't be printed", r.errorString());
            else if (!printPicture(nullptr, i, QFileInfo(f).fileName()))
                break;
        }
        return 0;
    }
    const auto first = files.value(0, QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    if (args.contains("--slideshow")) {
        const QFileInfo i(first);
        const auto l = files.size() > 1 ? files : picturesIn(i.isDir() ? i.filePath() : i.path());
        if (l.isEmpty()) {
            message(nullptr, app.info().name, "There are no pictures in this folder");
            return 0;
        }
        auto *s = new Slides(l, i.isDir() ? l.first() : i.absoluteFilePath(), nullptr);
        QObject::connect(s, &Slides::closed, &app, &QApplication::quit);
        return app.exec();
    }
    auto *w = new Viewer(args.contains("--again"));
    w->open(first);
    w->show();
    return app.exec();
}

int main(int argc, char **argv) { return runProgram(argc, argv, program); }
