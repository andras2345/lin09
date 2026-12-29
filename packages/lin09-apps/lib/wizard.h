// SPDX-License-Identifier: GPL-2.0-or-later
// A window that goes through a task page by page, in the manner of Windows 7: Back in the title bar, the page in white,
// and a grey strip with the buttons
#pragma once
#include "window.h"
#include <functional>

class QHBoxLayout;
class QLabel;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

namespace Lin09
{
class LIN09UI Wizard : public Window
{
    Q_OBJECT
public:
    explicit Wizard(const QString &title, const QIcon &icon, QWidget *parent = nullptr);
    /// Takes the last page away and starts a new one, with its blue heading and a text below
    QVBoxLayout *page(const QString &heading, const QString &text = {});
    /// The page for work that takes a while. setProgress() moves its bar.
    void workPage(const QString &heading, const QString &text);
    void setProgress(qreal value, const QString &text = {}); ///< 0 to 1; the bar goes there softly. Below 0 it only moves, for work without a known end
    QPushButton *addButton(const QString &text, std::function<void()> action, bool isDefault = false); ///< from left to right
    void addFoot(QWidget *w);                                   ///< at the left of the buttons
    void setBack(std::function<void()> action);                 ///< for this page only

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QWidget *m_white = nullptr, *m_footer = nullptr;
    QHBoxLayout *m_foot = nullptr;
    int m_feet = 0; ///< how many widgets are left of the buttons
    QAction *m_back;
    std::function<void()> m_goBack;
    QPointer<QProgressBar> m_bar;
    QPointer<QLabel> m_doing;
};
}
