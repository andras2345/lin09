// SPDX-License-Identifier: GPL-2.0-or-later
#include "openwith.h"
#include <KIO/CommandLauncherJob>
#include <KIO/JobUiDelegate>
#include <KIO/JobUiDelegateFactory>
#include <KIO/OpenWithHandlerInterface>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace
{
class Handler : public KIO::OpenWithHandlerInterface
{
public:
    void promptUserForApplication(KJob *, const QList<QUrl> &urls, const QString &mimeType) override
    {
        QStringList args;
        if (!mimeType.isEmpty())
            args << u"--type"_s << mimeType;
        for (const auto &u : urls)
            args << u.toString(QUrl::FullyEncoded);
        auto *job = new KIO::CommandLauncherJob(u"lin09-openwith"_s, args);
        job->setDesktopName(u"org.lin09.openwith"_s);
        job->start();
        // the window opens the files by itself, so this job has nothing left to do
        QMetaObject::invokeMethod(this, [this] { Q_EMIT handled(); }, Qt::QueuedConnection);
    }
};

class Delegate : public KIO::JobUiDelegate
{
public:
    Delegate(KJobUiDelegate::Flags flags, QWidget *window) : KIO::JobUiDelegate(flags, window, {new Handler}) {}
};

class Factory : public KIO::JobUiDelegateFactory
{
public:
    KJobUiDelegate *createDelegate() const override { return createDelegate(KJobUiDelegate::Flags{}, nullptr); }
    KJobUiDelegate *createDelegate(KJobUiDelegate::Flags flags, QWidget *window) const override { return new Delegate(flags, window); }
};
}

void useOwnOpenWith()
{
    static Factory f;
    KIO::setDefaultJobUiDelegateFactory(&f);
}
