// SPDX-License-Identifier: GPL-2.0-or-later
// WordPad: Rich Text, Word and OpenDocument files, with the ribbon of Windows 7
#include "dialogs.h"
#include "formats.h"
#include "look.h"
#include "ribbon.h"
#include "system.h"
#include "window.h"
#include "fonts.h"
#include <QAbstractTextDocumentLayout>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QGridLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QListWidget>
#include <QMimeData>
#include <QPageSetupDialog>
#include <QPainter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyleOptionGraphicsItem>
#include <QTemporaryFile>
#include <QTextBlock>
#include <QTimer>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>

using namespace Lin09;
using Look::c;

/// The text on the page
class Text : public QGraphicsTextItem
{
    Q_OBJECT
public:
    Text() { setTextInteractionFlags(Qt::TextEditorInteraction | Qt::LinksAccessibleByMouse); }
Q_SIGNALS:
    void moved();
    void special(QKeyEvent *e, bool *done);

protected:
    void paint(QPainter *p, const QStyleOptionGraphicsItem *o, QWidget *w) override
    { // without the dashed frame that Qt draws around the text
        QStyleOptionGraphicsItem x(*o);
        x.state &= ~(QStyle::State_Selected | QStyle::State_HasFocus);
        QGraphicsTextItem::paint(p, &x, w);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        bool done = false;
        Q_EMIT special(e, &done);
        if (!done)
            QGraphicsTextItem::keyPressEvent(e);
        Q_EMIT moved();
    }
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override
    {
        if (e->modifiers() & Qt::ControlModifier && !document()->documentLayout()->anchorAt(e->pos()).isEmpty())
            QDesktopServices::openUrl(QUrl(document()->documentLayout()->anchorAt(e->pos())));
        QGraphicsTextItem::mousePressEvent(e);
        Q_EMIT moved();
    }
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override
    {
        QGraphicsTextItem::mouseReleaseEvent(e);
        Q_EMIT moved();
    }
    void contextMenuEvent(QGraphicsSceneContextMenuEvent *e) override { e->ignore(); }
    void inputMethodEvent(QInputMethodEvent *e) override
    {
        QGraphicsTextItem::inputMethodEvent(e);
        Q_EMIT moved();
    }
};

class View : public QGraphicsView
{
    Q_OBJECT
public:
    View(QGraphicsScene *s, QWidget *p) : QGraphicsView(s, p)
    {
        setFrameShape(QFrame::NoFrame);
        setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        setRenderHints(QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
        setTransformationAnchor(NoAnchor);
        setAcceptDrops(true);
    }
    QRectF page;
Q_SIGNALS:
    void zoom(int step);
    void dropped(const QUrl &file);
    void menu(const QPoint &global);
    void changed();
    void resized();

protected:
    void drawBackground(QPainter *p, const QRectF &r) override
    {
        Look::dark = isDark(this);
        p->fillRect(r, Look::dark ? QColor(0x2b3440) : QColor(0xc9d6e6));
        QLinearGradient g(0, 0, 0, 1);
        for (int i = 3; i > 0; i--)
            p->fillRect(page.adjusted(-i + 1, i - 1, i + 1, i + 1), QColor(20, 40, 80, 14));
        p->fillRect(page, Qt::white);
        p->setPen(QPen(QColor(0x8fa3bd), 0));
        p->drawRect(page);
    }
    void wheelEvent(QWheelEvent *e) override
    {
        if (e->modifiers() & Qt::ControlModifier)
            Q_EMIT zoom(e->angleDelta().y() > 0 ? 1 : -1);
        else
            QGraphicsView::wheelEvent(e);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { e->mimeData()->hasUrls() ? e->acceptProposedAction() : QGraphicsView::dragEnterEvent(e); }
    void dragMoveEvent(QDragMoveEvent *e) override { e->mimeData()->hasUrls() ? e->acceptProposedAction() : QGraphicsView::dragMoveEvent(e); }
    void dropEvent(QDropEvent *e) override
    {
        if (e->mimeData()->hasUrls())
            Q_EMIT dropped(e->mimeData()->urls().constFirst());
        else
            QGraphicsView::dropEvent(e);
    }
    void contextMenuEvent(QContextMenuEvent *e) override { Q_EMIT menu(e->globalPos()); }
    void resizeEvent(QResizeEvent *e) override { QGraphicsView::resizeEvent(e); Q_EMIT resized(); }
    void scrollContentsBy(int x, int y) override { QGraphicsView::scrollContentsBy(x, y); Q_EMIT changed(); }
};

/// Ruler with the three marks for the indents
class Ruler : public QWidget
{
    Q_OBJECT
public:
    explicit Ruler(QWidget *p) : QWidget(p) { setFixedHeight(24); setMouseTracking(true); }
    qreal origin = 0, unit = 96, width_ = 600; ///< widget position of the text's left edge, pixels for 96 text pixels, text width
    qreal left = 0, first = 0, right = 0;      ///< in text pixels
    bool cm = true;
Q_SIGNALS:
    void indents(qreal left, qreal first, qreal right);

protected:
    qreal at(qreal v) const { return origin + v * unit / 96; }
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), c(0xdfe8f3));
        p.fillRect(QRectF(at(0), 5, width_ * unit / 96, 14), c(0xffffff));
        p.setPen(c(0x8a9db8));
        p.drawRect(QRectF(at(0) + .5, 4.5, width_ * unit / 96 - 1, 14));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * .74);
        p.setFont(f);
        const qreal one = cm ? 96 / 2.54 : 96;
        const int parts = cm ? 2 : 8;
        for (int i = 1; i * one / parts < width_; i++) {
            const qreal x = at(i * one / parts);
            p.setPen(c(0x45576f));
            if (i % parts == 0)
                p.drawText(QRectF(x - 15, 5, 30, 14), Qt::AlignCenter, QString::number(i / parts));
            else if (unit > 60 || i % parts == parts / 2)
                p.drawLine(QPointF(x, i % (parts / 2) == 0 ? 9 : 10.5), QPointF(x, i % (parts / 2) == 0 ? 15 : 13));
        }
        const auto mark = [&](qreal x, bool down, bool box) {
            QPolygonF q = down ? QPolygonF({{x - 5, 1}, {x + 5, 1}, {x + 5, 5}, {x, 10}, {x - 5, 5}}) : QPolygonF({{x - 5, 18}, {x, 13}, {x + 5, 18}, {x + 5, box ? 23. : 22.}, {x - 5, box ? 23. : 22.}});
            QLinearGradient g(x - 5, 0, x + 5, 0);
            g.setColorAt(0, c(0xfafcff)), g.setColorAt(1, c(0xc2d2e8));
            p.setBrush(g);
            p.setPen(c(0x4a6a92));
            p.drawPolygon(q);
        };
        mark(at(left + first), true, false);
        mark(at(left), false, true);
        mark(at(width_ - right), false, false);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const qreal x = e->position().x(), y = e->position().y();
        drag = std::abs(x - at(width_ - right)) < 7 ? 3 : std::abs(x - at(left + first)) < 7 && y < 12 ? 1 : std::abs(x - at(left)) < 7 ? 2 : 0;
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!drag || !(e->buttons() & Qt::LeftButton))
            return;
        qreal v = (e->position().x() - origin) * 96 / unit;
        const qreal step = cm ? 96 / 2.54 / 4 : 12;
        v = std::round(v / step) * step;
        if (drag == 1) first = qBound(-left, v - left, width_ - right - left - 40);
        else if (drag == 2) left = qBound(0., v, width_ - right - 40);
        else right = qBound(0., width_ - v, width_ - left - 40);
        update();
        Q_EMIT indents(left, first, right);
    }
    void mouseReleaseEvent(QMouseEvent *) override { drag = 0; }

private:
    int drag = 0;
};

class WordPad : public Window
{
    Q_OBJECT
public:
    WordPad()
    {
        scene = new QGraphicsScene(this);
        text = new Text;
        text->setDefaultTextColor(Qt::black); // the page stays white in the dark theme
        scene->addItem(text);
        doc = text->document();
        doc->setDocumentMargin(0);
        QFont f(QFontDatabase::families().contains("Carlito") ? "Carlito" : "Noto Sans", 11);
        doc->setDefaultFont(f);
        view = new View(scene, this);

        auto ribbon = new Ribbon(this);
        ribbon->setHelp("wordpad");
        setMenuWidget(ribbon);
        makeActions();
        makeFileMenu(ribbon->fileMenu());
        makeHome(ribbon->addPage("Home"));
        makeView(ribbon->addPage("View"));

        auto body = new QWidget(this);
        auto v = new QVBoxLayout(body);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        ruler = new Ruler(body);
        ruler->cm = App::config().readEntry("Centimeters", QLocale::system().measurementSystem() == QLocale::MetricSystem);
        v->addWidget(ruler);
        v->addWidget(view, 1);
        setCentralWidget(body);

        zoomLabel = new QLabel("100%");
        zoomSlider = new QSlider(Qt::Horizontal);
        zoomSlider->setRange(10, 500);
        zoomSlider->setValue(100);
        zoomSlider->setPageStep(10);
        zoomSlider->setFixedWidth(140);
        zoomSlider->setFocusPolicy(Qt::NoFocus);
        auto minus = new RoundButton(Sign::Minus, "Zoom out", 22), plus = new RoundButton(Sign::Plus, "Zoom in", 22);
        for (auto b : {minus, plus})
            b->setFocusPolicy(Qt::NoFocus);
        connect(minus, &QAbstractButton::clicked, this, [this] { setZoom(zoom - 10); });
        connect(plus, &QAbstractButton::clicked, this, [this] { setZoom(zoom + 10); });
        connect(zoomSlider, &QSlider::valueChanged, this, &WordPad::setZoom);
        for (QWidget *w : {static_cast<QWidget *>(zoomLabel), static_cast<QWidget *>(minus), static_cast<QWidget *>(zoomSlider), static_cast<QWidget *>(plus)})
            statusBar()->addPermanentWidget(w);

        connect(text, &Text::moved, this, &WordPad::cursorMoved);
        connect(text, &Text::special, this, &WordPad::key);
        connect(view, &View::zoom, this, [this](int s) { setZoom(zoom + 10 * s); });
        connect(view, &View::changed, this, &WordPad::placeRuler);
        connect(view, &View::resized, this, &WordPad::layoutPage); // the page reaches to the lower edge of the window
        connect(view, &View::dropped, this, [this](const QUrl &u) {
            const QString f = u.toLocalFile();
            if (QImageReader(f).canRead())
                insertPicture(f);
            else if (maybeSave())
                load(f);
        });
        connect(view, &View::menu, this, [this](const QPoint &p) {
            QMenu m(this);
            m.addAction(cut), m.addAction(copy), m.addAction(paste);
            m.addSeparator();
            m.addAction(paragraphAction), m.addAction(bulletAction);
            if (cursor().charFormat().isAnchor())
                connect(m.addAction("Open hyperlink"), &QAction::triggered, this, [this] { QDesktopServices::openUrl(QUrl(cursor().charFormat().anchorHref())); });
            m.exec(p);
        });
        connect(ruler, &Ruler::indents, this, [this](qreal l, qreal fi, qreal r) {
            QTextBlockFormat b;
            b.setLeftMargin(l), b.setTextIndent(fi), b.setRightMargin(r);
            cursor().mergeBlockFormat(b);
        });
        connect(doc->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, &WordPad::layoutPage);
        connect(doc, &QTextDocument::modificationChanged, this, &WordPad::title);
        connect(doc, &QTextDocument::undoAvailable, undo, &QAction::setEnabled);
        connect(doc, &QTextDocument::redoAvailable, redo, &QAction::setEnabled);
        undo->setEnabled(false), redo->setEnabled(false);
        connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this] { paste->setEnabled(canPaste()); });
        addQuick('s', save), addQuick('u', undo), addQuick('r', redo);
        setStartSize({900, 680});
        fresh();
        view->setFocus();
        text->setFocus();
    }

    bool load(const QString &f)
    {
        const QString e = [&] {
            const QSignalBlocker b(doc);
            fresh();
            return readFile(f, doc, &page);
        }();
        if (!e.isEmpty()) {
            error(this, "WordPad", QString("WordPad cannot open %1.").arg(QFileInfo(f).fileName()), e);
            fresh();
            return false;
        }
        path = f;
        doc->clearUndoRedoStacks();
        doc->setModified(false);
        text->setTextCursor(QTextCursor(doc));
        layoutPage();
        view->verticalScrollBar()->setValue(0);
        title();
        cursorMoved();
        KConfigGroup c = App::config();
        QStringList recent = c.readEntry("Recent", QStringList());
        recent.removeAll(f), recent.prepend(f);
        c.writeEntry("Recent", recent.mid(0, 9));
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
    QTextCursor cursor() const { return text->textCursor(); }
    void fresh()
    {
        doc->clear();
        path.clear();
        page = PageSetup();
        QTextCursor c(doc);
        QTextBlockFormat b;
        b.setLineHeight(115, QTextBlockFormat::ProportionalHeight);
        b.setBottomMargin(10 * 96 / 72.);
        c.setBlockFormat(b);
        QTextCharFormat f;
        f.setFontFamilies({doc->defaultFont().family()});
        f.setFontPointSize(doc->defaultFont().pointSizeF());
        c.setBlockCharFormat(f);
        c.setCharFormat(f);
        text->setTextCursor(c);
        doc->clearUndoRedoStacks();
        doc->setModified(false);
        layoutPage();
        title();
        cursorMoved();
    }
    void layoutPage()
    {
        const qreal k = 96 / 72., w = (wrapToRuler ? page.size.width() : 720) * k;
        const QMarginsF m = page.margins * k;
        const qreal tw = qMax(100., wrapMode == 0 ? -1 : wrapMode == 1 ? view->viewport()->width() / (zoom / 100.) - m.left() - m.right() - 30 : w - m.left() - m.right());
        text->setTextWidth(wrapMode == 0 ? -1 : tw);
        const QSizeF s = doc->size();
        text->setPos(m.left(), m.top());
        const qreal pw = qMax(tw, s.width()) + m.left() + m.right();
        view->page = QRectF(0, 0, pw, qMax(s.height() + m.top() + m.bottom(), view->viewport()->height() / (zoom / 100.) - 24));
        view->setSceneRect(view->page.adjusted(-14, -10, 14, 14));
        view->viewport()->update();
        placeRuler();
    }
    void placeRuler()
    {
        ruler->origin = view->mapFromScene(text->pos()).x();
        ruler->unit = 96 * zoom / 100.;
        ruler->width_ = text->textWidth() > 0 ? text->textWidth() : 600;
        ruler->update();
    }
    void setZoom(int z)
    {
        z = qBound(10, z, 500);
        if (z == zoom)
            return;
        zoom = z;
        view->setTransform(QTransform::fromScale(z / 100., z / 100.));
        const QSignalBlocker b(zoomSlider);
        zoomSlider->setValue(z);
        zoomLabel->setText(QString("%1%").arg(z));
        layoutPage();
        showCursor();
    }
    void showCursor()
    {
        const QTextCursor k = cursor();
        const QTextLayout *l = k.block().layout();
        const QTextLine line = l->lineForTextPosition(k.positionInBlock());
        if (!line.isValid())
            return;
        const QPointF p = doc->documentLayout()->blockBoundingRect(k.block()).topLeft() + QPointF(line.cursorToX(k.positionInBlock()), line.y());
        view->ensureVisible(QRectF(text->mapToScene(p), QSizeF(2, line.height())), 30, 24);
    }

    QAction *act(const QString &t, const QString &ic, const QKeySequence &key, std::function<void()> f)
    {
        auto a = new QAction(ic.isEmpty() ? QIcon() : icon(ic), t, this);
        a->setShortcut(key);
        if (!key.isEmpty())
            a->setToolTip(t + " (" + key.toString(QKeySequence::NativeText) + ")");
        connect(a, &QAction::triggered, this, [f, this] { f(); text->setFocus(); });
        addAction(a);
        return a;
    }
    QAction *check(const QString &t, const QString &ic, const QKeySequence &key, std::function<void(bool)> f)
    {
        auto a = act(t, ic, key, [] {});
        a->setCheckable(true);
        connect(a, &QAction::triggered, this, [f](bool on) { f(on); });
        return a;
    }
    void merge(const QTextCharFormat &f)
    {
        QTextCursor k = cursor();
        if (!k.hasSelection() && k.block().text().isEmpty())
            k.mergeBlockCharFormat(f);
        k.mergeCharFormat(f);
        text->setTextCursor(k);
        text->setFocus();
        cursorMoved();
    }
    bool canPaste() const
    {
        const QMimeData *m = QApplication::clipboard()->mimeData();
        return m && (m->hasText() || m->hasHtml() || m->hasImage() || m->hasUrls());
    }
    void doPaste(int kind = 0) ///< 1 only the text
    {
        const QMimeData *m = QApplication::clipboard()->mimeData();
        if (!m)
            return;
        QTextCursor k = cursor();
        if (kind == 1)
            k.insertText(m->text());
        else if (m->hasImage() && !m->hasHtml())
            insertImage(qvariant_cast<QImage>(m->imageData()));
        else if (m->hasHtml())
            k.insertHtml(m->html());
        else if (m->hasUrls() && QImageReader(m->urls().constFirst().toLocalFile()).canRead())
            insertPicture(m->urls().constFirst().toLocalFile());
        else
            k.insertText(m->text());
        text->setTextCursor(cursor());
        cursorMoved();
    }
    void doCopy()
    {
        if (!cursor().hasSelection())
            return;
        auto m = new QMimeData;
        m->setHtml(cursor().selection().toHtml());
        m->setText(cursor().selection().toPlainText());
        QApplication::clipboard()->setMimeData(m);
    }
    void makeActions()
    {
        save = act("Save", "document-save", QKeySequence::Save, [this] { doSave(); });
        undo = act("Undo", "edit-undo", {}, [this] { QTextCursor k = cursor(); doc->undo(&k); text->setTextCursor(k); cursorMoved(); });
        redo = act("Redo", "edit-redo", {}, [this] { QTextCursor k = cursor(); doc->redo(&k); text->setTextCursor(k); cursorMoved(); });
        cut = act("Cut", "edit-cut", {}, [this] { doCopy(); cursor().removeSelectedText(); });
        copy = act("Copy", "edit-copy", {}, [this] { doCopy(); });
        paste = act("Paste", "edit-paste", {}, [this] { doPaste(); });
        const auto weight = [this](bool on) { QTextCharFormat f; f.setFontWeight(on ? QFont::Bold : QFont::Normal); merge(f); };
        bold = check("Bold", "format-text-bold", QKeySequence::Bold, weight);
        italic = check("Italic", "format-text-italic", QKeySequence::Italic, [this](bool on) { QTextCharFormat f; f.setFontItalic(on); merge(f); });
        underline = check("Underline", "format-text-underline", QKeySequence::Underline, [this](bool on) { QTextCharFormat f; f.setFontUnderline(on); merge(f); });
        strike = check("Strikethrough", "format-text-strikethrough", {}, [this](bool on) { QTextCharFormat f; f.setFontStrikeOut(on); merge(f); });
        sub = check("Subscript", "format-text-subscript", QKeySequence("Ctrl+="), [this](bool on) { QTextCharFormat f; f.setVerticalAlignment(on ? QTextCharFormat::AlignSubScript : QTextCharFormat::AlignNormal); merge(f); });
        super = check("Superscript", "format-text-superscript", QKeySequence("Ctrl+Shift+="), [this](bool on) { QTextCharFormat f; f.setVerticalAlignment(on ? QTextCharFormat::AlignSuperScript : QTextCharFormat::AlignNormal); merge(f); });
        bulletAction = check("Bullets", "format-list-unordered", QKeySequence("Ctrl+Shift+L"), [this](bool on) { setList(on ? QTextListFormat::ListDisc : QTextListFormat::ListStyleUndefined); });
        paragraphAction = act("Paragraph", "format-line-spacing-normal", {}, [this] { paragraphDialog(); });
        const struct { const char *t, *i, *k; Qt::Alignment a; } al[] = {{"Align text left", "format-justify-left", "Ctrl+L", Qt::AlignLeft}, {"Center", "format-justify-center", "Ctrl+E", Qt::AlignHCenter}, {"Align text right", "format-justify-right", "Ctrl+R", Qt::AlignRight}, {"Justify", "format-justify-fill", "Ctrl+J", Qt::AlignJustify}};
        auto g = new QActionGroup(this);
        for (const auto &x : al) {
            auto a = check(x.t, x.i, QKeySequence(x.k), [this, v = x.a](bool) { QTextBlockFormat b; b.setAlignment(v); cursor().mergeBlockFormat(b); });
            g->addAction(a);
            align << a;
        }
    }
    void makeFileMenu(QMenu *m)
    {
        m->addAction(act("&New", "document-new", QKeySequence::New, [this] { if (maybeSave()) fresh(); }));
        m->addAction(act("&Open", "document-open", QKeySequence::Open, [this] {
            if (!maybeSave())
                return;
            const QString f = QFileDialog::getOpenFileName(this, "Open", folder(), "All WordPad Documents (*.rtf *.docx *.odt *.txt *.html *.htm);;Rich Text Format (*.rtf);;Office Open XML Document (*.docx);;OpenDocument Text (*.odt);;Text Documents (*.txt);;All Files (*)");
            if (!f.isEmpty())
                load(f);
        }));
        m->addAction(save);
        auto as = m->addMenu(icon("document-save-as"), "Save &as");
        for (const auto &t : {qMakePair("Rich Text document", "rtf"), qMakePair("Office Open XML document", "docx"), qMakePair("OpenDocument text", "odt"), qMakePair("Plain text document", "txt"), qMakePair("Web page", "html"), qMakePair("PDF document", "pdf")})
            connect(as->addAction(icon(QString(t.second) == "txt" ? "text-x-generic" : QString(t.second) == "pdf" ? "application-pdf" : QString(t.second) == "html" ? "text-html" : "x-office-document"), t.first), &QAction::triggered, this, [this, t] { saveAs(t.second); });
        addAction(act("Save as", {}, QKeySequence(Qt::Key_F12), [this] { saveAs("rtf"); }));
        m->addSeparator();
        auto pm = m->addMenu(icon("document-print"), "&Print");
        pm->addAction(act("Print", "document-print", QKeySequence::Print, [this] { print(); }));
        pm->addAction(act("Print preview", "document-print-preview", {}, [this] {
            QPrinter p(QPrinter::HighResolution);
            setup(p);
            QPrintPreviewDialog d(&p, this);
            connect(&d, &QPrintPreviewDialog::paintRequested, this, [this](QPrinter *q) { printTo(q); });
            d.exec();
        }));
        m->addAction(act("Page set&up", "document-page-setup", {}, [this] {
            QPrinter p(QPrinter::HighResolution);
            setup(p);
            if (QPageSetupDialog(&p, this).exec()) {
                page.size = p.pageLayout().fullRectPoints().size();
                page.margins = p.pageLayout().margins(QPageLayout::Point);
                layoutPage();
            }
        }));
        m->addSeparator();
        auto recent = m->addMenu(icon("document-open-recent"), "&Recent documents");
        connect(recent, &QMenu::aboutToShow, this, [this, recent] {
            recent->clear();
            for (const QString &f : App::config().readEntry("Recent", QStringList()))
                if (QFileInfo::exists(f))
                    connect(recent->addAction(QFileInfo(f).fileName().replace('&', "&&")), &QAction::triggered, this, [this, f] { if (maybeSave()) load(f); });
        });
        m->addAction(act("Abou&t WordPad", "help-about", {}, [this] { about(this); }));
        m->addAction(act("E&xit", "window-close", {}, [this] { close(); }));
    }
    static QIcon colorIcon(const QString &sign, const QColor &k)
    {
        const qreal d = qApp->devicePixelRatio();
        QPixmap x(QSize(16, 16) * d);
        x.setDevicePixelRatio(d);
        x.fill(Qt::transparent);
        QPainter p(&x);
        if (sign == "A") {
            QFont f("Noto Serif", 10, QFont::Bold);
            f.setPixelSize(13);
            p.setFont(f);
            p.setPen(QColor(0x2a4a78));
            p.drawText(QRect(0, -2, 16, 15), Qt::AlignCenter, "A");
        } else
            icon(sign).paint(&p, QRect(2, 0, 12, 12));
        p.fillRect(QRect(1, 12, 14, 4), k.isValid() ? k : QColor(Qt::white));
        return x;
    }
    QMenu *colorMenu(bool back)
    {
        auto m = new QMenu(this);
        const QList<QPair<QRgb, QString>> cs = back ? QList<QPair<QRgb, QString>>{{0xffff00, "Yellow"}, {0x00ff00, "Bright green"}, {0x00ffff, "Turquoise"}, {0xff00ff, "Pink"}, {0xffc000, "Orange"}, {0xc0c0c0, "Gray"}} : QList<QPair<QRgb, QString>>{{0x000000, "Black"}, {0x7f7f7f, "Gray"}, {0xc00000, "Dark red"}, {0xff0000, "Red"}, {0xffc000, "Orange"}, {0x00a000, "Green"}, {0x0070c0, "Blue"}, {0x002060, "Dark blue"}, {0x7030a0, "Purple"}};
        const auto set = [this, back](const QColor &k) {
            QTextCharFormat f;
            back ? f.setBackground(k) : f.setForeground(k);
            (back ? highlight : fontColor)->setIcon(colorIcon(back ? "draw-highlight" : "A", k));
            (back ? backColor : textColor) = k;
            merge(f);
        };
        for (const auto &x : cs) {
            QPixmap p(16, 16);
            p.fill(QColor::fromRgb(x.first));
            connect(m->addAction(QIcon(p), x.second), &QAction::triggered, this, [set, k = QColor::fromRgb(x.first)] { set(k); });
        }
        m->addSeparator();
        connect(m->addAction(back ? "No color" : "Automatic"), &QAction::triggered, this, [this, back] {
            QTextCursor k = cursor();
            const int a = k.selectionStart(), z = k.selectionEnd();
            for (QTextBlock b = doc->findBlock(a); b.isValid() && b.position() < z; b = b.next())
                for (auto it = b.begin(); !it.atEnd(); ++it) {
                    QTextCursor q(doc);
                    q.setPosition(qMax(a, it.fragment().position()));
                    q.setPosition(qMin(z, it.fragment().position() + it.fragment().length()), QTextCursor::KeepAnchor);
                    if (q.selectionEnd() <= q.selectionStart()) continue;
                    QTextCharFormat f = it.fragment().charFormat();
                    back ? f.clearBackground() : f.clearForeground();
                    q.setCharFormat(f);
                }
        });
        connect(m->addAction("More colors..."), &QAction::triggered, this, [this, set, back] {
            const QColor k = QColorDialog::getColor(back ? backColor : textColor, this);
            if (k.isValid())
                set(k);
        });
        return m;
    }
    void makeHome(RibbonPage *pg)
    {
        auto g = pg->addGroup("Clipboard", icon("edit-paste"));
        auto pm = new QMenu(this);
        pm->addAction(paste);
        pm->addAction(act("Paste as plain text", "text-x-generic", QKeySequence("Ctrl+Shift+V"), [this] { doPaste(1); }));
        g->addLarge(paste, pm);
        g->addSmall(cut), g->addSmall(copy);

        g = pg->addGroup("Font", icon("preferences-desktop-font"));
        family = new FontBox;
        family->setFixedWidth(150);
        family->setFocusPolicy(Qt::ClickFocus);
        size = new QComboBox;
        typeInto(size, false);
        size->setFixedWidth(56);
        for (int s : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72})
            size->addItem(QString::number(s));
        connect(family, &QFontComboBox::activated, this, [this] { QTextCharFormat f; f.setFontFamilies({family->currentFont().family()}); merge(f); });
        const auto setSize = [this](qreal s) { if (s >= 1 && s <= 1638) { QTextCharFormat f; f.setFontPointSize(s); merge(f); } };
        connect(size, &QComboBox::activated, this, [this, setSize] { setSize(size->currentText().toDouble()); });
        connect(size->lineEdit(), &QLineEdit::returnPressed, this, [this, setSize] { setSize(size->currentText().replace(',', '.').toDouble()); });
        const auto step = [this, setSize](int d) {
            static const QList<int> s = {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72, 96, 120, 160};
            const qreal now = size->currentText().toDouble();
            if (d > 0) { for (int v : s) if (v > now) return setSize(v); }
            else for (int i = s.size() - 1; i >= 0; i--) if (s[i] < now) return setSize(s[i]);
        };
        auto grow = act("Grow font", "format-font-size-more", QKeySequence("Ctrl+Shift+>"), [step] { step(1); }), shrink = act("Shrink font", "format-font-size-less", QKeySequence("Ctrl+Shift+<"), [step] { step(-1); });
        highlight = act("Text highlight color", {}, {}, [this] { QTextCharFormat f; f.setBackground(backColor); merge(f); });
        highlight->setIcon(colorIcon("draw-highlight", backColor));
        fontColor = act("Text color", {}, {}, [this] { QTextCharFormat f; f.setForeground(textColor); merge(f); });
        fontColor->setIcon(colorIcon("A", textColor));
        const auto b = [](QAction *a, QMenu *m = nullptr) { return static_cast<QWidget *>(RibbonGroup::button(a, m)); };
        g->addRows({{family, RibbonGroup::gap(), size, RibbonGroup::gap(), b(grow), b(shrink)}, {b(bold), b(italic), b(underline), b(strike), b(sub), b(super), b(highlight, colorMenu(true)), b(fontColor, colorMenu(false))}});

        g = pg->addGroup("Paragraph", icon("format-justify-left"));
        auto less = act("Decrease indent", "format-indent-less", {}, [this] { indent(-1); }), more = act("Increase indent", "format-indent-more", {}, [this] { indent(1); });
        auto bm = new QMenu(this);
        const QList<QPair<QString, QTextListFormat::Style>> styles = {{"Bullet", QTextListFormat::ListDisc}, {"Circle", QTextListFormat::ListCircle}, {"Square", QTextListFormat::ListSquare}, {"1. 2. 3.", QTextListFormat::ListDecimal}, {"a. b. c.", QTextListFormat::ListLowerAlpha}, {"A. B. C.", QTextListFormat::ListUpperAlpha}, {"i. ii. iii.", QTextListFormat::ListLowerRoman}, {"I. II. III.", QTextListFormat::ListUpperRoman}, {"None", QTextListFormat::ListStyleUndefined}};
        for (const auto &s : styles)
            connect(bm->addAction(s.first), &QAction::triggered, this, [this, s] { setList(s.second); });
        auto lm = new QMenu(this);
        for (int v : {100, 115, 150, 200})
            connect(lm->addAction(QString::number(v / 100., 'g', 3)), &QAction::triggered, this, [this, v] { QTextBlockFormat f; f.setLineHeight(v, QTextBlockFormat::ProportionalHeight); cursor().mergeBlockFormat(f); });
        lm->addSeparator();
        auto space = lm->addAction("Add 10pt space after paragraphs");
        space->setCheckable(true);
        connect(lm, &QMenu::aboutToShow, this, [this, space] { space->setChecked(cursor().blockFormat().bottomMargin() > 0); });
        connect(space, &QAction::triggered, this, [this](bool on) { QTextBlockFormat f; f.setBottomMargin(on ? 10 * 96 / 72. : 0); cursor().mergeBlockFormat(f); });
        auto spacing = new QAction(icon("format-line-spacing-normal"), "Line spacing", this);
        auto sb = RibbonGroup::button(spacing, lm);
        sb->setPopupMode(QToolButton::InstantPopup);
        g->addRows({{b(less), b(more), b(bulletAction, bm), sb}, {b(align[0]), b(align[1]), b(align[2]), b(align[3]), b(paragraphAction)}});

        g = pg->addGroup("Insert", icon("insert-image"));
        auto im = new QMenu(this);
        auto pic = act("Picture", "insert-image", {}, [this] {
            const QString f = QFileDialog::getOpenFileName(this, "Select Picture", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Pictures (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg)");
            if (!f.isEmpty())
                insertPicture(f);
        });
        im->addAction(pic);
        im->addAction(act("Resize picture", "transform-scale", {}, [this] { resizePicture(); }));
        g->addLarge(pic, im);
        if (hasProgram("lin09-paint"))
            g->addLarge(act("Paint drawing", "org.lin09.paint", QKeySequence("Ctrl+D"), [this] { paintDrawing(); }));
        g->addLarge(act("Date and time", "lin09-insert-date", {}, [this] { dateDialog(); }));
        g->addSmall(act("Hyperlink", "insert-link", QKeySequence("Ctrl+K"), [this] { linkDialog(); }));
        g->addSmall(act("Table", "table", {}, [this] { tableDialog(); }));

        g = pg->addGroup("Editing", icon("lin09-find"));
        g->addSmall(act("Find", "lin09-find", QKeySequence::Find, [this] { find(false); }));
        g->addSmall(act("Replace", "edit-find-replace", QKeySequence("Ctrl+H"), [this] { find(true); }));
        g->addSmall(act("Select all", "edit-select-all", {}, [this] { QTextCursor k = cursor(); k.select(QTextCursor::Document); text->setTextCursor(k); }));
        addAction(act("Find next", {}, QKeySequence(Qt::Key_F3), [this] { findNext(); }));
    }
    void makeView(RibbonPage *pg)
    {
        auto g = pg->addGroup("Zoom", icon("zoom-in"));
        g->addLarge(act("Zoom in", "zoom-in", QKeySequence::ZoomIn, [this] { setZoom(zoom + 10); }));
        g->addLarge(act("Zoom out", "zoom-out", QKeySequence::ZoomOut, [this] { setZoom(zoom - 10); }));
        g->addLarge(act("100%", "zoom-original", QKeySequence("Ctrl+0"), [this] { setZoom(100); }));
        g = pg->addGroup("Show or hide", icon("view-list-details"));
        auto box = new QWidget;
        auto v = new QVBoxLayout(box);
        v->setContentsMargins(4, 6, 6, 0);
        for (int i = 0; i < 2; i++) {
            auto k = new QCheckBox(i ? "Status bar" : "Ruler");
            k->setChecked(true);
            k->setFocusPolicy(Qt::NoFocus);
            connect(k, &QCheckBox::toggled, this, [this, i](bool on) { i ? statusBar()->setVisible(on) : ruler->setVisible(on); });
            v->addWidget(k);
        }
        g->addWidget(box);
        g = pg->addGroup("Settings", icon("configure"));
        auto wm = new QMenu(this);
        auto wg = new QActionGroup(wm);
        const char *w[] = {"No wrap", "Wrap to window", "Wrap to ruler"};
        for (int i = 0; i < 3; i++) {
            auto a = wm->addAction(w[i]);
            a->setCheckable(true), a->setChecked(i == 2);
            wg->addAction(a);
            connect(a, &QAction::triggered, this, [this, i] { wrapMode = i; layoutPage(); });
        }
        g->addLarge(new QAction(icon("text-wrap", "format-justify-left"), "Word wrap", this), wm, true);
        auto um = new QMenu(this);
        auto ug = new QActionGroup(um);
        for (bool cm : {false, true}) {
            auto a = um->addAction(cm ? "Centimeters" : "Inches");
            a->setCheckable(true);
            ug->addAction(a);
            connect(um, &QMenu::aboutToShow, a, [this, a, cm] { a->setChecked(ruler->cm == cm); });
            connect(a, &QAction::triggered, this, [this, cm] { ruler->cm = cm; ruler->update(); App::config().writeEntry("Centimeters", cm); });
        }
        g->addLarge(new QAction(icon("measure", "transform-scale"), "Measurement units", this), um, true);
    }

    void key(QKeyEvent *e, bool *done)
    {
        *done = true;
        if (e->matches(QKeySequence::Paste)) doPaste();
        else if (e->matches(QKeySequence::Copy)) doCopy();
        else if (e->matches(QKeySequence::Cut)) doCopy(), cursor().removeSelectedText();
        else if (e->matches(QKeySequence::Undo)) undo->trigger();
        else if (e->matches(QKeySequence::Redo)) redo->trigger();
        else if (e->matches(QKeySequence::SelectAll)) { QTextCursor k = cursor(); k.select(QTextCursor::Document); text->setTextCursor(k); }
        else if (e->key() == Qt::Key_PageDown || e->key() == Qt::Key_PageUp) {
            const int d = view->viewport()->height() * .9 * (e->key() == Qt::Key_PageDown ? 1 : -1);
            QTextCursor k = cursor();
            const QPointF p = doc->documentLayout()->blockBoundingRect(k.block()).topLeft() + QPointF(0, k.block().layout()->lineForTextPosition(k.positionInBlock()).y() + 5 + d * 100. / zoom);
            k.setPosition(qMax(0, doc->documentLayout()->hitTest(QPointF(p.x(), qBound(1., p.y(), doc->size().height() - 1)), Qt::FuzzyHit)), e->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            text->setTextCursor(k);
        } else if (e->key() == Qt::Key_Return && !e->modifiers() && cursor().currentList() && cursor().block().text().isEmpty())
            setList(QTextListFormat::ListStyleUndefined); // an empty point ends the list
        else if (e->key() == Qt::Key_Tab && cursor().currentList() && cursor().atBlockStart()) indent(1);
        else if (e->key() == Qt::Key_Backtab && cursor().currentList()) indent(-1);
        else
            *done = false;
    }
    void cursorMoved()
    {
        const QTextCursor k = cursor();
        const QTextCharFormat f = k.charFormat();
        bold->setChecked(f.fontWeight() >= QFont::DemiBold), italic->setChecked(f.fontItalic()), underline->setChecked(f.fontUnderline()), strike->setChecked(f.fontStrikeOut());
        sub->setChecked(f.verticalAlignment() == QTextCharFormat::AlignSubScript), super->setChecked(f.verticalAlignment() == QTextCharFormat::AlignSuperScript);
        const QSignalBlocker a(family), b(size);
        const QString fam = f.hasProperty(QTextFormat::FontFamilies) ? f.fontFamilies().toStringList().value(0) : doc->defaultFont().family();
        if (family->currentText() != fam) {
            family->setCurrentIndex(family->findText(fam));
            family->setEditText(fam);
        }
        size->setEditText(QString::number(f.fontPointSize() > 0 ? f.fontPointSize() : doc->defaultFont().pointSizeF()));
        const Qt::Alignment al = k.blockFormat().alignment() & Qt::AlignHorizontal_Mask;
        align[al == Qt::AlignHCenter ? 1 : al == Qt::AlignRight ? 2 : al == Qt::AlignJustify ? 3 : 0]->setChecked(true);
        bulletAction->setChecked(k.currentList());
        cut->setEnabled(k.hasSelection()), copy->setEnabled(k.hasSelection());
        const QTextBlockFormat bf = k.blockFormat();
        ruler->left = bf.leftMargin(), ruler->first = bf.textIndent(), ruler->right = bf.rightMargin();
        ruler->update();
        showCursor();
    }
    void setList(QTextListFormat::Style s)
    {
        QTextCursor k = cursor();
        k.beginEditBlock();
        if (s == QTextListFormat::ListStyleUndefined) {
            const int a = k.selectionStart(), z = k.selectionEnd();
            for (QTextBlock b = doc->findBlock(a); b.isValid() && b.position() <= z; b = b.next())
                if (QTextList *l = b.textList()) {
                    l->remove(b);
                    QTextCursor q(b);
                    QTextBlockFormat f = b.blockFormat();
                    f.setIndent(0);
                    q.setBlockFormat(f);
                }
        } else if (QTextList *l = k.currentList(); l && !k.hasSelection()) {
            QTextListFormat f = l->format();
            f.setStyle(s);
            l->setFormat(f);
        } else {
            QTextListFormat f;
            f.setStyle(s);
            k.createList(f);
        }
        k.endEditBlock();
        cursorMoved();
    }
    void indent(int d)
    {
        QTextCursor k = cursor();
        k.beginEditBlock();
        if (QTextList *l = k.currentList()) {
            QTextListFormat f = l->format();
            const int n = f.indent() + d;
            if (n < 1)
                setList(QTextListFormat::ListStyleUndefined);
            else {
                f.setIndent(n);
                if (f.style() >= QTextListFormat::ListSquare && f.style() <= QTextListFormat::ListDisc)
                    f.setStyle(n % 3 == 1 ? QTextListFormat::ListDisc : n % 3 == 2 ? QTextListFormat::ListCircle : QTextListFormat::ListSquare);
                k.createList(f);
            }
        } else {
            QTextBlockFormat f;
            f.setLeftMargin(qMax(0., k.blockFormat().leftMargin() + d * 48));
            k.mergeBlockFormat(f);
        }
        k.endEditBlock();
        cursorMoved();
    }

    void insertImage(const QImage &i)
    {
        if (i.isNull())
            return;
        const QString name = "paste-" + QString::number(QDateTime::currentMSecsSinceEpoch());
        doc->addResource(QTextDocument::ImageResource, QUrl(name), i);
        QTextImageFormat f;
        f.setName(name);
        const qreal max = qMax(50., text->textWidth() > 0 ? text->textWidth() : 600), k = qMin(1., max / i.width());
        f.setWidth(i.width() * k), f.setHeight(i.height() * k);
        cursor().insertImage(f);
        layoutPage();
    }
    void insertPicture(const QString &file)
    {
        QImageReader r(file);
        r.setAutoTransform(true);
        const QImage i = r.read();
        i.isNull() ? error(this, "WordPad", "WordPad cannot read this picture.", r.errorString()) : insertImage(i);
    }
    void resizePicture()
    {
        QTextCursor k = cursor();
        if (!k.charFormat().isImageFormat() && !k.atEnd()) k.movePosition(QTextCursor::NextCharacter);
        if (!k.charFormat().isImageFormat())
            return message(this, "WordPad", "Select a picture first.", "Click just behind the picture, then choose Resize picture.");
        QTextImageFormat f = k.charFormat().toImageFormat();
        Dialog d(this, "Resize");
        d.body()->addWidget(new QLabel("Size in percent of the current size:"));
        auto s = new QSpinBox;
        s->setRange(5, 1000), s->setValue(100), s->setSuffix(" %");
        d.body()->addWidget(s);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() == 0) {
            f.setWidth(f.width() * s->value() / 100), f.setHeight(f.height() * s->value() / 100);
            k.setPosition(k.position() - 1), k.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            k.setCharFormat(f);
        }
    }
    void paintDrawing()
    {
        QTemporaryFile t(QDir::tempPath() + "/drawing-XXXXXX.png");
        t.setAutoRemove(false);
        if (!t.open())
            return;
        QImage i(480, 300, QImage::Format_RGB32);
        i.fill(Qt::white);
        i.save(&t, "PNG");
        const QString f = t.fileName();
        t.close();
        auto p = processOf(this);
        connect(p, &QProcess::finished, this, [this, p, f, i] {
            const QImage n(f);
            if (!n.isNull() && n != i.convertToFormat(n.format()))
                insertImage(n);
            QFile::remove(f);
            p->deleteLater();
        });
        p->start("lin09-paint", {f});
    }
    void dateDialog()
    {
        Dialog d(this, "Date and Time");
        d.body()->addWidget(new QLabel("Available formats:"));
        auto l = new QListWidget;
        const QDateTime n = QDateTime::currentDateTime();
        const QLocale lo;
        l->addItems({lo.toString(n.date(), QLocale::ShortFormat), lo.toString(n.date(), QLocale::LongFormat), n.toString("yyyy-MM-dd"), n.toString("d MMMM yyyy"), n.toString("MMMM d, yyyy"), lo.toString(n.time(), QLocale::ShortFormat), n.toString("HH:mm:ss"), lo.toString(n, QLocale::ShortFormat), n.toString("yyyy-MM-dd HH:mm")});
        l->setCurrentRow(0);
        connect(l, &QListWidget::itemDoubleClicked, &d, [&d] { d.findChild<QPushButton *>()->click(); });
        d.body()->addWidget(l);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() == 0 && l->currentItem())
            cursor().insertText(l->currentItem()->text());
    }
    void linkDialog()
    {
        Dialog d(this, "Insert Hyperlink");
        auto f = new QFormLayout;
        auto t = new QLineEdit(cursor().selectedText()), u = new QLineEdit(cursor().charFormat().anchorHref());
        t->setMinimumWidth(280);
        u->setPlaceholderText("https://");
        f->addRow("Text to display:", t), f->addRow("Address:", u);
        d.body()->addLayout(f);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0 || u->text().trimmed().isEmpty())
            return;
        QTextCharFormat k = cursor().charFormat(), after = k;
        const QString a = u->text().trimmed();
        k.setAnchor(true), k.setAnchorHref(a.contains(':') ? a : "https://" + a), k.setForeground(QColor(0x0066cc)), k.setFontUnderline(true);
        QTextCursor q = cursor();
        q.insertText(t->text().isEmpty() ? a : t->text(), k);
        q.setCharFormat(after);
        text->setTextCursor(q);
    }
    void tableDialog()
    {
        Dialog d(this, "Insert Table");
        auto f = new QFormLayout;
        auto r = new QSpinBox, k = new QSpinBox;
        r->setRange(1, 200), k->setRange(1, 30), r->setValue(3), k->setValue(3);
        f->addRow("Number of columns:", k), f->addRow("Number of rows:", r);
        d.body()->addLayout(f);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        QTextTableFormat t;
        t.setCellSpacing(0), t.setCellPadding(5), t.setBorder(1), t.setBorderCollapse(true), t.setBorderStyle(QTextFrameFormat::BorderStyle_Solid), t.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        t.setColumnWidthConstraints(QList<QTextLength>(k->value(), QTextLength(QTextLength::PercentageLength, 100. / k->value())));
        QTextTable *n = cursor().insertTable(r->value(), k->value(), t);
        text->setTextCursor(n->cellAt(0, 0).firstCursorPosition());
    }
    void paragraphDialog()
    {
        const QTextBlockFormat now = cursor().blockFormat();
        const qreal u = ruler->cm ? 96 / 2.54 : 96;
        Dialog d(this, "Paragraph");
        auto f = new QFormLayout;
        QDoubleSpinBox *v[3];
        const qreal val[] = {now.leftMargin(), now.rightMargin(), now.textIndent()};
        const char *n[] = {"Left:", "Right:", "First line:"};
        f->addRow(new Heading("Indentation"));
        for (int i = 0; i < 3; i++) {
            v[i] = new QDoubleSpinBox;
            v[i]->setRange(i == 2 ? -20 : 0, 20), v[i]->setSingleStep(ruler->cm ? .5 : .25), v[i]->setSuffix(ruler->cm ? " cm" : "\""), v[i]->setValue(val[i] / u);
            f->addRow(n[i], v[i]);
        }
        f->addRow(new Heading("Spacing"));
        auto line = new QComboBox;
        for (int x : {100, 115, 150, 200})
            line->addItem(QString::number(x / 100., 'g', 3), x);
        line->setCurrentIndex(qMax(0, line->findData(qRound(now.lineHeight()))));
        auto before = new QDoubleSpinBox, after = new QDoubleSpinBox;
        for (auto s : {before, after})
            s->setRange(0, 200), s->setSuffix(" pt"), s->setDecimals(0);
        before->setValue(now.topMargin() * .75), after->setValue(now.bottomMargin() * .75);
        f->addRow("Line spacing:", line), f->addRow("Before:", before), f->addRow("After:", after);
        auto al = new QComboBox;
        al->addItems({"Left", "Center", "Right", "Justified"});
        for (int i = 0; i < 4; i++)
            if (align[i]->isChecked()) al->setCurrentIndex(i);
        f->addRow("Alignment:", al);
        d.body()->addLayout(f);
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() != 0)
            return;
        QTextBlockFormat b;
        b.setLeftMargin(v[0]->value() * u), b.setRightMargin(v[1]->value() * u), b.setTextIndent(v[2]->value() * u);
        b.setTopMargin(before->value() / .75), b.setBottomMargin(after->value() / .75);
        b.setLineHeight(line->currentData().toInt(), QTextBlockFormat::ProportionalHeight);
        b.setAlignment(QList<Qt::Alignment>{Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight, Qt::AlignJustify}[al->currentIndex()]);
        cursor().mergeBlockFormat(b);
        cursorMoved();
    }
    bool findNext()
    {
        if (needle.isEmpty())
            return find(false), false;
        QTextDocument::FindFlags f;
        f.setFlag(QTextDocument::FindCaseSensitively, matchCase), f.setFlag(QTextDocument::FindWholeWords, wholeWord);
        QTextCursor k = doc->find(needle, cursor(), f);
        if (k.isNull())
            k = doc->find(needle, 0, f);
        if (k.isNull()) {
            message(finder ? static_cast<QWidget *>(finder) : this, "WordPad", QString("WordPad has finished searching the document. \"%1\" was not found.").arg(needle));
            return false;
        }
        text->setTextCursor(k);
        cursorMoved();
        return true;
    }
    void find(bool replace)
    {
        delete finder;
        finder = new QDialog(this);
        finder->setWindowTitle(replace ? "Replace" : "Find");
        auto g = new QGridLayout(finder);
        const QString sel = cursor().selectedText();
        auto what = new QLineEdit(sel.isEmpty() || sel.contains(QChar(QChar::ParagraphSeparator)) ? needle : sel), with = new QLineEdit(substitute);
        what->setMinimumWidth(240);
        auto next = new QPushButton("&Find Next"), close = new QPushButton("Cancel"), one = new QPushButton("&Replace"), all = new QPushButton("Replace &All");
        auto word = new QCheckBox("Match &whole word only"), cs = new QCheckBox("Match &case");
        word->setChecked(wholeWord), cs->setChecked(matchCase);
        g->addWidget(new QLabel("Find what:"), 0, 0), g->addWidget(what, 0, 1), g->addWidget(next, 0, 2);
        if (replace)
            g->addWidget(new QLabel("Replace with:"), 1, 0), g->addWidget(with, 1, 1), g->addWidget(one, 1, 2), g->addWidget(all, 2, 2);
        else
            for (QWidget *w : {static_cast<QWidget *>(with), static_cast<QWidget *>(one), static_cast<QWidget *>(all)})
                w->setParent(finder), w->hide();
        g->addWidget(word, 2, 0, 1, 2), g->addWidget(cs, 3, 0, 1, 2), g->addWidget(close, 3, 2);
        next->setDefault(true);
        const auto take = [=, this] { needle = what->text(), substitute = with->text(), matchCase = cs->isChecked(), wholeWord = word->isChecked(); };
        connect(next, &QPushButton::clicked, finder, [=, this] { take(); if (!needle.isEmpty()) findNext(); });
        connect(close, &QPushButton::clicked, finder, &QDialog::close);
        connect(one, &QPushButton::clicked, finder, [=, this] {
            take();
            if (needle.isEmpty())
                return;
            if (cursor().selectedText().compare(needle, matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0) cursor().insertText(substitute);
            findNext();
        });
        connect(all, &QPushButton::clicked, finder, [=, this] {
            take();
            if (needle.isEmpty())
                return;
            QTextDocument::FindFlags f;
            f.setFlag(QTextDocument::FindCaseSensitively, matchCase), f.setFlag(QTextDocument::FindWholeWords, wholeWord);
            QTextCursor e(doc);
            e.beginEditBlock();
            int n = 0;
            for (QTextCursor k = doc->find(needle, 0, f); !k.isNull(); k = doc->find(needle, k, f), n++)
                k.insertText(substitute);
            e.endEditBlock();
            message(finder, "WordPad", QString("%1 replacements were made.").arg(n));
        });
        what->selectAll();
        finder->show();
        what->setFocus();
    }

    void setup(QPrinter &p)
    {
        p.setPageSize(QPageSize(page.size, QPageSize::Point, {}, QPageSize::FuzzyMatch));
        p.setPageMargins(page.margins, QPageLayout::Point);
        p.setDocName(name());
    }
    void printTo(QPrinter *p)
    {
        std::unique_ptr<QTextDocument> d(doc->clone());
        d->setDocumentMargin(0);
        d->documentLayout()->setPaintDevice(p);
        QTextDocument *raw = d.get();
        raw->setPageSize(p->pageLayout().paintRectPixels(p->resolution()).size());
        // lengths in the document are 96 per inch
        QPainter q(p);
        const qreal k = p->resolution() / 96.;
        raw->documentLayout()->setPaintDevice(nullptr);
        const QSizeF body = QSizeF(p->pageLayout().paintRectPixels(p->resolution()).size()) / k;
        raw->setPageSize(body);
        for (int i = 0; i < raw->pageCount(); i++) {
            if (i)
                p->newPage();
            q.save();
            q.scale(k, k);
            q.translate(0, -i * body.height());
            drawOnPaper(raw, &q, QRectF(0, i * body.height(), body.width(), body.height()));
            q.restore();
        }
    }
public:
    void print()
    {
        QPrinter p(QPrinter::HighResolution);
        setup(p);
        if (QPrintDialog(&p, this).exec() == QDialog::Accepted)
            printTo(&p);
    }

private:
    QString name() const { return path.isEmpty() ? "Document" : QFileInfo(path).fileName(); }
    QString folder(bool toSave = false) const { return folderFor(path, QStandardPaths::DocumentsLocation, toSave); }
    void title() { setWindowTitle((doc->isModified() ? "*" : "") + name() + " - WordPad"); }
    bool maybeSave()
    {
        if (!doc->isModified())
            return true;
        const Save r = askSave(this, name());
        return r == Save::Discard || (r == Save::Save && doSave());
    }
    bool doSave()
    {
        const auto type = QFileInfo(path).suffix().toLower();
        return path.isEmpty() ? saveAs("rtf") : canSaveTo(this, path) ? write(path) : saveAs(kinds().contains(type) ? type : "rtf");
    }
    static const QMap<QString, QString> &kinds()
    {
        static const QMap<QString, QString> k{{"rtf", "Rich Text Format (*.rtf)"}, {"docx", "Office Open XML Document (*.docx)"}, {"odt", "OpenDocument Text (*.odt)"}, {"txt", "Text Document (*.txt)"}, {"html", "Web Page (*.html)"}, {"pdf", "PDF Document (*.pdf)"}};
        return k;
    }
    bool saveAs(const QString &type)
    {
        QFileDialog d(this, "Save As", folder(true), QStringList(kinds().values()).join(";;"));
        d.setAcceptMode(QFileDialog::AcceptSave);
        d.selectNameFilter(kinds()[type]);
        d.setDefaultSuffix(type);
        d.selectFile((path.isEmpty() ? QString("Document") : QFileInfo(path).completeBaseName()) + "." + type);
        return d.exec() && !d.selectedFiles().isEmpty() && write(d.selectedFiles().constFirst());
    }
    bool write(const QString &f)
    {
        if (QFileInfo(f).suffix().toLower() == "pdf") {
            QPrinter p(QPrinter::HighResolution);
            setup(p);
            p.setOutputFormat(QPrinter::PdfFormat);
            p.setOutputFileName(f);
            printTo(&p);
            return true;
        }
        if (losesFormat(f) && f != path && ask(this, "WordPad", "You are about to save the document in a Text-Only format.", "This will remove all formatting. Are you sure you want to do this?", {"Yes", "No"}, 0, icon("dialog-warning")) != 0)
            return false;
        const QString e = writeFile(f, doc, page);
        if (!e.isEmpty()) {
            error(this, "WordPad", QString("%1 cannot be saved.").arg(QFileInfo(f).fileName()), e);
            return false;
        }
        path = f;
        doc->setModified(false);
        title();
        return true;
    }

    QGraphicsScene *scene;
    Text *text;
    QTextDocument *doc;
    View *view;
    Ruler *ruler;
    PageSetup page;
    QString path, needle, substitute;
    QAction *save, *undo, *redo, *cut, *copy, *paste, *bold, *italic, *underline, *strike, *sub, *super, *bulletAction, *paragraphAction, *highlight, *fontColor;
    QList<QAction *> align;
    QFontComboBox *family;
    QComboBox *size;
    QColor backColor{0xffff00}, textColor{0xff0000};
    QPointer<QDialog> finder;
    QLabel *zoomLabel;
    QSlider *zoomSlider;
    int zoom = 100, wrapMode = 2;
    bool matchCase = false, wholeWord = false, wrapToRuler = true;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"wordpad", "WordPad", "Writes letters and documents. Opens and saves Rich Text, Word (.docx) and OpenDocument (.odt) files."});
    const QStringList files = app.files(app.arguments().mid(1));
    auto w = new WordPad;
    w->show();
    if (!files.isEmpty())
        w->load(files.first());
    if (!files.isEmpty() && app.arguments().contains("--print")) // from the file manager
        QTimer::singleShot(300, w, [w] {
            w->print();
            w->close();
        });
    return app.exec();
}
#include "main.moc"
