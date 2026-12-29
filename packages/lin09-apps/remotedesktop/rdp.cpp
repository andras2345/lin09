// SPDX-License-Identifier: GPL-2.0-or-later
#include "rdp.h"
#include <QDir>
#include <QFile>
#include <QStringDecoder>
#include <QStringEncoder>

Rdp::Rdp()
{
    set("screen mode id", 2); // 1 a window, 2 the full screen
    set("use multimon", 0);
    set("desktopwidth", 1280), set("desktopheight", 720);
    set("session bpp", 32);
    set("full address", QString()), set("username", QString());
    set("audiomode", 0); // 0 here, 1 there, 2 nowhere
    set("audiocapturemode", 0);
    set("keyboardhook", 2); // Windows key combinations: 0 here, 1 there, 2 there in the full screen
    set("redirectclipboard", 1), set("redirectprinters", 1);
    set("drivestoredirect", QString());
    set("alternate shell", QString()), set("shell working directory", QString());
    set("connection type", 7); // 1 modem, 2 slow, 3 satellite, 4 fast, 5 wide area, 6 local, 7 finds out itself
    set("disable wallpaper", 0), set("allow font smoothing", 1), set("allow desktop composition", 1);
    set("disable full window drag", 0), set("disable menu anims", 0), set("disable themes", 0);
    set("bitmapcachepersistenable", 1), set("autoreconnection enabled", 1);
    set("authentication level", 2); // 0 connects without a word, 1 does not connect, 2 asks
    set("gatewayhostname", QString()), set("gatewayusagemethod", 0);
}

bool Rdp::load(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const auto data = f.read(1 << 20);
    const bool wide = data.startsWith("\xff\xfe") || (data.size() > 1 && !data[1]);
    const QString all = wide ? QStringDecoder(QStringDecoder::Utf16LE).decode(data) : QString(QStringDecoder(QStringDecoder::Utf8).decode(data));
    int found = 0;
    for (const auto &line : all.split('\n')) { // name:s:value
        const auto parts = line.trimmed().split(':');
        if (parts.size() < 3 || parts[1].size() != 1)
            continue;
        const auto value = parts.mid(2).join(':');
        if (parts[1] == "i")
            set(parts[0].toLower(), value.toInt()), ++found;
        else if (parts[1] == "s")
            set(parts[0].toLower(), value), ++found;
    }
    return found > 0;
}

bool Rdp::save(const QString &file) const
{
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QString all;
    for (const auto &[key, v] : m_values.asKeyValueRange())
        all += key + ':' + v.first + ':' + v.second + "\r\n";
    QStringEncoder utf16(QStringEncoder::Utf16LE, QStringEncoder::Flag::WriteBom);
    return f.write(utf16.encode(all)) > 0;
}

QString Rdp::host() const
{
    const auto a = text("full address").trimmed();
    if (a.startsWith('[')) // [fe80::1]:3389
        return a.mid(1).section(']', 0, 0);
    return a.count(':') == 1 ? a.section(':', 0, 0) : a;
}

int Rdp::port() const
{
    const auto a = text("full address").trimmed();
    const auto p = a.startsWith('[') ? a.section("]:", 1) : a.count(':') == 1 ? a.section(':', 1) : QString();
    return p.toInt() > 0 ? p.toInt() : 3389;
}

QStringList Rdp::arguments(const QString &user, const QString &password, const QString &print) const
{
    const auto flag = [](bool on, const char *name) { return QString(on ? "+" : "-") + name; };
    const auto h = host();
    QStringList a{"/v:" + (h.contains(':') ? '[' + h + ']' : h) + ':' + QString::number(port()), "/u:" + user, "/p:" + password, "/title:" + h + " - Remote Desktop Connection", "-sdl-connection-dialog"};
    a << (print.isEmpty() ? QString("/cert:ignore") : "/cert:fingerprint:sha256:" + print);
    if (number("screen mode id") == 2)
        a << "/f" << (on("use multimon") ? QStringList{"/multimon"} : QStringList());
    else
        a << QString("/size:%1x%2").arg(qMax(200, number("desktopwidth"))).arg(qMax(200, number("desktopheight"))) << "+dynamic-resolution";
    a << QString("/bpp:%1").arg(number("session bpp"));
    switch (number("audiomode")) {
    case 0: a << "/sound"; break;
    case 1: a << "/audio-mode:1"; break;
    default: a << "/audio-mode:2";
    }
    if (on("audiocapturemode"))
        a << "/microphone";
    if (number("keyboardhook") == 0 || (number("keyboardhook") == 2 && number("screen mode id") != 2))
        a << "-grab-keyboard";
    a << flag(on("redirectclipboard"), "clipboard");
    if (on("redirectprinters"))
        a << "/printer";
    if (!text("drivestoredirect").isEmpty())
        a << "/drive:Home," + QDir::homePath() << "/drive:hotplug,*";
    if (const auto s = text("alternate shell"); !s.isEmpty())
        a << "/shell:" + s << "/shell-dir:" + text("shell working directory");
    static const QStringList speed{"auto", "modem", "broadband-low", "satellite", "broadband-high", "wan", "lan", "auto"};
    if (const auto s = speed.value(number("connection type"), "auto"); s != "satellite") // FreeRDP has no name for it
        a << "/network:" + s;
    // after /network, which has its own opinion about these
    a << flag(!on("disable wallpaper"), "wallpaper") << flag(on("allow font smoothing"), "fonts") << flag(on("allow desktop composition"), "aero") << flag(!on("disable full window drag"), "window-drag") << flag(!on("disable menu anims"), "menu-anims") << flag(!on("disable themes"), "themes");
    a << QString("/cache:bitmap:on,persist:%1").arg(on("bitmapcachepersistenable") ? "on" : "off") << flag(on("autoreconnection enabled"), "auto-reconnect");
    if (on("gatewayusagemethod") && !text("gatewayhostname").isEmpty())
        a << "/gateway:g:" + text("gatewayhostname");
    return a;
}
