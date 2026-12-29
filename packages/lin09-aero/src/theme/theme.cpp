// SPDX-License-Identifier: GPL-2.0-or-later
// The platform theme of Lin09. Everything is KDE's, except that programs open and save files with the windows of Lin09's
// Explorer. The session names it in QT_QPA_PLATFORMTHEME; where it can't work, Qt goes on to KDE's.
#include "filedialog.h"
#include <QKeySequence>
#include <memory>
#include <qpa/qplatformthemefactory_p.h>
#include <qpa/qplatformmenu.h>
#include <qpa/qplatformsystemtrayicon.h>
#include <qpa/qplatformtheme.h>
#include <qpa/qplatformthemeplugin.h>

class Theme : public QPlatformTheme
{
public:
    explicit Theme(QPlatformTheme *kde) : m_kde(kde) {}

    bool usePlatformNativeDialog(DialogType t) const override { return (t == FileDialog && FileDialogHelper::possible()) || m_kde->usePlatformNativeDialog(t); }
    QPlatformDialogHelper *createPlatformDialogHelper(DialogType t) const override { return t == FileDialog && FileDialogHelper::possible() ? new FileDialogHelper : m_kde->createPlatformDialogHelper(t); }

    QPlatformMenuItem *createPlatformMenuItem() const override { return m_kde->createPlatformMenuItem(); }
    QPlatformMenu *createPlatformMenu() const override { return m_kde->createPlatformMenu(); }
    QPlatformMenuBar *createPlatformMenuBar() const override { return m_kde->createPlatformMenuBar(); }
    void showPlatformMenuBar() override { m_kde->showPlatformMenuBar(); }
    QPlatformSystemTrayIcon *createPlatformSystemTrayIcon() const override { return m_kde->createPlatformSystemTrayIcon(); }
    Qt::ColorScheme colorScheme() const override { return m_kde->colorScheme(); }
    void requestColorScheme(Qt::ColorScheme s) override { m_kde->requestColorScheme(s); }
    Qt::ContrastPreference contrastPreference() const override { return m_kde->contrastPreference(); }
    Qt::MotionPreference motionPreference() const override { return m_kde->motionPreference(); }
    const QPalette *palette(Palette t) const override { return m_kde->palette(t); }
    const QFont *font(Font t) const override { return m_kde->font(t); }
    QVariant themeHint(ThemeHint h) const override { return m_kde->themeHint(h); }
    QPixmap standardPixmap(StandardPixmap p, const QSizeF &size) const override { return m_kde->standardPixmap(p, size); }
    QIcon fileIcon(const QFileInfo &f, IconOptions o) const override { return m_kde->fileIcon(f, o); }
    QIconEngine *createIconEngine(const QString &name) const override { return m_kde->createIconEngine(name); }
    QList<QKeySequence> keyBindings(QKeySequence::StandardKey k) const override { return m_kde->keyBindings(k); }
    QString standardButtonText(int b) const override { return m_kde->standardButtonText(b); }
    QKeySequence standardButtonShortcut(int b) const override { return m_kde->standardButtonShortcut(b); }

private:
    const std::unique_ptr<QPlatformTheme> m_kde;
};

class ThemePlugin : public QPlatformThemePlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformThemeFactoryInterface_iid FILE "theme.json")
public:
    QPlatformTheme *create(const QString &, const QStringList &) override
    {
        auto *kde = QPlatformThemeFactory::create("kde");
        return kde ? new Theme(kde) : nullptr;
    }
};
#include "theme.moc"
