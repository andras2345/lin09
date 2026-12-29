// SPDX-License-Identifier: GPL-2.0-or-later
#include "windowsfile.h"
#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QMimeDatabase>
#include <QPixmap>
#include <QtEndian>

namespace Lin09
{
namespace
{
/// A piece of the file. Everything that is read outside of it is 0, so that a damaged file does no harm.
struct Bytes {
    QByteArray data;
    template<typename T>
    T at(qint64 pos) const { return pos >= 0 && pos + qint64(sizeof(T)) <= data.size() ? qFromLittleEndian<T>(data.constData() + pos) : T(0); }
    quint16 u16(qint64 pos) const { return at<quint16>(pos); }
    quint32 u32(qint64 pos) const { return at<quint32>(pos); }
};

/// The resources: a tree of three levels, kind, number and language
class Resources
{
public:
    explicit Resources(const QString &file)
    {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const auto piece = [&f](qint64 pos, qint64 size) { return Bytes{f.seek(pos) ? f.read(size) : QByteArray()}; };
        const Bytes dos = piece(0, 64);
        if (dos.u16(0) != 0x5a4d) // MZ
            return;
        const qint64 start = dos.u32(0x3c);
        const Bytes head = piece(start, 24);
        if (head.u32(0) != 0x4550) // PE
            return;
        const int sections = qMin<int>(head.u16(6), 96), optional = head.u16(20);
        const Bytes more = piece(start + 24, optional + sections * 40);
        const int folder = more.u16(0) == 0x20b ? 112 + 16 : 96 + 16; // the third one of the tables
        if (folder + 8 > optional)
            return;
        const quint32 address = more.u32(folder);
        for (int i = 0; i < sections && address; ++i) {
            const int s = optional + i * 40;
            const quint32 from = more.u32(s + 12), size = more.u32(s + 16), raw = more.u32(s + 20);
            if (address < from || address - from >= size)
                continue;
            m_address = address;
            m_all = piece(qint64(raw) + (address - from), qMin<qint64>(size - (address - from), 48 << 20));
            return;
        }
    }
    /// The first one of a kind, or the one with the number @p id
    QByteArray find(quint32 kind, int id = -1) const
    {
        qint64 pos = child(0, kind);
        for (int level = 0; pos > 0 && level < 2; ++level)
            pos = child(pos, level == 0 && id >= 0 ? quint32(id) : Any);
        if (pos >= 0)
            return {};
        pos = -pos; // an entry with the place and the size of the contents
        const qint64 place = qint64(m_all.u32(pos)) - m_address, size = m_all.u32(pos + 4);
        return place >= 0 && size > 0 && place + size <= m_all.data.size() ? m_all.data.mid(place, size) : QByteArray();
    }

private:
    static constexpr quint32 Any = 0xffffffff;
    /// The place of the next table, below 0 for contents, and 0 for nothing
    qint64 child(qint64 table, quint32 id) const
    {
        const int count = m_all.u16(table + 12) + m_all.u16(table + 14);
        for (int i = 0; i < count; ++i) {
            const qint64 e = table + 16 + i * 8;
            if (id != Any && m_all.u32(e) != id)
                continue;
            const quint32 to = m_all.u32(e + 4);
            return to & 0x80000000 ? qint64(to & 0x7fffffff) : -qint64(to);
        }
        return 0;
    }
    Bytes m_all;
    quint32 m_address = 0;
};

QIcon iconFrom(const Resources &r)
{
    const Bytes group{r.find(14)};
    const int count = qMin<int>(group.u16(4), 64);
    // the pictures lie one by one in the program; together they are an .ico file
    QByteArray table, pictures;
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const auto picture = r.find(3, group.u16(6 + i * 14 + 12));
        if (picture.isEmpty())
            continue;
        QByteArray e = group.data.mid(6 + i * 14, 8);
        char number[4];
        qToLittleEndian<quint32>(quint32(picture.size()), number);
        e.append(number, 4);
        qToLittleEndian<quint32>(quint32(pictures.size()), number); // the head is added below
        e.append(number, 4);
        table += e, pictures += picture;
        ++n;
    }
    if (!n)
        return {};
    for (int i = 0; i < n; ++i)
        qToLittleEndian<quint32>(qFromLittleEndian<quint32>(table.constData() + i * 16 + 12) + 6 + n * 16, table.data() + i * 16 + 12);
    QByteArray all("\0\0\1\0", 4);
    all.append(char(n)).append('\0');
    all += table + pictures;
    QBuffer b(&all);
    b.open(QIODevice::ReadOnly);
    QImageReader reader(&b, "ico");
    QIcon icon;
    for (int i = 0; i < n; ++i)
        if (reader.jumpToImage(i))
            if (const QImage p = reader.read(); !p.isNull())
                icon.addPixmap(QPixmap::fromImage(p));
    return icon;
}

/// A text of the part about the version: its name, and the text itself at the next place that can be divided by four
QString textFrom(const QByteArray &version, const char *name)
{
    QByteArray key;
    for (const char *c = name; *c; ++c)
        key.append(*c).append('\0');
    key.append("\0\0", 2);
    const auto i = version.indexOf(key);
    if (i < 0)
        return {};
    qsizetype p = (i + key.size() + 3) & ~qsizetype(3);
    QString s;
    for (; p + 1 < version.size() && s.size() < 200; p += 2) {
        const QChar c(quint16(quint8(version[p]) | quint8(version[p + 1]) << 8));
        if (c.isNull())
            break;
        s += c;
    }
    return s.trimmed();
}
}

WindowsFile WindowsFile::read(const QString &file)
{
    const Resources r(file);
    WindowsFile f;
    f.icon = iconFrom(r);
    const auto version = r.find(16);
    f.name = textFrom(version, "FileDescription");
    if (f.name.isEmpty())
        f.name = textFrom(version, "ProductName");
    f.company = textFrom(version, "CompanyName");
    f.version = textFrom(version, "ProductVersion");
    return f;
}

bool WindowsFile::fits(const QString &mimeType)
{
    static const QStringList own{"application/x-msdownload", "application/vnd.microsoft.portable-executable", "application/x-dosexec", "application/x-ms-dos-executable"};
    return own.contains(mimeType);
}
}
