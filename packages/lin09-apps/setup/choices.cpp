// SPDX-License-Identifier: GPL-2.0-or-later
#include "choices.h"
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QCollator>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFile>
#include <QLocale>
#include <QProcess>
#include <QSet>
#include <algorithm>

namespace Setup
{
static void sort(QList<Entry> &list)
{
    QCollator order;
    order.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), [&order](const Entry &a, const Entry &b) { return order.compare(a.name, b.name) < 0; });
}

/// The locales of the C library, such as "hu_HU" or "sr_RS@latin"
static QStringList locales()
{
    static const QStringList all = [] {
        QProcess p;
        p.start("locale", {"-a"});
        p.waitForFinished(5000);
        QStringList found;
        for (const QString &line : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
            if (line.contains(".utf8"))
                found << QString(line).remove(".utf8");
        }
        return found;
    }();
    return all;
}

static QString withCharset(const QString &locale)
{
    const int at = locale.indexOf('@');
    return at < 0 ? locale + ".UTF-8" : locale.left(at) + ".UTF-8" + locale.mid(at);
}

QList<Entry> languages()
{
    QList<Entry> list;
    const QSet<QString> translations = KLocalizedString::availableDomainTranslations("plasmashell");
    for (QString code : translations) {
        if (code == "en_US" || code.startsWith("x-") || code.contains("ijekavian"))
            continue;
        const QString script = code.section('@', 1);
        code = code.section('@', 0, 0);
        QLocale l(script == "latin" ? code + "_Latn" : code);
        if (l.language() == QLocale::C)
            continue;
        QString locale = code.contains('_') ? code : l.name();
        if (!script.isEmpty())
            locale += '@' + script;
        if (!locales().contains(locale))
            continue;
        QString name = l.nativeLanguageName();
        if (code.contains('_') || !script.isEmpty())
            name += " (" + (code.contains('_') ? l.nativeTerritoryName() : script) + ')';
        list.append({name.left(1).toUpper() + name.mid(1), withCharset(locale)});
    }
    list.append(Entry{"English", "en_US.UTF-8"});
    sort(list);
    return list;
}

QList<Entry> formats()
{
    QList<Entry> list;
    QSet<QString> seen;
    for (const QString &locale : locales()) {
        if (locale.contains('@') || !locale.contains('_'))
            continue;
        const QLocale l(locale);
        // Qt answers with another country when it doesn't know one
        if (l.language() == QLocale::C || l.name() != locale)
            continue;
        const QString name = QLocale::languageToString(l.language()) + " (" + QLocale::territoryToString(l.territory()) + ')';
        if (seen.contains(name))
            continue;
        seen << name;
        list.append({name, withCharset(locale)});
    }
    sort(list);
    return list;
}

QList<Entry> keyboards()
{
    QFile file("/usr/share/X11/xkb/rules/evdev.lst");
    QList<Entry> list;
    if (!file.open(QFile::ReadOnly))
        return {{"English (US)", "us"}};
    QString part;
    for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
        if (line.startsWith('!')) {
            part = line.mid(1).trimmed();
        } else if (!line.trimmed().isEmpty()) {
            const QString id = line.simplified().section(' ', 0, 0), text = line.simplified().section(' ', 1);
            if (part == "layout" && id != "custom")
                list.append({text, id});
            else if (part == "variant")
                list.append({text.section(": ", 1), text.section(": ", 0, 0) + '(' + id + ')'});
        }
    }
    sort(list);
    return list;
}

QString currentLocale()
{
    const QString lang = qEnvironmentVariable("LANG", "en_US.UTF-8");
    return lang.contains('_') ? QString(lang).replace("utf8", "UTF-8") : QString("en_US.UTF-8");
}

QPair<QString, QString> splitKeyboard(const QString &id)
{
    return {id.section('(', 0, 0), id.section('(', 1).remove(')')};
}

void useKeyboard(const QString &id)
{
    const auto [layout, variant] = splitKeyboard(id);
    KConfigGroup g(KSharedConfig::openConfig("kxkbrc", KConfig::NoGlobals), "Layout");
    QStringList layouts{layout}, variants{variant};
    if (layout != "us" || !variant.isEmpty())
        layouts << "us", variants << "";
    g.writeEntry("Use", true);
    g.writeEntry("LayoutList", layouts.join(','));
    g.writeEntry("VariantList", variants.join(','));
    g.syncNow();
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal("/Layouts", "org.kde.keyboard", "reloadConfig"));
}

void useLanguage(const QString &language, const QString &formats)
{
    const auto config = KSharedConfig::openConfig("plasma-localerc", KConfig::NoGlobals);
    KConfigGroup g(config, "Formats");
    g.writeEntry("LANG", language);
    for (const char *name : {"LC_NUMERIC", "LC_TIME", "LC_MONETARY", "LC_PAPER", "LC_ADDRESS", "LC_TELEPHONE", "LC_MEASUREMENT"})
        g.writeEntry(name, formats);
    // "hu_HU.UTF-8" is looked for as "hu_HU:hu", "sr_RS.UTF-8@latin" as "sr_RS@latin:sr@latin"
    const QString script = language.contains('@') ? '@' + language.section('@', 1) : QString();
    const QString place = language.section('.', 0, 0);
    KConfigGroup(config, "Translations").writeEntry("LANGUAGE", place + script + ':' + place.section('_', 0, 0) + script);
    config->syncNow();
}
}
