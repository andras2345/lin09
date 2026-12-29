// SPDX-License-Identifier: GPL-2.0-or-later
// Notepad: plain text, nothing else
#include "dialogs.h"
#include "window.h"
#include "fonts.h"
#include <QActionGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QPageSetupDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QSpinBox>
#include <QStatusBar>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextBlock>
#include <QTimer>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

using namespace Lin09;

class Editor : public QPlainTextEdit
{
    Q_OBJECT
public:
    using QPlainTextEdit::QPlainTextEdit;
Q_SIGNALS:
    void zoom(int step);
    void dropped(const QString &file);

protected:
    void wheelEvent(QWheelEvent *e) override
    {
        if (e->modifiers() & Qt::ControlModifier)
            Q_EMIT zoom(e->angleDelta().y() > 0 ? 1 : -1);
        else
            QPlainTextEdit::wheelEvent(e);
    }
    bool canInsertFromMimeData(const QMimeData *m) const override { return m->hasUrls() || QPlainTextEdit::canInsertFromMimeData(m); }
    void insertFromMimeData(const QMimeData *m) override
    {
        if (m->hasUrls() && m->urls().constFirst().isLocalFile())
            Q_EMIT dropped(m->urls().constFirst().toLocalFile());
        else
            QPlainTextEdit::insertFromMimeData(m);
    }
};

class Notepad : public Window
{
    Q_OBJECT
public:
    enum Code { Utf8, Utf8Bom, Utf16Le, Utf16Be, Latin };
    Notepad()
    {
        edit = new Editor(this);
        edit->setFrameShape(QFrame::NoFrame);
        edit->setTabChangesFocus(false);
        setCentralWidget(edit);
        setAcceptDrops(true);
        KConfigGroup c = App::config();
        baseFont = c.readEntry("Font", [] {
            QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            f.setPointSizeF(QApplication::font().pointSizeF() + .5);
            return f;
        }());

        auto file = menuBar()->addMenu("&File");
        add(file, "&New", QKeySequence::New, [this] { if (maybeSave()) { edit->clear(); setFile({}); } });
        add(file, "New &Window", QKeySequence("Ctrl+Shift+N"), [] { run(QCoreApplication::applicationFilePath()); });
        add(file, "&Open...", QKeySequence::Open, [this] { if (maybeSave()) if (const QString f = QFileDialog::getOpenFileName(this, "Open", folder(), "Text Documents (*.txt);;All Files (*)"); !f.isEmpty()) load(f); });
        add(file, "&Save", QKeySequence::Save, [this] { save(); });
        add(file, "Save &As...", QKeySequence("Ctrl+Shift+S"), [this] { saveAs(); });
        file->addSeparator();
        add(file, "Page Set&up...", {}, [this] { QPageSetupDialog(printer(), this).exec(); });
        add(file, "&Print...", QKeySequence::Print, [this] { print(); });
        file->addSeparator();
        add(file, "E&xit", {}, [this] { close(); });

        auto e = menuBar()->addMenu("&Edit");
        auto undo = add(e, "&Undo", QKeySequence::Undo, [this] { edit->undo(); });
        auto redo = add(e, "&Redo", QKeySequence::Redo, [this] { edit->redo(); });
        e->addSeparator();
        auto cut = add(e, "Cu&t", QKeySequence::Cut, [this] { edit->cut(); });
        auto copy = add(e, "&Copy", QKeySequence::Copy, [this] { edit->copy(); });
        auto paste = add(e, "&Paste", QKeySequence::Paste, [this] { edit->paste(); });
        auto del = add(e, "De&lete", QKeySequence(Qt::Key_Delete), [this] { edit->textCursor().hasSelection() ? edit->textCursor().removeSelectedText() : edit->textCursor().deleteChar(); });
        e->addSeparator();
        auto find = add(e, "&Find...", QKeySequence::Find, [this] { showFind(false); });
        add(e, "Find &Next", QKeySequence(Qt::Key_F3), [this] { needle.isEmpty() ? showFind(false) : void(findNext(false)); });
        add(e, "Find Pre&vious", QKeySequence("Shift+F3"), [this] { needle.isEmpty() ? showFind(false) : void(findNext(true)); });
        add(e, "&Replace...", QKeySequence("Ctrl+H"), [this] { showFind(true); });
        add(e, "&Go To...", QKeySequence("Ctrl+G"), [this] { goTo(); });
        e->addSeparator();
        add(e, "Select &All", QKeySequence::SelectAll, [this] { edit->selectAll(); });
        add(e, "Time/&Date", QKeySequence(Qt::Key_F5), [this] { edit->insertPlainText(now()); });
        connect(e, &QMenu::aboutToShow, this, [=, this] {
            const bool sel = edit->textCursor().hasSelection(), any = !edit->document()->isEmpty();
            undo->setEnabled(edit->document()->isUndoAvailable()), redo->setEnabled(edit->document()->isRedoAvailable());
            cut->setEnabled(sel), copy->setEnabled(sel), del->setEnabled(sel), find->setEnabled(any), paste->setEnabled(edit->canPaste());
        });
        connect(e, &QMenu::aboutToHide, this, [=] { for (auto a : {undo, redo, cut, copy, del, find, paste}) a->setEnabled(true); });

        auto format = menuBar()->addMenu("F&ormat");
        wrap = add(format, "&Word Wrap", {}, [this] { setWrap(wrap->isChecked()); });
        wrap->setCheckable(true);
        add(format, "&Font...", {}, [this] {
            if (chooseFont(this, baseFont)) {
                App::config().writeEntry("Font", baseFont);
                applyFont();
            }
        });
        auto view = menuBar()->addMenu("&View");
        auto zoom = view->addMenu("&Zoom");
        add(zoom, "Zoom &In", QKeySequence::ZoomIn, [this] { setZoom(zoomPercent + 10); })->setShortcuts({QKeySequence::ZoomIn, QKeySequence("Ctrl+=")});
        add(zoom, "Zoom &Out", QKeySequence::ZoomOut, [this] { setZoom(zoomPercent - 10); });
        add(zoom, "&Restore Default Zoom", QKeySequence("Ctrl+0"), [this] { setZoom(100); });
        auto bar = add(view, "&Status Bar", {}, [this] {});
        bar->setCheckable(true);
        bar->setChecked(c.readEntry("StatusBar", true));
        connect(bar, &QAction::toggled, this, [this](bool on) { statusBar()->setVisible(on); App::config().writeEntry("StatusBar", on); });
        auto h = menuBar()->addMenu("&Help");
        add(h, "View &Help", QKeySequence(Qt::Key_F1), [] { help("notepad"); });
        h->addSeparator();
        add(h, "&About Notepad", {}, [this] { about(this); });

        for (QLabel **l : {&place, &zoomLabel, &ending, &codeLabel}) {
            *l = new QLabel(this);
            (*l)->setMinimumWidth(l == &place ? 150 : l == &codeLabel ? 110 : 70);
            statusBar()->addPermanentWidget(*l);
        }
        statusBar()->setVisible(bar->isChecked());
        setWrap(c.readEntry("WordWrap", false));
        wrap->setChecked(c.readEntry("WordWrap", false));
        applyFont();
        connect(edit, &Editor::cursorPositionChanged, this, &Notepad::updateStatus);
        connect(edit, &Editor::zoom, this, [this](int s) { setZoom(zoomPercent + s * 10); });
        connect(edit, &Editor::dropped, this, [this](const QString &f) { if (maybeSave()) load(f); });
        connect(edit->document(), &QTextDocument::modificationChanged, this, &Notepad::updateTitle);
        setFile({});
        setStartSize({720, 480});
    }

    bool load(const QString &f)
    {
        QFile in(f);
        if (!in.open(QFile::ReadOnly)) {
            if (!QFileInfo::exists(f)) {
                // as in Windows: a file that does not exist can be made
                const int r = ask(this, "Notepad", QString("Cannot find the %1 file.").arg(QFileInfo(f).fileName()), "Do you want to create a new file?", {"Yes", "No", "Cancel"}, 0, icon("dialog-warning"));
                if (r == 0) {
                    QFile made(f);
                    if (!made.open(QFile::WriteOnly)) {
                        error(this, "Notepad", QString("%1 cannot be created.").arg(QFileInfo(f).fileName()), made.errorString());
                        return false;
                    }
                    edit->clear();
                    setFile(f);
                }
                return r == 0;
            }
            error(this, "Notepad", QString("%1 cannot be opened.").arg(QFileInfo(f).fileName()), in.errorString());
            return false;
        }
        if (in.size() > 200 * 1024 * 1024) {
            error(this, "Notepad", "The file is too large for Notepad.", "Use another program to edit the file.");
            return false;
        }
        const QByteArray d = in.readAll();
        QString t;
        if (d.startsWith("\xEF\xBB\xBF"))
            code = Utf8Bom, t = QString::fromUtf8(d.mid(3));
        else if (d.startsWith("\xFF\xFE"))
            code = Utf16Le, t = QStringDecoder(QStringDecoder::Utf16LE)(d.mid(2));
        else if (d.startsWith("\xFE\xFF"))
            code = Utf16Be, t = QStringDecoder(QStringDecoder::Utf16BE)(d.mid(2));
        else {
            QStringDecoder dec(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
            t = dec(d);
            code = Utf8;
            if (dec.hasError())
                code = Latin, t = QString::fromLatin1(d);
        }
        crlf = t.contains("\r\n");
        t.replace("\r\n", "\n").replace('\r', '\n').replace(QChar(0), QChar(0x2400));
        edit->setPlainText(t);
        setFile(f);
        if (t.startsWith(".LOG\n")) { // a diary: every opening begins a new entry
            edit->moveCursor(QTextCursor::End);
            edit->insertPlainText("\n" + now() + "\n");
            edit->ensureCursorVisible();
        }
        return true;
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (!maybeSave())
            return e->ignore();
        Window::closeEvent(e);
    }
    void dragEnterEvent(QDragEnterEvent *e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent *e) override { if (e->mimeData()->hasUrls() && maybeSave()) load(e->mimeData()->urls().constFirst().toLocalFile()); }

private:
    static QString now() { return QLocale().toString(QTime::currentTime(), QLocale::ShortFormat) + " " + dateText(QDate::currentDate()); }
    QAction *add(QMenu *m, const QString &text, const QKeySequence &key, std::function<void()> f)
    {
        auto a = m->addAction(text);
        a->setShortcut(key);
        connect(a, &QAction::triggered, this, [f] { f(); });
        return a;
    }
    QString name() const { return path.isEmpty() ? "Untitled" : QFileInfo(path).fileName(); }
    QString folder(bool toSave = false) const { return folderFor(path, QStandardPaths::DocumentsLocation, toSave); }
    void setFile(const QString &f)
    {
        path = f;
        if (f.isEmpty())
            code = Utf8, crlf = false;
        edit->document()->setModified(false);
        updateTitle();
        updateStatus();
    }
    void updateTitle()
    {
        setWindowFilePath(path);
        setWindowTitle((edit->document()->isModified() ? "*" : "") + name() + " - Notepad");
    }
    void updateStatus()
    {
        const QTextCursor c = edit->textCursor();
        place->setText(QString("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
        zoomLabel->setText(QString("%1%").arg(zoomPercent));
        ending->setText(crlf ? "Windows (CRLF)" : "Unix (LF)");
        codeLabel->setText(QStringList{"UTF-8", "UTF-8 with BOM", "UTF-16 LE", "UTF-16 BE", "ANSI"}[code]);
    }
    void setWrap(bool on)
    {
        edit->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
        edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        edit->setHorizontalScrollBarPolicy(on ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAlwaysOn);
        App::config().writeEntry("WordWrap", on);
    }
    void setZoom(int percent)
    {
        zoomPercent = qBound(10, percent, 500);
        applyFont();
        updateStatus();
    }
    void applyFont()
    {
        QFont f = baseFont;
        f.setPointSizeF(qMax(1.0, baseFont.pointSizeF() * zoomPercent / 100));
        edit->setFont(f);
        edit->setTabStopDistance(8 * QFontMetricsF(f).horizontalAdvance(' '));
    }
    bool maybeSave()
    {
        if (!edit->document()->isModified())
            return true;
        const Save r = askSave(this, path.isEmpty() ? "Untitled" : path);
        return r == Save::Discard || (r == Save::Save && save());
    }
    bool save() { return path.isEmpty() || !canSaveTo(this, path) ? saveAs() : write(path); }
    bool saveAs()
    {
        QFileDialog d(this, "Save As", folder(true), "Text Documents (*.txt);;All Files (*)");
        d.setAcceptMode(QFileDialog::AcceptSave);
        d.setDefaultSuffix("txt");
        d.selectFile(path.isEmpty() ? "Untitled.txt" : QFileInfo(path).fileName());
        return d.exec() && !d.selectedFiles().isEmpty() && write(d.selectedFiles().constFirst());
    }
    bool write(const QString &f)
    {
        QString t = edit->toPlainText();
        if (crlf)
            t.replace("\n", "\r\n");
        QByteArray d;
        if (code == Latin) {
            QStringEncoder enc(QStringEncoder::Latin1);
            d = enc(t);
            if (enc.hasError())
                code = Utf8;
        }
        switch (code) {
        case Utf8: d = t.toUtf8(); break;
        case Utf8Bom: d = "\xEF\xBB\xBF" + t.toUtf8(); break;
        case Utf16Le: d = QByteArray("\xFF\xFE") + QByteArray(QStringEncoder(QStringEncoder::Utf16LE)(t)); break;
        case Utf16Be: d = QByteArray("\xFE\xFF") + QByteArray(QStringEncoder(QStringEncoder::Utf16BE)(t)); break;
        case Latin: break;
        }
        QSaveFile out(f);
        out.setDirectWriteFallback(true);
        if (!out.open(QFile::WriteOnly) || out.write(d) != d.size() || !out.commit()) {
            error(this, "Notepad", QString("%1 cannot be saved.").arg(QFileInfo(f).fileName()), out.errorString());
            return false;
        }
        path = f;
        edit->document()->setModified(false);
        updateTitle();
        updateStatus();
        return true;
    }
    QPrinter *printer()
    {
        static QPrinter *p = nullptr;
        if (!p) {
            p = new QPrinter(QPrinter::HighResolution);
            p->setPageMargins(QMarginsF(20, 25, 20, 25), QPageLayout::Millimeter);
        }
        return p;
    }
public:
    void print()
    {
        printer()->setDocName(name());
        QPrintDialog d(printer(), this);
        if (edit->textCursor().hasSelection())
            d.setOption(QAbstractPrintDialog::PrintSelection);
        if (d.exec() != QDialog::Accepted)
            return;
        // file name at the top, page number at the bottom, as in Windows
        QTextDocument doc;
        doc.setDefaultFont(baseFont);
        doc.setPlainText(d.testOption(QAbstractPrintDialog::PrintSelection) && printer()->printRange() == QPrinter::Selection ? edit->textCursor().selection().toPlainText() : edit->toPlainText());
        QPainter p(printer());
        const QRectF page = QRectF(printer()->pageLayout().paintRectPixels(printer()->resolution())).translated(-printer()->pageLayout().paintRectPixels(printer()->resolution()).topLeft());
        doc.documentLayout()->setPaintDevice(printer());
        const QFontMetricsF fm(baseFont, printer());
        const QSizeF body(page.width(), page.height() - fm.height() * 5);
        doc.setPageSize(body);
        for (int i = 0; i < doc.pageCount(); i++) {
            if (i)
                printer()->newPage();
            p.setFont(baseFont);
            p.drawText(QRectF(0, 0, page.width(), fm.height()), Qt::AlignCenter, name());
            p.drawText(QRectF(0, page.height() - fm.height(), page.width(), fm.height()), Qt::AlignCenter, QString("Page %1").arg(i + 1));
            p.save();
            p.translate(0, fm.height() * 2.5 - i * body.height());
            drawOnPaper(&doc, &p, QRectF(0, i * body.height(), body.width(), body.height()));
            p.restore();
        }
    }

private:
    bool findNext(bool back)
    {
        QTextDocument::FindFlags f;
        f.setFlag(QTextDocument::FindBackward, back);
        f.setFlag(QTextDocument::FindCaseSensitively, matchCase);
        if (edit->find(needle, f))
            return true;
        if (wrapAround) {
            const QTextCursor old = edit->textCursor();
            edit->moveCursor(back ? QTextCursor::End : QTextCursor::Start);
            if (edit->find(needle, f))
                return true;
            edit->setTextCursor(old);
        }
        message(finder && finder->isVisible() ? static_cast<QWidget *>(finder) : this, "Notepad", QString("Cannot find \"%1\"").arg(needle));
        return false;
    }
    void showFind(bool replace)
    {
        delete finder;
        finder = new QDialog(this);
        finder->setWindowTitle(replace ? "Replace" : "Find");
        auto g = new QGridLayout(finder);
        auto what = new QLineEdit(edit->textCursor().hasSelection() && !edit->textCursor().selectedText().contains(QChar(0x2029)) ? edit->textCursor().selectedText() : needle);
        auto with = new QLineEdit(substitute);
        auto next = new QPushButton("&Find Next"), close = new QPushButton("Cancel");
        g->addWidget(new QLabel("Fi&nd what:"), 0, 0), g->addWidget(what, 0, 1), g->addWidget(next, 0, 2);
        static_cast<QLabel *>(g->itemAtPosition(0, 0)->widget())->setBuddy(what);
        what->setMinimumWidth(240);
        next->setDefault(true);
        auto cs = new QCheckBox("Match &case"), wa = new QCheckBox("Wrap ar&ound");
        cs->setChecked(matchCase), wa->setChecked(wrapAround);
        auto up = new QRadioButton("&Up"), down = new QRadioButton("&Down");
        down->setChecked(true);
        const auto take = [=, this] { needle = what->text(), substitute = with->text(), matchCase = cs->isChecked(), wrapAround = wa->isChecked(); };
        const auto enable = [=] { next->setEnabled(!what->text().isEmpty()); };
        connect(what, &QLineEdit::textChanged, finder, enable);
        enable();
        connect(next, &QPushButton::clicked, finder, [=, this] { take(); findNext(up->isChecked()); });
        connect(close, &QPushButton::clicked, finder, &QDialog::close);
        if (replace) {
            auto one = new QPushButton("&Replace"), all = new QPushButton("Replace &All");
            auto text = new QLabel("Re&place with:");
            text->setBuddy(with);
            g->addWidget(text, 1, 0), g->addWidget(with, 1, 1), g->addWidget(one, 1, 2), g->addWidget(all, 2, 2), g->addWidget(close, 3, 2);
            g->addWidget(cs, 2, 0, 1, 2), g->addWidget(wa, 3, 0, 1, 2);
            up->hide(), down->hide();
            up->setParent(finder), down->setParent(finder);
            QWidget::setTabOrder({what, with, cs, wa, next, one, all, close});
            const auto same = [this] { return !edit->textCursor().selectedText().isEmpty() && edit->textCursor().selectedText().compare(needle, matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0; };
            connect(one, &QPushButton::clicked, finder, [=, this] {
                take();
                if (same())
                    edit->textCursor().insertText(substitute);
                findNext(false);
            });
            connect(all, &QPushButton::clicked, finder, [=, this] {
                take();
                if (needle.isEmpty())
                    return;
                QTextCursor c(edit->document());
                c.beginEditBlock();
                QTextDocument::FindFlags f;
                f.setFlag(QTextDocument::FindCaseSensitively, matchCase);
                for (QTextCursor hit = edit->document()->find(needle, 0, f); !hit.isNull(); hit = edit->document()->find(needle, hit, f))
                    hit.insertText(substitute);
                c.endEditBlock();
            });
        } else {
            g->addWidget(close, 1, 2);
            auto v = new QVBoxLayout;
            v->addWidget(cs), v->addWidget(wa);
            g->addLayout(v, 1, 0, 2, 1);
            auto box = new QGroupBox("Direction");
            auto h = new QHBoxLayout(box);
            h->addWidget(up), h->addWidget(down);
            g->addWidget(box, 1, 1, 2, 1, Qt::AlignRight);
        }
        what->selectAll();
        finder->show();
        what->setFocus();
    }
    void goTo()
    {
        Dialog d(this, "Go To Line");
        d.body()->addWidget(new QLabel("Line number:"));
        auto n = new QSpinBox;
        n->setRange(1, edit->document()->blockCount());
        n->setValue(edit->textCursor().blockNumber() + 1);
        n->selectAll();
        d.body()->addWidget(n);
        d.addButton("Go To", true), d.addButton("Cancel");
        n->setFocus();
        if (d.choose() == 0)
            edit->setTextCursor(QTextCursor(edit->document()->findBlockByNumber(n->value() - 1)));
    }

    Editor *edit;
    QAction *wrap;
    QLabel *place, *zoomLabel, *ending, *codeLabel;
    QPointer<QDialog> finder;
    QString path, needle, substitute;
    QFont baseFont;
    int zoomPercent = 100, code = Utf8;
    bool crlf = false, matchCase = false, wrapAround = true;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"notepad", "Notepad", "Creates and edits text files."});
    const QStringList files = app.files(app.arguments().mid(1));
    auto w = new Notepad;
    w->show();
    if (!files.isEmpty())
        w->load(files.first());
    if (!files.isEmpty() && app.arguments().contains("--print")) // from the file manager
        QTimer::singleShot(300, w, [w] {
            w->print();
            w->close();
        });
    for (int i = 1; i < files.size(); i++)
        run(QCoreApplication::applicationFilePath(), {files[i]});
    return app.exec();
}
#include "main.moc"
