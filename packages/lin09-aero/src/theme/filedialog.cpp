// SPDX-License-Identifier: GPL-2.0-or-later
#include "filedialog.h"
#include <KWaylandExtras>
#include <KWindowSystem>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QPointer>
#include <QTimer>
#include <QWindow>
#include <climits>

static const QString service = QStringLiteral("org.freedesktop.impl.portal.desktop.lin09"), face = QStringLiteral("org.lin09.FileWindows");

bool FileDialogHelper::possible()
{
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    static const bool there = bus.interface()->isServiceRegistered(service) || bus.interface()->activatableServiceNames().value().contains(service);
    return there;
}

bool FileDialogHelper::show(Qt::WindowFlags, Qt::WindowModality modality, QWindow *parent)
{
    const int n = ++m_shown;
    const bool modal = modality != Qt::NonModal;
    if (!parent || !parent->isVisible())
        QTimer::singleShot(0, this, [this, modal] { ask({}, modal); });
    else if (!KWindowSystem::isPlatformWayland())
        ask("x11:" + QString::number(parent->winId(), 16), modal);
    else { // the compositor knows the window of this program under a name that another program can use
        const auto once = [this, n, modal](const QString &handle) {
            if (n == m_shown && !m_call)
                ask(handle.isEmpty() ? QString() : "wayland:" + handle, modal);
        };
        auto *w = new QFutureWatcher<QString>(this);
        connect(w, &QFutureWatcherBase::finished, this, [w, once] {
            once(w->future().resultCount() ? w->result() : QString());
            w->deleteLater();
        });
        w->setFuture(KWaylandExtras::exportToplevel(parent));
        QTimer::singleShot(800, this, [once] { once({}); });
    }
    return true;
}

void FileDialogHelper::ask(const QString &parent, bool modal)
{
    const auto o = options();
    const bool save = o->acceptMode() == QFileDialogOptions::AcceptSave;
    const auto mode = o->fileMode();
    QVariantMap v{{"modal", modal}, {"save", save}, {"many", mode == QFileDialogOptions::ExistingFiles}, {"folders", mode == QFileDialogOptions::Directory || mode == QFileDialogOptions::DirectoryOnly}};
    v["title"] = o->windowTitle();
    if (o->isLabelExplicitlySet(QFileDialogOptions::Accept))
        v["accept"] = o->labelText(QFileDialogOptions::Accept);
    v["suffix"] = o->defaultSuffix();
    v["schemes"] = o->supportedSchemes();

    auto folder = m_folder.isEmpty() ? o->initialDirectory() : m_folder;
    const auto files = m_files.isEmpty() ? o->initiallySelectedFiles() : m_files;
    if (!files.isEmpty()) {
        v["name"] = files[0].fileName();
        if (const auto in = files[0].adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash); !in.path().isEmpty())
            folder = in;
    }
    // a program that names no folder gets the one that was used last
    if (folder.toLocalFile() != QDir::homePath())
        v["folder"] = folder.toString();

    if (const auto types = o->mimeTypeFilters(); !types.isEmpty()) {
        v["types"] = types;
        v["kind"] = int(qMax(0, types.indexOf(m_type.isEmpty() ? o->initiallySelectedMimeTypeFilter() : m_type)));
    } else if (const auto names = o->nameFilters(); !names.isEmpty()) {
        v["kinds"] = names;
        v["kind"] = int(qMax(0, names.indexOf(m_filter.isEmpty() ? o->initiallySelectedNameFilter() : m_filter)));
    }

    static int count = 0;
    m_path = QStringLiteral("/FileWindows/%1/%2").arg(QDBusConnection::sessionBus().baseService().remove(':').replace('.', '_')).arg(++count);
    auto m = QDBusMessage::createMethodCall(service, "/FileWindows", face, "Ask");
    m << QVariant::fromValue(QDBusObjectPath(m_path)) << QGuiApplication::desktopFileName() << parent << v;
    m_call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, INT_MAX), this);
    connect(m_call, &QDBusPendingCallWatcher::finished, this, &FileDialogHelper::answered);
}

void FileDialogHelper::answered()
{
    const QDBusPendingReply<QStringList, int> r = *m_call;
    m_call->deleteLater();
    m_call = nullptr;
    if (r.isError() || r.argumentAt<0>().isEmpty())
        return Q_EMIT reject();
    m_files.clear();
    for (const auto &u : r.argumentAt<0>())
        m_files << QUrl(u);
    m_folder = m_files[0].adjusted(QUrl::RemoveFilename);
    if (const auto name = options()->nameFilters().value(r.argumentAt<1>()); !name.isEmpty()) {
        m_filter = name;
        Q_EMIT filterSelected(name);
    }
    if (const auto type = options()->mimeTypeFilters().value(r.argumentAt<1>()); !type.isEmpty())
        m_type = type;
    Q_EMIT accept();
}

void FileDialogHelper::exec()
{
    QEventLoop loop;
    connect(this, &QPlatformDialogHelper::accept, &loop, &QEventLoop::quit);
    connect(this, &QPlatformDialogHelper::reject, &loop, &QEventLoop::quit);
    const QPointer self(this);
    m_loop = &loop;
    loop.exec();
    if (self)
        m_loop = nullptr;
}

void FileDialogHelper::hide()
{
    ++m_shown;
    if (m_loop)
        m_loop->quit(); // the program closes the window itself: there is no answer to wait for
    if (!m_call)
        return;
    delete std::exchange(m_call, nullptr);
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(service, m_path, "org.freedesktop.impl.portal.Request", "Close"));
}
