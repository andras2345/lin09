// SPDX-License-Identifier: GPL-2.0-or-later
// Plasma takes the object behind a widget from a plugin and its look from a package. This plugin hands on the object of
// KDE's system tray, which knows how programs put their signs there, so that only the look is Lin09's own.
#include <KPluginFactory>
#include <KPluginMetaData>
#include <Plasma/Applet>

class TrayFactory : public KPluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID KPluginFactory_iid FILE "tray.json")
    Q_INTERFACES(KPluginFactory)

protected:
    QObject *create(const char *, QWidget *, QObject *parent, const QVariantList &args) override
    {
        const auto kde = loadFactory(KPluginMetaData(QStringLiteral("plasma/applets/org.kde.plasma.systemtray")));
        if (!kde) {
            qWarning() << "Notification area:" << kde.errorString;
            return nullptr;
        }
        kde.plugin->setMetaData(metaData());
        return kde.plugin->create<Plasma::Applet>(parent, args);
    }
};
#include "tray.moc"
