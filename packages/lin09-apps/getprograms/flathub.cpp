// SPDX-License-Identifier: GPL-2.0-or-later
#include "store.h"
#include <QFile>
#include <mutex>
#undef signals
#include <flatpak.h>

static std::mutex lock;
static GCancellable *running = nullptr;

namespace
{
struct Run {
    const Flathub::Progress &progress;
    int done = 0, all = 0;
    qint64 bytes = 0;
};

template<class F>
GCallback callback(F *f)
{
    return reinterpret_cast<GCallback>(f);
}

QString take(GError *e)
{
    const auto t = e ? QString::fromUtf8(e->message) : QString("It did not say why.");
    g_clear_error(&e);
    return t;
}

QString transaction(const Flathub::Progress &progress, const std::function<bool(FlatpakTransaction *, GError **)> &fill)
{
    GError *e = nullptr;
    auto *stop = g_cancellable_new();
    {
        std::lock_guard g(lock);
        running = stop;
    }
    QString why;
    auto *place = flatpak_installation_new_system(stop, &e);
    auto *t = place ? flatpak_transaction_new_for_installation(place, stop, &e) : nullptr;
    Run r{progress};
    if (t) {
        g_signal_connect(t, "ready", callback(+[](FlatpakTransaction *t, Run *r) -> gboolean {
                             auto *l = flatpak_transaction_get_operations(t);
                             r->all = g_list_length(l);
                             g_list_free_full(l, g_object_unref);
                             return TRUE;
                         }),
                         &r);
        g_signal_connect(t, "new-operation", callback(+[](FlatpakTransaction *, FlatpakTransactionOperation *o, FlatpakTransactionProgress *p, Run *r) {
                             const bool out = flatpak_transaction_operation_get_operation_type(o) == FLATPAK_TRANSACTION_OPERATION_UNINSTALL;
                             const auto part = r->all > 1 ? QStringLiteral(" (%1 of %2)").arg(r->done + 1).arg(r->all) : QString();
                             struct Step {
                                 Run *r;
                                 QString text;
                             };
                             auto *s = new Step{r, (out ? "Removing" : "Downloading and installing") + part + "..."};
                             r->progress(r->done * 100 / qMax(1, r->all), s->text);
                             flatpak_transaction_progress_set_update_frequency(p, 250);
                             g_signal_connect_data(p, "changed", callback(+[](FlatpakTransactionProgress *p, Step *s) { s->r->progress((s->r->done * 100 + flatpak_transaction_progress_get_progress(p)) / qMax(1, s->r->all), s->text); }), s,
                                                   [](gpointer s, GClosure *) { delete static_cast<Step *>(s); }, GConnectFlags(0));
                         }),
                         &r);
        g_signal_connect(t, "operation-done", callback(+[](FlatpakTransaction *, FlatpakTransactionOperation *, const char *, int, Run *r) { ++r->done; }), &r);
        g_signal_connect(t, "add-new-remote", callback(+[](FlatpakTransaction *, int, const char *, const char *, const char *, Run *) -> gboolean { return TRUE; }), &r);
        if (!fill(t, &e) || !flatpak_transaction_run(t, stop, &e))
            why = take(std::exchange(e, nullptr));
    } else {
        why = take(std::exchange(e, nullptr));
    }
    {
        std::lock_guard g(lock);
        running = nullptr;
    }
    g_clear_object(&t);
    g_clear_object(&place);
    g_object_unref(stop);
    return why;
}

QByteArray appRef(const QString &app) { return "app/" + app.toUtf8() + '/' + flatpak_get_default_arch() + "/stable"; }
}

QString Flathub::install(const QString &what, const Progress &progress)
{
    return transaction(progress, [&](FlatpakTransaction *t, GError **e) {
        if (!what.startsWith('/'))
            return bool(flatpak_transaction_add_install(t, "flathub", appRef(what).constData(), nullptr, e));
        QFile f(what);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        const auto data = f.readAll();
        auto *b = g_bytes_new(data.constData(), data.size());
        const bool ok = flatpak_transaction_add_install_flatpakref(t, b, e);
        g_bytes_unref(b);
        return ok;
    });
}

QString Flathub::remove(const QString &app, const Progress &progress)
{
    return transaction(progress, [&](FlatpakTransaction *t, GError **e) { return bool(flatpak_transaction_add_uninstall(t, appRef(app).constData(), e)); });
}

void Flathub::stop()
{
    std::lock_guard g(lock);
    if (running)
        g_cancellable_cancel(running);
}

std::pair<qint64, qint64> Flathub::size(const QString &app)
{
    guint64 down = 0, there = 0;
    if (auto *place = flatpak_installation_new_system(nullptr, nullptr)) {
        if (auto *r = flatpak_ref_parse(appRef(app).constData(), nullptr)) {
            flatpak_installation_fetch_remote_size_sync(place, "flathub", r, &down, &there, nullptr, nullptr);
            g_object_unref(r);
        }
        g_object_unref(place);
    }
    return {down, there};
}
