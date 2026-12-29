// SPDX-License-Identifier: GPL-2.0-or-later
// The windows with pages of settings that the Control Panel opens. Each of them is made anew when it is opened.
#pragma once
#include "propertysheet.h"
#include <KConfigGroup>
#include <KSharedConfig>

QDialog *mouseProperties();
QDialog *keyboardProperties();
QDialog *inputLanguages(QWidget *parent = nullptr); ///< "Text Services and Input Languages"
QDialog *dateAndTime();
QDialog *regionAndLanguage();
QDialog *powerOptions();
QDialog *systemProperties();
QDialog *performanceOptions(QWidget *parent = nullptr);
QDialog *internetOptions();
QDialog *indexingOptions();
QDialog *screenLock();
QDialog *soundProperties();
QDialog *systemConfiguration();
QDialog *recycleBinProperties();
QDialog *userFolders();
QDialog *privacy();

/// Shows the window with this name; the second word is the number of a page. @p anew: with the values that are set now
bool showWindow(const QStringList &nameAndPage, bool anew = false);

/// Settings of the desktop; programs hear about new values at once
struct Settings {
    KSharedConfigPtr config;
    KConfigGroup group;
    Settings(const QString &file, const QString &name) : Settings(file, QStringList{name}) {}
    Settings(const QString &file, const QStringList &path); ///< a group inside of groups
    template<class T> T get(const char *key, const T &usual) const { return group.readEntry(key, usual); }
    template<class T> void set(const char *key, const T &value)
    {
        if (!group.hasKey(key) || group.readEntry(key, T()) != value)
            group.writeEntry(key, value, KConfig::Notify);
        config->syncNow();
    }
    void reset(const char *key) { group.deleteEntry(key, KConfig::Notify), config->syncNow(); }
};

/// A list of devices with name and kind, and what is known about the selected one: the page "Hardware"
QWidget *hardwarePage(const QStringList &kinds);
