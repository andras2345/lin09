// SPDX-License-Identifier: GPL-2.0-or-later
#include "access.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <KUser>
#include <QCoreApplication>
#include <QFile>
#include <QProcess>

static KConfigGroup settings()
{
    return KSharedConfig::openStateConfig("lin09-signinrc")->group("Access");
}

Access::Access(QObject *parent)
    : QObject(parent)
    , m_large(settings().readEntry("Large", false))
    , m_contrast(settings().readEntry("Contrast", false))
{
}

void Access::setLarge(bool large)
{
    if (large == m_large)
        return;
    m_large = large;
    save();
}

void Access::setContrast(bool contrast)
{
    if (contrast == m_contrast)
        return;
    m_contrast = contrast;
    save();
}

void Access::save()
{
    KConfigGroup g = settings();
    g.writeEntry("Large", m_large);
    g.writeEntry("Contrast", m_contrast);
    g.syncNow();
    Q_EMIT changed();
}

QString Access::login() const
{
    return KUser().loginName();
}

bool Access::preview() const
{
    return QCoreApplication::arguments().contains("--testing");
}

// The screen locker itself ends only after the right password.
void Access::endPreview() const
{
    if (preview())
        QCoreApplication::quit();
}

void Access::start(const QString &program, const QStringList &arguments) const
{
    QProcess::startDetached("systemd-run", QStringList{"--user", "--collect", "--quiet", program} + arguments);
}

QString Access::hint(const QString &login) const
{
    if (login.isEmpty() || login.contains('/'))
        return {};
    QFile f("/var/lib/lin09/password-hints/" + login);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(800)).left(200).simplified() : QString();
}
