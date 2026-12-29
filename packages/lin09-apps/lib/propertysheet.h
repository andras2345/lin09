// SPDX-License-Identifier: GPL-2.0-or-later
// Windows such as "Mouse Properties": pages of settings, and below them "OK", "Cancel" and "Apply"
#pragma once
#include "dialogs.h"
#include <QGridLayout>

class QCheckBox;
class QGroupBox;
class QRadioButton;
class QSlider;
class QTabWidget;

namespace Lin09
{
class LIN09UI PropertySheet : public Dialog
{
    Q_OBJECT
public:
    explicit PropertySheet(QWidget *parent, const QString &title, const QIcon &icon = {});
    QVBoxLayout *page(const QString &name);
    void addPage(const QString &name, QWidget *page); ///< one that is made already
    /// @p save runs with "OK" and "Apply" when something on a page was changed; false keeps the window open. Without a number it is the page that was added last.
    void whenSaved(std::function<bool()> save, int page = -1) { m_pages[page < 0 ? m_pages.size() - 1 : page].save = std::move(save); }
    QTabWidget *tabs() const { return m_tabs; }
    void setChanged(QWidget *inside); ///< something on the page of this widget is different now
    /// While @p f runs, new values are not taken for changes by the user
    void quietly(const std::function<void()> &f);
    void onlyClose(); ///< the settings of this window count at once: "Close" instead of the three buttons

    // what pages are made of
    static QVBoxLayout *box(QVBoxLayout *in, const QString &title, QGroupBox **made = nullptr); ///< a frame with a title
    static QHBoxLayout *row(QVBoxLayout *in, const QList<QWidget *> &widgets, int indent = 0);
    static QLabel *caption(const QString &text, QWidget *of, bool wrap = false); ///< "Si&ze:": Alt+Z goes to the widget
    static QCheckBox *check(QVBoxLayout *in, const QString &text, bool on, int indent = 0);
    static QRadioButton *radio(QVBoxLayout *in, const QString &text, bool on, int indent = 0);
    /// "Slow" ---|--- "Fast"
    static QSlider *slider(QVBoxLayout *in, const QString &name, const QString &left, const QString &right, int from, int to, int value, int indent = 0);
    static QPushButton *button(const QString &text, std::function<void()> f, bool admin = false); ///< admin: with a shield

Q_SIGNALS:
    void applied();

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *e) override;

private:
    struct Page {
        QWidget *widget;
        std::function<bool()> save;
        bool changed;
    };
    bool apply();
    void watch(QWidget *w);
    QTabWidget *m_tabs;
    QPushButton *m_apply;
    QList<Page> m_pages;
    int m_quiet = 0;
};
}
