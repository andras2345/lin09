// SPDX-License-Identifier: GPL-2.0-or-later
// Questions and messages in the manner of Windows 7
#pragma once
#include "widgets.h"
#include <QDialog>
#include <QStandardPaths>

class QComboBox;
class QVBoxLayout;

namespace Lin09
{
/// White at the top, a grey strip with the buttons below. The base of all small windows.
class LIN09UI Dialog : public QDialog
{
    Q_OBJECT
public:
    explicit Dialog(QWidget *parent, const QString &title);
    void setInstruction(const QString &text, const QIcon &icon = {}); ///< the blue line at the top
    QVBoxLayout *body() const { return m_body; }
    QPushButton *addButton(const QString &text, bool isDefault = false); ///< closes with done(number of the button)
    void addFooter(QWidget *w);                                          ///< at the left of the buttons
    int choose(); ///< shows the window; the number of the button, -1 when it was closed

protected:
    void setSheet(); ///< narrow margins, for a window that is filled with pages
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    QVBoxLayout *m_body;
    QHBoxLayout *m_top;
    QHBoxLayout *m_foot;
    QWidget *m_footer;
    int m_count = 0;
    bool m_clicked = false;
};

/// A big button with an arrow, a blue title and a line of explanation
class LIN09UI CommandLink : public QAbstractButton
{
    Q_OBJECT
public:
    CommandLink(const QString &title, const QString &text, QWidget *parent = nullptr, const QIcon &icon = {});
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {200, 40}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override; ///< Enter works like a click, and the arrow keys go from link to link

private:
    QString m_text;
    Hover *m_hover;
};

/// Shows a question; returns the number of the button from the left, -1 when closed.
LIN09UI int ask(QWidget *parent, const QString &title, const QString &instruction, const QString &text, const QStringList &buttons, int defaultButton = 0, const QIcon &icon = {});
LIN09UI void message(QWidget *parent, const QString &title, const QString &instruction, const QString &text = {});
LIN09UI void error(QWidget *parent, const QString &title, const QString &instruction, const QString &text = {});
enum class Save { Save, Discard, Cancel };
LIN09UI Save askSave(QWidget *parent, const QString &document);
/// False for a document that is read-only, like all from a disc, a phone or a zipped folder. The user is told that it needs another name or folder.
LIN09UI bool canSaveTo(QWidget *parent, const QString &path);
/// Where the windows "Open" and "Save As" begin: beside the open document, or in the usual folder
LIN09UI QString folderFor(const QString &path, QStandardPaths::StandardLocation usual, bool toSave);
LIN09UI void about(QWidget *parent);
/// A list to type into. Its entries are only offers: Enter keeps what is typed.
/// (With Qt's own completion Enter puts the first entry in place of a selected text.)
LIN09UI void typeInto(QComboBox *box, bool suggestions = true);
/// Lets Enter in the list of suggestions press `button` too. By itself this list keeps the key and only closes.
LIN09UI void enterPresses(QComboBox *box, QPushButton *button);
/// A new message with these files in the user's mail program, or word that there is none
LIN09UI void sendMail(QWidget *parent, const QStringList &files, const QString &subject = {}, const QString &text = {});
}
