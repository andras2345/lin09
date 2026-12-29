// SPDX-License-Identifier: GPL-2.0-or-later
// The windows "Open" and "Save As" of all programs
#pragma once
#include "browser.h"

class QCheckBox;
class QComboBox;
class QStringListModel;
class FoldButton;

/// What a program wants to know from the user
struct Wish {
    struct Kind { ///< "Text Documents (*.txt)"
        QString name;
        QStringList globs, mimes;
        bool all() const { return (globs.isEmpty() && mimes.isEmpty()) || globs.contains("*") || globs.contains("*.*") || mimes.contains("application/octet-stream"); }
        bool fits(const KFileItem &item) const;
        bool fits(const QString &name) const;
        QString ending() const; ///< "txt", or nothing
    };
    struct Choice { ///< a question of the program's own: a box to check, or a list
        QString id, text, now;
        QList<QPair<QString, QString>> options;
    };
    bool save = false, folders = false, many = false;
    QString title, accept, program;
    QUrl folder;
    QString name; ///< proposed
    QList<Kind> kinds;
    int kind = 0;
    QString suffix; ///< when the kind of file does not say one
    QStringList schemes{"file"}; ///< other files are given as paths
    QList<Choice> choices;
};

class Chooser : public Browser
{
    Q_OBJECT
public:
    explicit Chooser(const Wish &wish);
    const Wish &wish() const { return m_wish; } ///< with what the user has set

Q_SIGNALS:
    void done(const QList<QUrl> &files); ///< nothing when it was canceled

protected:
    void openRow(int row, bool newWindow = false) override;
    void openSelected() override;
    void placeChanged() override;
    void selectionChanged() override;
    void closeEvent(QCloseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    QWidget *foot();
    void fold(bool open);
    void setKind(int n);
    void refilter();
    void accept();
    void acceptFolder();
    void save(QString name);
    void openFiles(const QStringList &names);
    void finish(const QList<QUrl> &files);
    void setName(const QString &name);
    QUrl find(const QString &name) const; ///< a file of this folder
    QString shownName(const Entry &e) const;
    KConfigGroup memory() const;

    Wish m_wish;
    QComboBox *m_name = nullptr, *m_kinds;
    QPushButton *m_ok;
    FoldButton *m_fold = nullptr;
    QStringListModel *m_names;
    QString m_glob;        ///< typed, for example "*.txt"
    QString m_picked;      ///< the text for the selected files
    QList<QUrl> m_chosen;  ///< and these files
    bool m_typed = false, m_finished = false, m_settling = false;
};
