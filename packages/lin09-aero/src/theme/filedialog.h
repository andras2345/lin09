// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <qpa/qplatformdialoghelper.h>

class QDBusPendingCallWatcher;
class QEventLoop;

/// What stands behind every QFileDialog: a window of the Explorer, which runs in a process of its own
class FileDialogHelper : public QPlatformFileDialogHelper
{
    Q_OBJECT
public:
    ~FileDialogHelper() override { hide(); }
    static bool possible(); ///< the program that shows the windows is there

    bool defaultNameFilterDisables() const override { return false; }
    void setDirectory(const QUrl &d) override { m_folder = d; }
    QUrl directory() const override { return m_folder; }
    void selectFile(const QUrl &f) override { m_files = {f}; }
    QList<QUrl> selectedFiles() const override { return m_files; }
    void setFilter() override {}
    void selectNameFilter(const QString &f) override { m_filter = f; }
    QString selectedNameFilter() const override { return m_filter; }
    void selectMimeTypeFilter(const QString &t) override { m_type = t; }
    QString selectedMimeTypeFilter() const override { return m_type; }

    void exec() override;
    bool show(Qt::WindowFlags flags, Qt::WindowModality modality, QWindow *parent) override;
    void hide() override;

private:
    void ask(const QString &parent, bool modal);
    void answered();
    QUrl m_folder;
    QList<QUrl> m_files;
    QString m_filter, m_type, m_path;
    QDBusPendingCallWatcher *m_call = nullptr;
    QEventLoop *m_loop = nullptr; ///< while exec() waits
    int m_shown = 0; ///< counts, so that a late answer of the compositor does not open a window that was closed already
};
