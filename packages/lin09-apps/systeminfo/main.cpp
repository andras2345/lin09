// SPDX-License-Identifier: GPL-2.0-or-later
// System Information: everything about this computer in one window, after "msinfo32"
#include "data.h"
#include "app.h"
#include "dialogs.h"
#include "widgets.h"
#include "window.h"
#include <QAbstractTextDocumentLayout>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMenuBar>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QTextDocument>
#include <QThread>
#include <QTreeWidget>

using namespace Lin09;

class MainWindow : public Window
{
public:
    MainWindow()
    {
        setWindowTitle("System Information");
        auto *split = new QSplitter;
        m_topics = new QTreeWidget;
        m_topics->setHeaderHidden(true);
        m_topics->setMinimumWidth(150);
        m_list = new QTreeWidget;
        m_list->setRootIsDecorated(false);
        m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_list->setUniformRowHeights(true);
        split->addWidget(m_topics), split->addWidget(m_list);
        split->setStretchFactor(1, 1);
        split->setSizes({230, 640});
        split->setChildrenCollapsible(false);

        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(split, 1);
        m_foot = new QWidget;
        auto *g = new QGridLayout(m_foot);
        g->setContentsMargins(10, 8, 10, 8);
        g->setHorizontalSpacing(8);
        m_what = new QLineEdit;
        auto *l = label("Fi&nd what:", 1, {}, false);
        l->setBuddy(m_what);
        auto *find = new QPushButton("Fin&d"), *close = new QPushButton("&Close Find");
        find->setEnabled(false);
        m_here = new QCheckBox("&Search selected category only"), m_names = new QCheckBox("Sea&rch category names only");
        g->addWidget(l, 0, 0), g->addWidget(m_what, 0, 1, 1, 2), g->addWidget(find, 0, 3), g->addWidget(close, 0, 4);
        g->addWidget(m_here, 1, 1), g->addWidget(m_names, 1, 2);
        g->setColumnStretch(2, 1);
        v->addWidget(m_foot);
        setCentralWidget(w);
        connect(m_what, &QLineEdit::textChanged, find, [this, find](const QString &t) { find->setEnabled(!t.trimmed().isEmpty()), m_found = {}; });
        connect(m_what, &QLineEdit::returnPressed, this, &MainWindow::search);
        connect(find, &QPushButton::clicked, this, &MainWindow::search);
        connect(close, &QPushButton::clicked, m_foot, &QWidget::hide);

        QList<QTreeWidgetItem *> up{nullptr, nullptr, nullptr};
        for (int i = 0; i < topics().size(); ++i) {
            const auto &t = topics()[i];
            auto *x = t.level ? new QTreeWidgetItem(up[t.level - 1], {t.name}) : new QTreeWidgetItem(m_topics, {t.name});
            x->setData(0, Qt::UserRole, i);
            up[t.level] = x;
            m_items << x;
        }
        up[0]->setExpanded(true);
        connect(m_topics, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) { showTopic(i ? i->data(0, Qt::UserRole).toInt() : 0); });

        auto *m = menuBar()->addMenu("&File");
        m->addAction("&Export...", this, &MainWindow::save);
        m->addAction("&Print...", QKeySequence::Print, this, &MainWindow::print);
        m->addSeparator();
        m->addAction("E&xit", this, &QWidget::close);
        m = menuBar()->addMenu("&Edit");
        m->addAction("&Copy", QKeySequence::Copy, this, [this] { QGuiApplication::clipboard()->setText(textOf(m_list->selectedItems())); });
        m->addAction("Select &All", QKeySequence::SelectAll, m_list, &QTreeWidget::selectAll);
        m->addSeparator();
        m->addAction("&Find...", QKeySequence::Find, this, [this] { m_foot->show(), m_what->setFocus(), m_what->selectAll(); });
        m = menuBar()->addMenu("&View");
        m->addAction("&Refresh", QKeySequence::Refresh, this, [this] { m_pages.clear(), showTopic(m_at); });
        m = menuBar()->addMenu("&Help");
        m->addAction("&View Help", QKeySequence::HelpContents, this, [] { help("system"); });
        setStartSize({900, 600});
        open(0);
    }
    void openTopic(const QString &id)
    {
        for (int i = 0; i < topics().size(); ++i)
            if (!id.isEmpty() && topics()[i].id == id)
                return open(i);
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        for (auto *t : std::as_const(m_threads)) // they only read
            t->wait(9000);
        Window::closeEvent(e);
    }

private:
    void open(int topic)
    {
        for (auto *p = m_items[topic]->parent(); p; p = p->parent())
            p->setExpanded(true);
        m_topics->setCurrentItem(m_items[topic]);
        m_topics->scrollToItem(m_items[topic]);
    }
    /// Runs @p then when the facts of this topic are known
    void need(int topic, std::function<void()> then)
    {
        if (m_pages.contains(topic) || !topics()[topic].look)
            return then();
        m_waiting[topic] << then;
        if (m_waiting[topic].size() > 1)
            return;
        const auto page = std::make_shared<Page>();
        auto *t = QThread::create([page, topic] { *page = topics()[topic].look(); });
        m_threads << t;
        connect(t, &QThread::finished, this, [this, t, page, topic] {
            m_threads.removeOne(t);
            t->deleteLater();
            m_pages[topic] = *page;
            for (const auto &f : m_waiting.take(topic))
                f();
        });
        t->start();
    }
    void showTopic(int topic)
    {
        m_at = topic;
        m_list->clear();
        if (!topics()[topic].look) {
            m_list->setHeaderLabels({"Item", "Value"});
            return;
        }
        if (!m_pages.contains(topic)) {
            m_list->setHeaderLabels({"Item", "Value"});
            new QTreeWidgetItem(m_list, {"Refreshing System Information..."});
            m_list->topLevelItem(0)->setFirstColumnSpanned(true);
        }
        need(topic, [this, topic] {
            if (m_at != topic)
                return;
            const auto &p = m_pages[topic];
            m_list->clear();
            m_list->setColumnCount(p.columns.size());
            m_list->setHeaderLabels(p.columns);
            for (const auto &r : p.rows)
                new QTreeWidgetItem(m_list, r);
            for (int c = 0; c + 1 < p.columns.size(); ++c) {
                m_list->resizeColumnToContents(c);
                m_list->header()->resizeSection(c, qBound(110, m_list->header()->sectionSize(c) + 16, 330));
            }
            if (p.rows.isEmpty())
                (new QTreeWidgetItem(m_list, {"There is nothing to show here."}))->setFirstColumnSpanned(true);
        });
    }

    void search()
    {
        const auto words = m_what->text().trimmed();
        if (words.isEmpty())
            return;
        // from the row after the last one that was found
        if (m_found.first < 0)
            m_found = {m_at, -1};
        step(words, m_here->isChecked() ? 1 : topics().size() + 1);
    }
    void step(const QString &words, int left)
    {
        const int topic = m_found.first;
        const auto next = [this, words, left] {
            if (left <= 1 || m_here->isChecked()) {
                m_found = {-1, -1};
                return message(this, "System Information", "System Information has finished searching", "No more matching items were found.");
            }
            m_found = {(m_found.first + 1) % topics().size(), -1};
            if (topics()[m_found.first].name.contains(words, Qt::CaseInsensitive))
                return open(m_found.first);
            step(words, left - 1);
        };
        if (m_names->isChecked())
            return next();
        need(topic, [this, topic, words, next] {
            const auto &rows = m_pages[topic].rows;
            for (int r = m_found.second + 1; r < rows.size(); ++r)
                if (rows[r].join('\n').contains(words, Qt::CaseInsensitive)) {
                    m_found = {topic, r};
                    open(topic);
                    if (auto *i = m_list->topLevelItem(r))
                        m_list->setCurrentItem(i), m_list->scrollToItem(i, QAbstractItemView::PositionAtCenter);
                    return;
                }
            next();
        });
    }

    static QString textOf(const QList<QTreeWidgetItem *> &rows)
    {
        QString t;
        for (const auto *i : rows) {
            QStringList l;
            for (int c = 0; c < i->columnCount(); ++c)
                l << i->text(c);
            t += l.join('\t') + '\n';
        }
        return t;
    }
    /// All topics as text, or as a page for the printer
    void everything(std::function<void(bool paper, const QString &)> then, bool paper)
    {
        QApplication::setOverrideCursor(Qt::BusyCursor);
        const auto left = std::make_shared<int>(topics().size());
        for (int i = 0; i < topics().size(); ++i)
            need(i, [this, left, then, paper] {
                if (--*left)
                    return;
                QApplication::restoreOverrideCursor();
                QString t = paper ? "<h2>System Information</h2><p>" + dateText(QDateTime::currentDateTime()) + "</p>" : "System Information report written at: " + dateText(QDateTime::currentDateTime()) + "\nSystem Name: " + QSysInfo::machineHostName() + "\n\n";
                for (int i = 0; i < topics().size(); ++i) {
                    const auto &p = m_pages.value(i);
                    if (p.rows.isEmpty())
                        continue;
                    if (paper) {
                        t += "<h3>" + topics()[i].name + "</h3><table cellspacing=0 cellpadding=2 width='100%'><tr><th align=left>" + p.columns.join("</th><th align=left>") + "</th></tr>";
                        for (const auto &r : p.rows) {
                            t += "<tr>";
                            for (const auto &c : r)
                                t += "<td>" + c.toHtmlEscaped() + "</td>";
                            t += "</tr>";
                        }
                        t += "</table>";
                    } else {
                        t += '[' + topics()[i].name + "]\n\n" + p.columns.join('\t') + '\n';
                        for (const auto &r : p.rows)
                            t += r.join('\t') + '\n';
                        t += '\n';
                    }
                }
                then(paper, t);
            });
    }
    void save()
    {
        auto name = QFileDialog::getSaveFileName(this, "Export As", QDir::homePath() + "/System Information.txt", "Text File (*.txt)");
        if (name.isEmpty())
            return;
        everything([this, name](bool, const QString &t) {
            QSaveFile f(name);
            if (!f.open(QIODevice::WriteOnly) || f.write(t.toUtf8()) < 0 || !f.commit())
                error(this, "System Information", "The file could not be saved", f.errorString());
        }, false);
    }
    void print()
    {
        const auto printer = std::make_shared<QPrinter>(QPrinter::HighResolution);
        QPrintDialog d(printer.get(), this);
        d.setWindowTitle("Print");
        if (d.exec() != QDialog::Accepted)
            return;
        everything([printer](bool, const QString &html) {
            QTextDocument doc;
            doc.setDefaultFont(QFont(QApplication::font().family(), 8));
            doc.documentLayout()->setPaintDevice(printer.get());
            const QRectF paper(QPointF(), QSizeF(printer->pageRect(QPrinter::DevicePixel).size()));
            doc.setPageSize(paper.size());
            doc.setHtml(html);
            QPainter p(printer.get());
            for (int i = 0; i < doc.pageCount(); ++i) {
                if (i)
                    printer->newPage();
                p.save();
                p.translate(0, -i * paper.height());
                drawOnPaper(&doc, &p, paper.translated(0, i * paper.height()));
                p.restore();
            }
        }, true);
    }

    QTreeWidget *m_topics, *m_list;
    QList<QTreeWidgetItem *> m_items;
    QWidget *m_foot;
    QLineEdit *m_what;
    QCheckBox *m_here, *m_names;
    int m_at = 0;
    std::pair<int, int> m_found{-1, -1}; ///< topic and row
    QHash<int, Page> m_pages;
    QHash<int, QList<std::function<void()>>> m_waiting;
    QList<QThread *> m_threads;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"systeminfo", "System Information", "Shows details of all parts of this computer.", true});
    auto *w = new MainWindow; // it is deleted when it is closed
    const auto show = [w](const QStringList &a) {
        w->openTopic(a.value(0));
        w->show();
        w->raise();
        w->activateWindow();
    };
    show(app.arguments().mid(1));
    QObject::connect(&app, &App::started, w, [show](const QStringList &a) { show(a); });
    return app.exec();
}
