// SPDX-License-Identifier: GPL-2.0-or-later
// Paint, with the ribbon of Windows 7
#include "canvas.h"
#include "dialogs.h"
#include "look.h"
#include "ribbon.h"
#include "system.h"
#include "window.h"
#include "fonts.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QImageReader>
#include <QImageWriter>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace Lin09;
using Look::c;

/// "Color 1" and "Color 2"
class ColorButton : public QAbstractButton
{
public:
    ColorButton(const QString &t, int size, QWidget *p = nullptr) : QAbstractButton(p), m_size(size), m_hover(new Hover(this))
    {
        setText(t);
        setCheckable(true);
        setFocusPolicy(Qt::NoFocus);
    }
    QColor color;
    QSize sizeHint() const override { return {48, 72}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        const qreal h = m_hover->value();
        if (isChecked() || h > 0) {
            p.setOpacity(isChecked() ? 1 : h);
            Look::paint(&p, rect(), isChecked() ? Look::plate(0xd09a3c, 0xffe7a8, 0xffd886, 0xffc862, 0xffe394) : Look::plate(0xf0c35a, 0xfffaea, 0xffeeb8, 0xffdf86, 0xffeeb4));
            p.setOpacity(1);
        }
        const QRect r((width() - m_size) / 2, 4 + (32 - m_size) / 2, m_size, m_size);
        p.setPen(QColor(0x808ea5));
        p.setBrush(Qt::white);
        p.drawRect(r.adjusted(0, 0, -1, -1));
        p.fillRect(r.adjusted(2, 2, -2, -2), color);
        p.setPen(c(0x1e395b));
        const QFontMetrics fm(font());
        p.drawText(QRect(0, 39, width(), fm.height()), Qt::AlignCenter, text().section(' ', 0, 0));
        p.drawText(QRect(0, 38 + fm.height(), width(), fm.height()), Qt::AlignCenter, text().section(' ', 1));
    }

private:
    int m_size;
    Hover *m_hover;
};

class Palette : public QWidget
{
    Q_OBJECT
public:
    Palette()
    {
        for (QRgb k : {0x000000, 0x7f7f7f, 0x880015, 0xed1c24, 0xff7f27, 0xfff200, 0x22b14c, 0x00a2e8, 0x3f48cc, 0xa349a4, 0xffffff, 0xc3c3c3, 0xb97a57, 0xffaec9, 0xffc90e, 0xefe4b0, 0xb5e61d, 0x99d9ea, 0x7092be, 0xc8bfe7})
            colors << QColor::fromRgb(k);
        setMouseTracking(true);
        setFixedSize(10 * 21 + 2, 3 * 21 + 4);
    }
    void addCustom(const QColor &k)
    {
        custom.removeAll(k);
        custom.prepend(k);
        while (custom.size() > 10)
            custom.removeLast();
        update();
    }
Q_SIGNALS:
    void picked(const QColor &k, bool second);
    void wanted(int i);

protected:
    QColor at(int i) const { return i < 0 ? QColor() : i < 20 ? colors[i] : custom.value(i - 20); }
    int index(const QPoint &p) const { const int x = (p.x() - 1) / 21, y = (p.y() - 2) / 21; return x >= 0 && x < 10 && y >= 0 && y < 3 ? y * 10 + x : -1; }
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        for (int i = 0; i < 30; i++) {
            const QRect r(1 + i % 10 * 21, 2 + i / 10 * 21, 19, 19);
            const QColor k = at(i);
            p.setPen(i == hover ? QColor(0xe0a030) : k.isValid() ? c(0x9aa8bd) : c(0xc3cfdf));
            p.setBrush(c(0xffffff, k.isValid() || i == hover ? 1 : .4));
            p.drawRect(r.adjusted(0, 0, -1, -1));
            if (k.isValid())
                p.fillRect(r.adjusted(2, 2, -2, -2), k);
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override { hover = index(e->position().toPoint()); update(); }
    void leaveEvent(QEvent *) override { hover = -1; update(); }
    void mousePressEvent(QMouseEvent *e) override
    {
        const QColor k = at(index(e->position().toPoint()));
        if (k.isValid())
            Q_EMIT picked(k, e->button() == Qt::RightButton);
    }
    QList<QColor> colors, custom;
    int hover = -1;
};

class Ruler : public QWidget
{
public:
    Ruler(bool vertical, Canvas *canvas, QScrollBar *bar, QWidget *parent) : QWidget(parent), m_vertical(vertical), m_canvas(canvas), m_bar(bar)
    {
        vertical ? setFixedWidth(20) : setFixedHeight(20);
        connect(bar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
        connect(canvas, &Canvas::zoomed, this, qOverload<>(&QWidget::update));
        connect(canvas, &Canvas::cursorAt, this, [this](const QPoint &p) { m_mark = m_vertical ? p.y() : p.x(); update(); });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.fillRect(rect(), c(0xe9f0f9));
        p.setPen(c(0x7b8ea8));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * .75);
        p.setFont(f);
        const qreal z = m_canvas->zoom(), start = 5 - m_bar->value();
        qreal step = 100;
        while (step * z < 50) step *= 2;
        while (step * z > 160) step /= 2;
        const int len = m_vertical ? height() : width(), max = m_vertical ? m_canvas->imageSize().height() : m_canvas->imageSize().width();
        for (int i = 0; i * step / 10 <= max; i++) {
            const qreal x = start + i * step / 10 * z;
            if (x < -60 || x > len)
                continue;
            const int l = i % 10 == 0 ? 20 : i % 5 == 0 ? 8 : 4;
            m_vertical ? p.drawLine(QPointF(20 - l, x), QPointF(20, x)) : p.drawLine(QPointF(x, 20 - l), QPointF(x, 20));
            if (i % 10 == 0) {
                const QString t = QString::number(int(i * step / 10));
                if (m_vertical) {
                    p.save();
                    p.translate(9, x + 3);
                    p.rotate(90);
                    p.drawText(QPointF(0, 6), t);
                    p.restore();
                } else
                    p.drawText(QPointF(x + 3, 10), t);
            }
        }
        if (m_mark >= 0) {
            p.setPen(QColor(0x2a7ad0));
            const qreal x = start + m_mark * z;
            m_vertical ? p.drawLine(QPointF(0, x), QPointF(20, x)) : p.drawLine(QPointF(x, 0), QPointF(x, 20));
        }
    }

private:
    bool m_vertical;
    Canvas *m_canvas;
    QScrollBar *m_bar;
    int m_mark = -1;
};

class Paint : public Window
{
    Q_OBJECT
public:
    Paint()
    {
        canvas = new Canvas;
        QImage img(App::config().readEntry("NewSize", QSize(960, 600)).expandedTo({1, 1}), QImage::Format_RGB32);
        img.fill(Qt::white);
        canvas->setImage(img);

        auto ribbon = new Ribbon(this);
        ribbon->setHelp("paint");
        setMenuWidget(ribbon);
        makeActions();
        makeFileMenu(ribbon->fileMenu());
        makeHome(ribbon->addPage("Home"));
        makeView(ribbon->addPage("View"));
        makeText(ribbon->addPage("Text"));
        ribbon->setPageShown(2, false);

        auto body = new QWidget(this);
        auto g = new QGridLayout(body);
        g->setContentsMargins(0, 0, 0, 0);
        g->setSpacing(0);
        area = new QScrollArea(body);
        area->setFrameShape(QFrame::NoFrame);
        area->setWidget(canvas);
        QPalette pal = area->palette();
        pal.setColor(QPalette::Window, isDark(this) ? QColor(0x2b3440) : QColor(0xc9d6e6));
        area->setPalette(pal);
        area->viewport()->installEventFilter(this);
        rulerX = new Ruler(false, canvas, area->horizontalScrollBar(), body), rulerY = new Ruler(true, canvas, area->verticalScrollBar(), body);
        g->addWidget(rulerX, 0, 1), g->addWidget(rulerY, 1, 0), g->addWidget(area, 1, 1);
        rulerX->hide(), rulerY->hide();
        setCentralWidget(body);
        makeStatus();

        connect(canvas, &Canvas::changed, this, &Paint::refresh);
        connect(canvas, &Canvas::modified, this, [this] { dirty = true; refresh(); });
        connect(canvas, &Canvas::picked, this, [this](const QColor &k, bool second) { setColor(k, second); });
        connect(canvas, &Canvas::toolDone, this, [this] { choose(lastTool); });
        connect(canvas, &Canvas::cursorAt, this, [this](const QPoint &p) { posLabel->setText(p.x() < 0 ? QString() : QString("%1, %2px").arg(p.x()).arg(p.y())); });
        connect(canvas, &Canvas::sizing, this, [this](const QSize &s) { selLabel->setText(s.isEmpty() ? QString() : QString("%1 × %2px").arg(s.width()).arg(s.height())); });
        connect(canvas, &Canvas::zoomed, this, [this](qreal z) {
            const QSignalBlocker b(zoomSlider);
            zoomSlider->setValue(qRound(std::log2(z) * 10));
            zoomLabel->setText(QString("%1%").arg(z * 100, 0, 'g', 4));
        });
        addQuick('s', saveAction), addQuick('u', undoAction), addQuick('r', redoAction);
        setAcceptDrops(true);
        setStartSize({1110, 720});
        choose(0);
        refresh();
        dirty = false;
        refresh();
    }

    bool load(const QString &f)
    {
        QImageReader r(f);
        r.setAutoTransform(true);
        const QImage i = r.read();
        if (i.isNull()) {
            error(this, "Paint", "Paint cannot read this file.", QFileInfo(f).fileName() + " is not a valid picture, or its format is not supported.\n" + r.errorString());
            return false;
        }
        canvas->setImage(i);
        path = f, dirty = false;
        KConfigGroup c = App::config();
        QStringList recent = c.readEntry("Recent", QStringList());
        recent.removeAll(f), recent.prepend(f);
        c.writeEntry("Recent", recent.mid(0, 9));
        refresh();
        return true;
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (!maybeSave())
            return e->ignore();
        App::config().writeEntry("NewSize", canvas->imageSize().boundedTo({2000, 2000}));
        Window::closeEvent(e);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { if (e->mimeData()->hasUrls() && maybeSave()) load(e->mimeData()->urls().constFirst().toLocalFile()); }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Wheel && area && o == area->viewport() && static_cast<QWheelEvent *>(e)->modifiers() & Qt::ControlModifier) {
            canvas->setZoom(canvas->zoom() * (static_cast<QWheelEvent *>(e)->angleDelta().y() > 0 ? 1.25 : .8));
            return true;
        }
        return Window::eventFilter(o, e);
    }

private:
    QAction *act(const QString &text, const QString &ic, const QKeySequence &key, std::function<void()> f)
    {
        auto a = new QAction(ic.isEmpty() ? QIcon() : icon(ic), text, this);
        a->setShortcut(key);
        if (!key.isEmpty())
            a->setToolTip(text + " (" + key.toString(QKeySequence::NativeText) + ")");
        connect(a, &QAction::triggered, this, [f] { f(); });
        addAction(a);
        return a;
    }
    void makeActions()
    {
        saveAction = act("Save", "document-save", QKeySequence::Save, [this] { save(); });
        undoAction = act("Undo", "edit-undo", QKeySequence::Undo, [this] { canvas->undo(); });
        redoAction = act("Redo", "edit-redo", QKeySequence::Redo, [this] { canvas->redo(); });
        cutAction = act("Cut", "edit-cut", QKeySequence::Cut, [this] { copy(); canvas->removeSelection(); });
        copyAction = act("Copy", "edit-copy", QKeySequence::Copy, [this] { copy(); });
        pasteAction = act("Paste", "edit-paste", QKeySequence::Paste, [this] {
            const QMimeData *m = QApplication::clipboard()->mimeData();
            QImage i = QApplication::clipboard()->image();
            if (i.isNull() && m && m->hasUrls())
                i = QImage(m->urls().constFirst().toLocalFile());
            if (i.isNull())
                return message(this, "Paint", "The information on the Clipboard can't be inserted into Paint.");
            canvas->paste(i);
            choose(7);
        });
    }
    /// Opens the program Scan. The page that it brings becomes the new picture.
    void scan()
    {
        if (scanner || !maybeSave())
            return;
        const auto dir = std::make_shared<QTemporaryDir>();
        const QString file = dir->filePath("scan.png");
        scanner = processOf(this);
        connect(scanner, &QProcess::finished, this, [this, dir, file] {
            scanner->deleteLater(), scanner = nullptr;
            const QImage i(file);
            if (i.isNull())
                return;
            canvas->setImage(i);
            path.clear(), dirty = true;
            refresh();
        });
        connect(scanner, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart)
                return;
            scanner->deleteLater(), scanner = nullptr;
            message(this, "Paint", "The program Scan is not installed.");
        });
        scanner->start("lin09-scan", {"--to", file});
    }
    void makeFileMenu(QMenu *m)
    {
        m->addAction(act("&New", "document-new", QKeySequence::New, [this] {
            if (!maybeSave())
                return;
            QImage i(App::config().readEntry("NewSize", QSize(960, 600)), QImage::Format_RGB32);
            i.fill(Qt::white);
            canvas->setImage(i);
            path.clear(), dirty = false;
            refresh();
        }));
        m->addAction(act("&Open", "document-open", QKeySequence::Open, [this] {
            if (!maybeSave())
                return;
            QStringList f;
            for (const QByteArray &b : QImageReader::supportedImageFormats())
                f << "*." + b;
            const QString n = QFileDialog::getOpenFileName(this, "Open", folder(), "All Picture Files (" + f.join(' ') + ");;All Files (*)");
            if (!n.isEmpty())
                load(n);
        }));
        m->addAction(saveAction);
        auto as = m->addMenu(icon("document-save-as"), "Save &as");
        for (const auto &t : {qMakePair("PNG picture", "png"), qMakePair("JPEG picture", "jpg"), qMakePair("BMP picture", "bmp"), qMakePair("WebP picture", "webp"), qMakePair("TIFF picture", "tiff")})
            connect(as->addAction(icon("image-" + QString(t.second)), t.first), &QAction::triggered, this, [this, t] { saveAs(t.second); });
        addAction(act("Save as", {}, QKeySequence(Qt::Key_F12), [this] { saveAs("png"); }));
        m->addSeparator();
        m->addAction(act("&Print", "document-print", QKeySequence::Print, [this] { print(); }));
        if (hasProgram("lin09-scan"))
            m->addAction(act("From s&canner or camera", "scanner", {}, [this] { scan(); }));
        m->addAction(act("Set as desktop &background", "preferences-desktop-wallpaper", {}, [this] {
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lin09";
            QDir().mkpath(dir);
            const QString f = dir + "/paint-background-" + QString::number(QDateTime::currentSecsSinceEpoch()) + ".png";
            if (canvas->image().save(f))
                run("plasma-apply-wallpaperimage", {f});
        }));
        m->addSeparator();
        auto recent = m->addMenu(icon("document-open-recent"), "&Recent pictures");
        connect(recent, &QMenu::aboutToShow, this, [this, recent] {
            recent->clear();
            for (const QString &f : App::config().readEntry("Recent", QStringList()))
                if (QFileInfo::exists(f))
                    connect(recent->addAction(QFileInfo(f).fileName().replace('&', "&&")), &QAction::triggered, this, [this, f] { if (maybeSave()) load(f); });
        });
        m->addAction(act("Prop&erties", "document-properties", QKeySequence("Ctrl+E"), [this] { properties(); }));
        m->addSeparator();
        m->addAction(act("Abou&t Paint", "help-about", {}, [this] { about(this); }));
        m->addAction(act("E&xit", "window-close", {}, [this] { close(); }));
    }
    void makeHome(RibbonPage *page)
    {
        auto g = page->addGroup("Clipboard", icon("edit-paste"));
        auto pm = new QMenu(this);
        pm->addAction(pasteAction);
        pm->addAction(act("Paste from", "document-open", {}, [this] {
            const QString f = QFileDialog::getOpenFileName(this, "Paste From", folder());
            if (!f.isEmpty())
                canvas->paste(QImage(f)), choose(7);
        }));
        g->addLarge(pasteAction, pm);
        g->addSmall(cutAction), g->addSmall(copyAction);

        g = page->addGroup("Image", icon("select-rectangular"));
        auto sm = new QMenu(this);
        sm->addSection("Selection shapes");
        auto rect = act("Rectangular selection", "select-rectangular", {}, [this] { choose(7); }), free = act("Free-form selection", "edit-select-lasso", {}, [this] { choose(8); });
        sm->addAction(rect), sm->addAction(free);
        sm->addSection("Selection options");
        selectAll = act("Select all", "edit-select-all", QKeySequence::SelectAll, [this] { canvas->selectAll(); choose(7); });
        sm->addAction(selectAll);
        sm->addAction(act("Invert selection", "edit-select-invert", {}, [this] { canvas->invertSelection(); choose(7); }));
        sm->addAction(act("Delete", "edit-delete", {}, [this] { canvas->removeSelection(); }));
        auto tr = sm->addAction("Transparent selection");
        tr->setCheckable(true);
        connect(tr, &QAction::toggled, canvas, &Canvas::setTransparentSelection);
        selectTool = act("Select", "select-rectangular", {}, [this] { choose(7); });
        selectTool->setCheckable(true);
        g->addLarge(selectTool, sm);
        cropAction = act("Crop", "transform-crop", QKeySequence("Ctrl+Shift+X"), [this] { canvas->crop(); });
        g->addSmall(cropAction);
        g->addSmall(act("Resize", "transform-scale", QKeySequence("Ctrl+W"), [this] { resizeDialog(); }));
        auto rm = new QMenu(this);
        rm->addAction(act("Rotate right 90°", "object-rotate-right", {}, [this] { canvas->turn(90); }));
        rm->addAction(act("Rotate left 90°", "object-rotate-left", {}, [this] { canvas->turn(-90); }));
        rm->addAction(act("Rotate 180°", "object-rotate-right", {}, [this] { canvas->turn(180); }));
        rm->addAction(act("Flip vertical", "object-flip-vertical", {}, [this] { canvas->flip(false); }));
        rm->addAction(act("Flip horizontal", "object-flip-horizontal", {}, [this] { canvas->flip(true); }));
        auto rot = new QAction(icon("object-rotate-right"), "Rotate", this);
        g->addSmall(rot, rm, true);

        g = page->addGroup("Tools", icon("draw-freehand"));
        const struct { const char *text, *icon; } t[] = {{"Pencil", "draw-freehand"}, {"Fill with color", "fill-color"}, {"Text", "draw-text"}, {"Eraser", "draw-eraser"}, {"Color picker", "color-picker"}, {"Magnifier", "page-zoom"}};
        QList<QWidget *> a, b;
        for (int i = 0; i < 6; i++) {
            auto x = act(t[i].text, t[i].icon, {}, [this, i] { choose(i); });
            x->setCheckable(true);
            tools << x;
            (i < 3 ? a : b) << RibbonGroup::button(x);
        }
        g->addRows({a, b});

        g = page->addGroup("Brushes", icon("draw-brush"));
        auto bm = new QMenu(this);
        const char *names[] = {"Brush", "Calligraphy brush 1", "Calligraphy brush 2", "Airbrush", "Oil brush", "Crayon", "Marker", "Natural pencil", "Watercolor brush"};
        for (int i = 0; i < 9; i++)
            connect(bm->addAction(brushIcon(BrushKind(i)), names[i]), &QAction::triggered, this, [this, i, n = QString(names[i])] {
                brush = BrushKind(i);
                brushTool->setIcon(brushIcon(brush));
                brushTool->setToolTip(n);
                choose(6);
            });
        brushTool = act("Brushes", {}, {}, [this] { choose(6); });
        brushTool->setIcon(brushIcon(BrushKind::Brush));
        brushTool->setCheckable(true);
        g->addLarge(brushTool, bm);

        g = page->addGroup("Shapes", shapeIcon(3, 32));
        gallery = new Gallery(QSize(22, 22), 7, 3);
        for (int i = 0; i < shapes().size(); i++)
            gallery->add(shapeIcon(i, 16), shapes()[i].name);
        connect(gallery, &Gallery::picked, this, [this](int i) { shape = i; choose(9); });
        g->addWidget(gallery);
        const auto style = [this](const QString &text, bool fill) {
            auto m = new QMenu(this);
            auto grp = new QActionGroup(m);
            const char *k[] = {fill ? "No fill" : "No outline", "Solid color", "Crayon", "Marker", "Watercolor"};
            for (int i = 0; i < 5; i++) {
                auto x = m->addAction(k[i]);
                x->setCheckable(true);
                x->setChecked(i == (fill ? 0 : 1));
                grp->addAction(x);
                connect(x, &QAction::triggered, this, [this, fill, i] { fill ? canvas->setFill(i) : canvas->setOutline(i); });
            }
            return qMakePair(new QAction(icon(fill ? "fill-color" : "draw-freehand"), text, this), m);
        };
        for (bool f : {false, true}) {
            const auto s = style(f ? "Fill" : "Outline", f);
            g->addSmall(s.first, s.second, true);
        }

        g = page->addGroup("Size", widthIcon(5, 32));
        auto wm = new QMenu(this);
        auto wg = new QActionGroup(wm);
        for (int w : {1, 3, 5, 8, 12, 20}) {
            auto x = wm->addAction(widthIcon(w, 16), QString("%1 px").arg(w));
            x->setCheckable(true);
            x->setChecked(w == 3);
            wg->addAction(x);
            connect(x, &QAction::triggered, this, [this, w] { canvas->setWidth(w); canvas->update(); });
        }
        g->addLarge(new QAction(widthIcon(5, 32), "Size", this), wm, true);

        g = page->addGroup("Colors", icon("preferences-desktop-color"));
        color1 = new ColorButton("Color 1", 30), color2 = new ColorButton("Color 2", 24);
        color1->color = Qt::black, color2->color = Qt::white;
        color1->setChecked(true);
        for (auto k : {color1, color2})
            connect(k, &QAbstractButton::clicked, this, [this, k] { color1->setChecked(k == color1); color2->setChecked(k == color2); });
        g->addWidget(color1), g->addWidget(color2);
        palette = new Palette;
        connect(palette, &Palette::picked, this, [this](const QColor &k, bool second) { setColor(k, second != color2->isChecked()); });
        g->addWidget(palette);
        g->addLarge(act("Edit colors", "preferences-desktop-color", {}, [this] {
            const QColor k = QColorDialog::getColor(color2->isChecked() ? color2->color : color1->color, this, "Edit Colors");
            if (k.isValid()) {
                palette->addCustom(k);
                setColor(k, color2->isChecked());
            }
        }));
    }
    void makeView(RibbonPage *page)
    {
        auto g = page->addGroup("Zoom", icon("zoom-in"));
        g->addLarge(act("Zoom in", "zoom-in", QKeySequence("Ctrl+PgUp"), [this] { canvas->setZoom(canvas->zoom() * 2); }));
        g->addLarge(act("Zoom out", "zoom-out", QKeySequence("Ctrl+PgDown"), [this] { canvas->setZoom(canvas->zoom() / 2); }));
        g->addLarge(act("100 %", "zoom-original", QKeySequence("Ctrl+0"), [this] { canvas->setZoom(1); }));
        g = page->addGroup("Show or hide", icon("view-grid"));
        auto box = new QWidget;
        auto v = new QVBoxLayout(box);
        v->setContentsMargins(4, 2, 6, 0);
        v->setSpacing(6);
        const auto check = [&](const QString &t, bool on, std::function<void(bool)> f) {
            auto k = new QCheckBox(t);
            k->setChecked(on);
            k->setFocusPolicy(Qt::NoFocus);
            connect(k, &QCheckBox::toggled, this, [f](bool x) { f(x); });
            v->addWidget(k);
        };
        check("Rulers", false, [this](bool x) { rulerX->setVisible(x); rulerY->setVisible(x); });
        check("Gridlines", false, [this](bool x) { canvas->grid = x; canvas->update(); });
        check("Status bar", true, [this](bool x) { statusBar()->setVisible(x); });
        g->addWidget(box);
        g = page->addGroup("Display", icon("view-fullscreen"));
        g->addLarge(act("Full screen", "view-fullscreen", QKeySequence(Qt::Key_F11), [this] { fullScreen(); }));
    }
    void makeText(RibbonPage *page)
    {
        auto g = page->addGroup("Clipboard", icon("edit-paste"));
        g->addLarge(pasteAction);
        g->addSmall(cutAction), g->addSmall(copyAction);
        g = page->addGroup("Font", icon("preferences-desktop-font"));
        family = new FontBox;
        family->setFixedWidth(170);
        size = new QComboBox;
        typeInto(size, false);
        for (int s : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72})
            size->addItem(QString::number(s));
        size->setCurrentText("11");
        size->setFixedWidth(60);
        const auto apply = [this] {
            if (auto t = canvas->textEdit()) {
                QTextCharFormat f;
                f.setFontFamilies({family->currentFont().family()});
                f.setFontPointSize(qMax(1.0, size->currentText().toDouble()) * canvas->zoom());
                f.setFontWeight(style[0]->isChecked() ? QFont::Bold : QFont::Normal);
                f.setFontItalic(style[1]->isChecked()), f.setFontUnderline(style[2]->isChecked()), f.setFontStrikeOut(style[3]->isChecked());
                t->mergeCurrentCharFormat(f);
                if (!t->textCursor().hasSelection()) {
                    QTextCursor all(t->document());
                    all.select(QTextCursor::Document);
                    all.mergeCharFormat(f);
                }
                t->setFocus();
            }
        };
        applyFont = apply;
        connect(family, &QFontComboBox::currentFontChanged, this, apply);
        connect(size, &QComboBox::currentTextChanged, this, apply);
        QList<QWidget *> b;
        const char *k[][2] = {{"Bold", "format-text-bold"}, {"Italic", "format-text-italic"}, {"Underline", "format-text-underline"}, {"Strikethrough", "format-text-strikethrough"}};
        for (auto &s : k) {
            auto a = act(s[0], s[1], {}, apply);
            a->setCheckable(true);
            style << a;
            b << RibbonGroup::button(a);
        }
        g->addRows({{family, RibbonGroup::gap(), size}, b});
        g = page->addGroup("Background", icon("fill-color"));
        auto bg = new QActionGroup(this);
        for (bool opaque : {true, false}) {
            auto a = act(opaque ? "Opaque" : "Transparent", opaque ? "fill-color" : "select-rectangular", {}, [this, opaque] { canvas->textOpaque = opaque; canvas->colorsChanged(); });
            a->setCheckable(true);
            a->setChecked(!opaque);
            bg->addAction(a);
            g->addSmall(a);
        }
    }
    void makeStatus()
    {
        const auto item = [this](const QString &ic, int w) {
            auto i = new QLabel;
            i->setPixmap(icon(ic).pixmap(16, 16));
            auto l = new QLabel;
            l->setMinimumWidth(w);
            statusBar()->addWidget(i), statusBar()->addWidget(l);
            return l;
        };
        posLabel = item("transform-move", 110), selLabel = item("select-rectangular", 110), sizeLabel = item("transform-scale", 130), fileLabel = item("document-save", 90);
        zoomLabel = new QLabel("100%");
        zoomSlider = new QSlider(Qt::Horizontal);
        zoomSlider->setRange(-30, 30);
        zoomSlider->setFixedWidth(120);
        zoomSlider->setFocusPolicy(Qt::NoFocus);
        auto minus = new RoundButton(Sign::Minus, "Zoom out", 22), plus = new RoundButton(Sign::Plus, "Zoom in", 22);
        connect(minus, &QAbstractButton::clicked, this, [this] { canvas->setZoom(canvas->zoom() / 2); });
        connect(plus, &QAbstractButton::clicked, this, [this] { canvas->setZoom(canvas->zoom() * 2); });
        connect(zoomSlider, &QSlider::valueChanged, this, [this](int v) { canvas->setZoom(std::pow(2, qRound(v / 10.) == v / 10. ? v / 10. : v / 10.)); });
        for (QWidget *w : {static_cast<QWidget *>(zoomLabel), static_cast<QWidget *>(minus), static_cast<QWidget *>(zoomSlider), static_cast<QWidget *>(plus)})
            statusBar()->addPermanentWidget(w);
    }

    QPixmap paintIcon(int s, std::function<void(QPainter &)> f) const
    {
        const qreal d = qApp->devicePixelRatio();
        QPixmap x(QSize(s, s) * d);
        x.setDevicePixelRatio(d);
        x.fill(Qt::transparent);
        QPainter p(&x);
        p.setRenderHint(QPainter::Antialiasing);
        f(p);
        return x;
    }
    QIcon shapeIcon(int i, int s) const
    {
        return paintIcon(s, [&](QPainter &p) {
            p.setPen(QPen(isDark(this) ? QColor(0xa9c6ea) : QColor(0x2a4a78), s / 16. * 1.1, Qt::SolidLine, Qt::RoundCap, Qt::MiterJoin));
            const qreal m = s / 16. * 1.6, w = s - 2 * m;
            if (i == ShapeLine)
                p.drawLine(QPointF(m, m), QPointF(s - m, s - m));
            else if (i == ShapeCurve) {
                QPainterPath q(QPointF(m, s * .75));
                q.cubicTo(s * .35, -s * .3, s * .6, s * 1.4, s - m, s * .2);
                p.drawPath(q);
            } else if (i == ShapePolygon)
                p.drawPolygon(QPolygonF({{m, s * .3}, {s * .5, s * .45}, {s * .7, m}, {s - m, s * .8}, {s * .25, s - m}}));
            else
                p.drawPath(QTransform().translate(m, m + (i == 3 || i == 4 ? w * .1 : 0)).scale(w, i == 3 || i == 4 ? w * .8 : w).map(shapes()[i].path));
        });
    }
    QIcon widthIcon(int w, int s) const
    {
        return paintIcon(s, [&](QPainter &p) {
            if (s > 20) {
                qreal y = 5;
                for (qreal t : {1., 2.5, 4., 6.})
                    p.fillRect(QRectF(4, y, 24, t), isDark(this) ? QColor(0xa9c6ea) : QColor(0x22354f)), y += t + 3.5;
            } else
                p.fillRect(QRectF(0, (s - qMin(w * .7, 14.)) / 2, s, qMax(1., qMin(w * .7, 14.))), isDark(this) ? QColor(0xa9c6ea) : QColor(0x22354f));
        });
    }
    QIcon brushIcon(BrushKind k) const
    {
        return paintIcon(32, [&](QPainter &p) {
            // the stroke, then the brush
            const QColor col[] = {0x2a7ad0, 0x1d1d1d, 0x1d1d1d, 0x2a7ad0, 0xc7431c, 0xe08a1e, 0xf2c81e, 0x4a4a4a, 0x4fb0d8};
            QPainterPath s(QPointF(3, 27));
            s.cubicTo(8, 20, 12, 31, 19, 25);
            QColor q = col[int(k)];
            if (k == BrushKind::Marker || k == BrushKind::Watercolor)
                q.setAlphaF(.6);
            p.setPen(QPen(q, k == BrushKind::Pencil || k == BrushKind::Calligraphy1 || k == BrushKind::Calligraphy2 ? 2 : 4.5, k == BrushKind::Airbrush ? Qt::DotLine : Qt::SolidLine, Qt::RoundCap));
            p.drawPath(s);
            p.translate(17, 23);
            p.rotate(k == BrushKind::Calligraphy2 ? -48 : 42);
            QLinearGradient g(-3, 0, 3, 0);
            g.setColorAt(0, QColor(0xf6c46a)), g.setColorAt(1, QColor(0xb06a14));
            p.setPen(QPen(QColor(0x5b3a0c), .8));
            p.setBrush(g);
            p.drawRoundedRect(QRectF(-2.2, -26, 4.4, 15), 1.6, 1.6);
            p.setBrush(QColor(0xc3ccd8));
            p.setPen(QPen(QColor(0x5a6678), .8));
            p.drawRect(QRectF(-2.8, -11.5, 5.6, 4));
            p.setBrush(q);
            QPainterPath tip(QPointF(-2.8, -7.5));
            tip.quadTo(-3.6, -3, 0, 0), tip.quadTo(3.6, -3, 2.8, -7.5);
            tip.closeSubpath();
            p.drawPath(tip);
        });
    }

    void choose(int i) ///< 0-5 the small tools, 6 brush, 7 and 8 selection, 9 shape
    {
        static const Tool t[] = {Tool::Pencil, Tool::Fill, Tool::Text, Tool::Eraser, Tool::Picker, Tool::Magnifier, Tool::Brush, Tool::SelectRect, Tool::SelectFree, Tool::Shape};
        if (i != 4)
            lastTool = i;
        const bool keep = canvas->hasSelection() && i == 7;
        if (!keep) {
            if (i == 6) canvas->setBrush(brush);
            else if (i == 9) canvas->setShape(shape);
            else canvas->setTool(t[i]);
        }
        // pencils are thin, erasers thick
        for (int k = 0; k < 6; k++)
            tools[k]->setChecked(k == i);
        brushTool->setChecked(i == 6);
        selectTool->setChecked(i == 7 || i == 8);
        gallery->setCurrent(i == 9 ? shape : -1);
        const int w = i == 0 ? 1 : i == 3 ? 8 : i == 6 ? 5 : canvas->lineWidth();
        if ((i == 0 || i == 3 || i == 6) && !widthsSet.contains(i))
            canvas->setWidth(w);
    }
    void setColor(const QColor &k, bool second)
    {
        (second ? canvas->color2 : canvas->color1) = k;
        (second ? color2 : color1)->color = k;
        color1->update(), color2->update();
        canvas->colorsChanged();
    }
    void refresh()
    {
        undoAction->setEnabled(canvas->canUndo()), redoAction->setEnabled(canvas->canRedo());
        const bool sel = canvas->hasSelection();
        cutAction->setEnabled(sel), copyAction->setEnabled(sel), cropAction->setEnabled(sel);
        const bool text = canvas->textEdit();
        if (text != textShown) {
            textShown = text;
            auto ribbon = static_cast<Ribbon *>(menuWidget());
            ribbon->setPageShown(2, text);
            ribbon->setCurrent(text ? 2 : 0);
            if (text)
                applyFont();
        }
        setWindowTitle(QString("%1%2 - Paint").arg(dirty ? "*" : "", path.isEmpty() ? "Untitled" : QFileInfo(path).fileName()));
        sizeLabel->setText(QString("%1 × %2px").arg(canvas->imageSize().width()).arg(canvas->imageSize().height()));
        fileLabel->setText(path.isEmpty() ? QString() : "Size: " + sizeText(QFileInfo(path).size()));
    }
    void copy()
    {
        const QImage i = canvas->selected();
        if (!i.isNull())
            QApplication::clipboard()->setImage(i);
    }
    QString folder(bool toSave = false) const { return folderFor(path, QStandardPaths::PicturesLocation, toSave); }
    bool maybeSave()
    {
        if (!dirty && !canvas->canUndo())
            return true;
        if (!dirty)
            return true;
        const Save r = askSave(this, path.isEmpty() ? "Untitled" : path);
        return r == Save::Discard || (r == Save::Save && save());
    }
    bool save()
    {
        const QByteArray f = QFileInfo(path).suffix().toLower().toLatin1();
        const bool known = QImageWriter::supportedImageFormats().contains(f);
        return !path.isEmpty() && known && canSaveTo(this, path) ? write(path) : saveAs(known ? f : "png");
    }
    bool saveAs(const QString &type)
    {
        QFileDialog d(this, "Save As", folder(true), "PNG (*.png);;JPEG (*.jpg *.jpeg);;BMP (*.bmp);;WebP (*.webp);;TIFF (*.tiff *.tif)");
        d.setAcceptMode(QFileDialog::AcceptSave);
        for (const QString &f : d.nameFilters())
            if (f.contains("*." + type))
                d.selectNameFilter(f);
        d.setDefaultSuffix(type);
        d.selectFile((path.isEmpty() ? QString("Untitled") : QFileInfo(path).completeBaseName()) + "." + type);
        return d.exec() && !d.selectedFiles().isEmpty() && write(d.selectedFiles().constFirst());
    }
    bool write(const QString &f)
    {
        QImage i = canvas->image();
        QImageWriter w(f);
        if (QStringList{"jpg", "jpeg", "bmp"}.contains(QFileInfo(f).suffix().toLower())) {
            w.setQuality(95);
            if (i.hasAlphaChannel()) {
                QImage n(i.size(), QImage::Format_RGB32);
                n.fill(Qt::white);
                QPainter(&n).drawImage(0, 0, i);
                i = n;
            }
        }
        if (!w.write(i)) {
            error(this, "Paint", QString("%1 cannot be saved.").arg(QFileInfo(f).fileName()), w.errorString());
            return false;
        }
        path = f, dirty = false;
        refresh();
        return true;
    }
    void print()
    {
        QPrinter printer(QPrinter::HighResolution);
        printer.setDocName(path.isEmpty() ? "Untitled" : QFileInfo(path).fileName());
        QPrintDialog d(&printer, this);
        if (d.exec() != QDialog::Accepted)
            return;
        QPainter p(&printer);
        const QImage i = canvas->image();
        const QRect r = p.viewport();
        const QSize s = i.size().scaled(r.size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((r.width() - s.width()) / 2, 0), s), i);
    }
    void resizeDialog()
    {
        const QSize now = canvas->hasSelection() ? canvas->selected().size() : canvas->imageSize();
        Dialog d(this, "Resize and Skew");
        auto size = new QGroupBox("Resize"), skew = new QGroupBox("Skew (Degrees)");
        auto g = new QGridLayout(size);
        auto percent = new QRadioButton("Percentage"), pixels = new QRadioButton("Pixels");
        percent->setChecked(true);
        auto w = new QSpinBox, h = new QSpinBox, sx = new QSpinBox, sy = new QSpinBox;
        auto keep = new QCheckBox("Maintain aspect ratio");
        keep->setChecked(true);
        g->addWidget(new QLabel("By:"), 0, 0), g->addWidget(percent, 0, 1), g->addWidget(pixels, 0, 2);
        g->addWidget(new QLabel("Horizontal:"), 1, 0), g->addWidget(w, 1, 1, 1, 2), g->addWidget(new QLabel("Vertical:"), 2, 0), g->addWidget(h, 2, 1, 1, 2), g->addWidget(keep, 3, 0, 1, 3);
        auto f = new QFormLayout(skew);
        f->addRow("Horizontal:", sx), f->addRow("Vertical:", sy);
        for (auto s : {w, h})
            s->setRange(1, 20000);
        for (auto s : {sx, sy})
            s->setRange(-89, 89);
        w->setValue(100), h->setValue(100);
        connect(pixels, &QRadioButton::toggled, &d, [=](bool px) {
            const QSignalBlocker a(w), b(h);
            w->setValue(px ? now.width() : 100), h->setValue(px ? now.height() : 100);
        });
        connect(w, &QSpinBox::valueChanged, &d, [=](int v) { if (keep->isChecked()) { const QSignalBlocker b(h); h->setValue(pixels->isChecked() ? qRound(v * double(now.height()) / now.width()) : v); } });
        connect(h, &QSpinBox::valueChanged, &d, [=](int v) { if (keep->isChecked()) { const QSignalBlocker b(w); w->setValue(pixels->isChecked() ? qRound(v * double(now.width()) / now.height()) : v); } });
        d.body()->addWidget(size), d.body()->addWidget(skew);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() == 0) {
            const QSize n = pixels->isChecked() ? QSize(w->value(), h->value()) : QSize(qRound(now.width() * w->value() / 100.), qRound(now.height() * h->value() / 100.));
            canvas->resizeImage(n.expandedTo({1, 1}).boundedTo({20000, 20000}), sx->value(), sy->value());
        }
    }
    void properties()
    {
        Dialog d(this, "Image Properties");
        const QFileInfo i(path);
        d.body()->addWidget(label(QString("Last saved:  %1<br>Size on disk:  %2").arg(path.isEmpty() ? "Not available" : dateText(i.lastModified()), path.isEmpty() ? "Not available" : sizeText(i.size()))));
        auto f = new QFormLayout;
        auto w = new QSpinBox, h = new QSpinBox;
        for (auto s : {w, h})
            s->setRange(1, 20000), s->setSuffix(" px");
        w->setValue(canvas->imageSize().width()), h->setValue(canvas->imageSize().height());
        auto grey = new QCheckBox("Black and white");
        f->addRow("Width:", w), f->addRow("Height:", h), f->addRow(grey);
        d.body()->addLayout(f);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        QImage img = canvas->image();
        if (img.size() != QSize(w->value(), h->value())) {
            QImage n(w->value(), h->value(), img.format());
            n.fill(canvas->color2);
            QPainter(&n).drawImage(0, 0, img);
            img = n;
        }
        if (grey->isChecked())
            img = img.convertToFormat(QImage::Format_Grayscale8).convertToFormat(QImage::Format_RGB32);
        canvas->replace(img);
    }
    void fullScreen()
    {
        auto l = new QLabel;
        l->setAttribute(Qt::WA_DeleteOnClose);
        l->setAlignment(Qt::AlignCenter);
        l->setStyleSheet("background:black");
        const QImage i = canvas->image();
        l->setPixmap(QPixmap::fromImage(i.width() > screen()->size().width() || i.height() > screen()->size().height() ? i.scaled(screen()->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation) : i));
        struct Quit : QObject {
            using QObject::QObject;
            bool eventFilter(QObject *o, QEvent *e) override
            {
                if (e->type() == QEvent::KeyPress || e->type() == QEvent::MouseButtonPress)
                    static_cast<QWidget *>(o)->close();
                return false;
            }
        };
        l->installEventFilter(new Quit(l));
        l->showFullScreen();
    }

    Canvas *canvas;
    QScrollArea *area = nullptr;
    QPointer<QProcess> scanner;
    Ruler *rulerX, *rulerY;
    Gallery *gallery;
    Palette *palette;
    ColorButton *color1, *color2;
    QFontComboBox *family;
    QComboBox *size;
    QList<QAction *> style, tools;
    std::function<void()> applyFont;
    QAction *saveAction, *undoAction, *redoAction, *cutAction, *copyAction, *pasteAction, *cropAction, *selectAll, *selectTool, *brushTool;
    QLabel *posLabel, *selLabel, *sizeLabel, *fileLabel, *zoomLabel;
    QSlider *zoomSlider;
    BrushKind brush = BrushKind::Brush;
    int shape = 3, lastTool = 0;
    QSet<int> widthsSet;
    bool dirty = false, textShown = false;
    QString path;
};

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_CompressHighFrequencyEvents, false);
    App app(argc, argv, {"paint", "Paint", "Draws and changes pictures. Works with the pen, its pressure and its eraser."});
    const QStringList files = app.files(app.arguments().mid(1));
    auto w = new Paint;
    w->show();
    if (!files.isEmpty())
        w->load(files.first());
    return app.exec();
}
#include "main.moc"
