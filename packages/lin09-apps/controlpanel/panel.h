// SPDX-License-Identifier: GPL-2.0-or-later
// The window of the Control Panel and the pages in it
#pragma once
#include "catalog.h"
#include "dialogs.h"
#include "system.h"
#include "widgets.h"
#include "window.h"
#include <QPointer>

class KCModule;
class QScrollArea;
class QGridLayout;
class QVBoxLayout;
class Panel;

/// Links side by side, with thin lines between them
class Flow : public QWidget
{
public:
    explicit Flow(bool lines = false, QWidget *parent = nullptr);
    void add(QWidget *w);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return lay(w, false); }
    QSize sizeHint() const override { return {420, heightForWidth(420)}; }
    QSize minimumSizeHint() const override { return {120, 18}; }

protected:
    void resizeEvent(QResizeEvent *) override { lay(width(), true); }
    void paintEvent(QPaintEvent *) override;

private:
    int lay(int width, bool move) const;
    QList<QWidget *> m_list;
    bool m_lines;
};

/// What is shown right of the blue pane
class PageView : public QWidget
{
    Q_OBJECT
public:
    explicit PageView(Panel *panel);
    virtual bool leave() { return true; } ///< false: the user wants to stay
    virtual void refresh() {}
    virtual void filter(const QString &) {} ///< words in the search box, when "search" is set
    QList<Task> left;   ///< more links for the pane at the left
    QString search;     ///< "Search Programs and Features": the search box looks through this page
    bool pane = true;
    bool tabs = true;   ///< false: the pane shows only the links in "left", not the other pages of the same item

protected:
    Panel *m_panel;
};

/// A page made of headings, texts and links
class Sheet : public PageView
{
    Q_OBJECT
public:
    explicit Sheet(Panel *panel, const QString &title = {}, const QString &text = {});
    QVBoxLayout *body() const { return m_body; }
    QLabel *text(const QString &t, qreal factor = 1);
    void section(const QString &t);              ///< blue words with a line
    QLabel *fact(const QString &name, const QString &value); ///< name and value under the last section
    void factRow(const QString &name, QWidget *w);
    Lin09::Link *link(const QString &t, const QString &target, const QIcon &icon = {});
    Lin09::Link *action(const QString &t, std::function<void()> f, const QIcon &icon = {});
    void bigLink(const QString &title, const QString &text, const QIcon &icon, std::function<void()> f); ///< picture, title, explanation
    void bigLink(const QString &title, const QString &text, const QString &icon, const QString &target);
    void add(QWidget *w, int indent = 0, Qt::Alignment side = {});
    void add(QLayout *l);
    void gap(int px) { endFacts(), addGap(px); }
    void stretch();
    void clear();                                ///< takes everything away except the title
    QWidget *foot();                             ///< a grey strip at the bottom; has a QHBoxLayout
    std::function<void(const QString &words)> onFilter; ///< for the search box, when "search" is set
    void filter(const QString &words) override { if (onFilter) onFilter(words); }

private:
    void endFacts() { m_facts = nullptr; }
    void addGap(int px);
    QScrollArea *m_area;
    QVBoxLayout *m_body;
    QGridLayout *m_facts = nullptr;
    QWidget *m_foot = nullptr;
    int m_keep = 0;
};

/// A picture, a green title that leads to a page, and links to its tasks
QWidget *block(Panel *panel, const QString &pic, int px, const QString &name, const QString &target, const QList<Task> &tasks, bool under);

class Panel : public Lin09::Window
{
    Q_OBJECT
public:
    Panel();
    void go(const QString &target, bool newOne = true);
    void step(int by);
    void reload() { if (m_page && m_page->leave()) load(at()); }
    QString at() const { return m_history.value(m_at); }
    static void start(const QString &command); ///< a program with its arguments
    static bool isPage(const QString &target);
    static QString resolved(QString target); ///< names of KDE's modules and of windows of their own become the page or the program ("run:...")

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    void load(const QString &target);
    void crumbs(const QString &target);
    PageView *make(const QString &target);
    void fillPane(const QString &target);
    QStringList m_history;
    int m_at = -1;
    Lin09::OrbButton *m_back, *m_forward;
    Lin09::AddressBar *m_address;
    Lin09::SearchBox *m_search;
    Lin09::TaskPane *m_pane;
    QScrollArea *m_paneArea;
    QHBoxLayout *m_middle;
    QPointer<PageView> m_page;
    QTimer *m_later;
};

/// Makes a page of our own. @p args is what follows a "?" in the target.
PageView *ownPage(const QString &name, Panel *panel, const QString &args);
inline QString plainText(const QString &command, const QStringList &args, int ms = 4000) { return Lin09::output(command, args, ms); }
