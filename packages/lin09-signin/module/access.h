// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>
#include <qqmlregistration.h>

// What the full screens keep and need: the settings of the ease of access button, the password hints, and programs.
class Access : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool large READ large WRITE setLarge NOTIFY changed)
    Q_PROPERTY(bool contrast READ contrast WRITE setContrast NOTIFY changed)
    // the user who runs this program
    Q_PROPERTY(QString login READ login CONSTANT)
    // The screen locker only shows what the lock screen looks like, and locks nothing.
    Q_PROPERTY(bool preview READ preview CONSTANT)

public:
    explicit Access(QObject *parent = nullptr);
    bool large() const { return m_large; }
    void setLarge(bool large);
    bool contrast() const { return m_contrast; }
    void setContrast(bool contrast);
    QString login() const;
    bool preview() const;
    Q_INVOKABLE void endPreview() const;
    Q_INVOKABLE QString hint(const QString &login) const;
    // The program stays open when the screen that starts it ends.
    Q_INVOKABLE void start(const QString &program, const QStringList &arguments) const;

Q_SIGNALS:
    void changed();

private:
    void save();

    bool m_large;
    bool m_contrast;
};
