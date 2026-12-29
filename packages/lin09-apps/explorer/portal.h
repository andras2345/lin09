// SPDX-License-Identifier: GPL-2.0-or-later
// Other programs ask here for the windows "Open" and "Save As": those of Qt and KDE through the platform theme of Lin09,
// all others (Firefox, GTK, Flatpak) through the desktop portal
#pragma once
#include <QDBusAbstractAdaptor>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

class Chooser;
struct Wish;

/// One window that is open for a program. The portal calls Close() when the program does not want it any more.
class Asking : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
public:
    Asking(const Wish &wish, const QString &parentWindow, bool modal, const QString &caller, const QString &path, std::function<void(const QList<QUrl> &, const Wish &)> done);

public Q_SLOTS:
    void Close();

private:
    Chooser *m_window;
};

class Portal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
public:
    explicit Portal(QObject *desktop) : QDBusAbstractAdaptor(desktop) {}

public Q_SLOTS:
    void OpenFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &m, uint &response, QVariantMap &results);
    void SaveFile(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &m, uint &response, QVariantMap &results);
    void SaveFiles(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QString &title, const QVariantMap &options, const QDBusMessage &m, uint &response, QVariantMap &results);

private:
    void ask(Wish wish, const QDBusObjectPath &handle, const QString &parent, const QVariantMap &options, const QDBusMessage &m);
};

/// "Open with" for programs that ask the portal
class ProgramPortal : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.AppChooser")
public:
    explicit ProgramPortal(QObject *desktop) : QDBusAbstractAdaptor(desktop) {}

public Q_SLOTS:
    void ChooseApplication(const QDBusObjectPath &handle, const QString &app, const QString &parent, const QStringList &choices, const QVariantMap &options, const QDBusMessage &m, uint &response, QVariantMap &results);
    void UpdateChoices(const QDBusObjectPath &, const QStringList &) {} ///< the window shows all programs anyway
};

/// For the platform theme: the words of a QFileDialog, so that nothing is lost on the way
class FileWindows : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lin09.FileWindows")
public:
    using QObject::QObject;

public Q_SLOTS:
    /// @p path is where the caller can call Close(). Answers with the addresses of the files (none: canceled) and the number of the kind.
    QStringList Ask(const QDBusObjectPath &path, const QString &program, const QString &parent, const QVariantMap &wish, int &kind);
};

/// The process that shows these windows for all programs
bool startPortal(QObject *parent);
