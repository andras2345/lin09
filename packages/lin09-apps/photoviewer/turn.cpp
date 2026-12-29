// SPDX-License-Identifier: GPL-2.0-or-later
// Turns a picture on the disk without making it worse: a photo only gets another "this side up", formats without loss are written again
#include "canvas.h"
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QtEndian>

static int turned(int orientation, int degrees)
{
    static const int next[] = {0, 6, 7, 8, 5, 2, 3, 4, 1}; // after a quarter turn clockwise
    for (; degrees > 0; degrees -= 90)
        orientation = next[orientation];
    return orientation;
}

/// Changes the orientation in the Exif block of a JPEG file, or adds one
static bool turnJpeg(QByteArray &d, int degrees)
{
    auto *b = reinterpret_cast<uchar *>(d.data());
    qsizetype i = 2, put = 2;
    while (i + 4 <= d.size() && b[i] == 0xff && b[i + 1] != 0xda) {
        const int kind = b[i + 1], size = qFromBigEndian<quint16>(b + i + 2);
        if (kind == 0xe0)
            put = i + 2 + size; // a new block goes behind the JFIF one
        if (kind != 0xe1 || size < 16 || i + 2 + size > d.size() || d.mid(i + 4, 6) != QByteArray("Exif\0\0", 6)) {
            i += 2 + size;
            continue;
        }
        const qsizetype t = i + 10, room = size - 8; // the TIFF part and its length
        const bool little = b[t] == 'I';
        const auto two = [&](qsizetype at) { return little ? qFromLittleEndian<quint16>(b + at) : qFromBigEndian<quint16>(b + at); };
        const auto four = [&](qsizetype at) { return little ? qFromLittleEndian<quint32>(b + at) : qFromBigEndian<quint32>(b + at); };
        const auto set2 = [&](uchar *at, quint16 v) { little ? qToLittleEndian(v, at) : qToBigEndian(v, at); };
        const auto set4 = [&](uchar *at, quint32 v) { little ? qToLittleEndian(v, at) : qToBigEndian(v, at); };
        const qsizetype dir = four(t + 4);
        if (dir < 8 || dir + 2 > room)
            return false;
        const int n = two(t + dir);
        if (dir + 2 + n * 12 + 4 > room)
            return false;
        for (int k = 0; k < n; ++k) {
            const qsizetype e = t + dir + 2 + k * 12;
            if (two(e) == 0x0112) {
                const int now = two(e + 8);
                set2(b + e + 8, turned(now >= 1 && now <= 8 ? now : 1, degrees));
                return true;
            }
        }
        // no orientation yet: the directory moves to the end of the block, with one entry more, in the order of the numbers
        QByteArray fresh(2 + (n + 1) * 12 + 4, 0);
        auto *f = reinterpret_cast<uchar *>(fresh.data());
        set2(f, n + 1);
        int at = 0;
        bool done = false;
        for (int k = 0; k <= n; ++k) {
            if (!done && (k == n || two(t + dir + 2 + k * 12) > 0x0112)) {
                uchar *e = f + 2 + at++ * 12;
                set2(e, 0x0112), set2(e + 2, 3), set4(e + 4, 1), set2(e + 8, turned(1, degrees));
                done = true;
            }
            if (k < n)
                memcpy(f + 2 + at++ * 12, b + t + dir + 2 + k * 12, 12);
        }
        memcpy(f + 2 + (n + 1) * 12, b + t + dir + 2 + n * 12, 4);
        const qsizetype pad = room % 2;
        if (size + pad + fresh.size() > 0xffff)
            return false;
        set4(b + t + 4, quint32(room + pad));
        qToBigEndian<quint16>(quint16(size + pad + fresh.size()), b + i + 2);
        d.insert(t + room, QByteArray(pad, 0) + fresh);
        return true;
    }
    QByteArray block("\xff\xe1\x00\x22" "Exif\0\0" "MM\0*\0\0\0\x08" "\0\x01" "\x01\x12\0\x03\0\0\0\x01\0\0\0\0" "\0\0\0\0", 36);
    block[29] = char(turned(1, degrees));
    d.insert(put, block);
    return true;
}

QString turnFile(const QString &file, int degrees)
{
    const QFileInfo info(file);
    if (!info.isWritable())
        return "The file is read-only.";
    QImageReader r(file);
    r.setDecideFormatFromContent(true);
    const auto format = r.format();
    QSaveFile out(file);
    out.setDirectWriteFallback(true);
    if (format == "jpeg" || format == "jpg") {
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly))
            return in.errorString();
        auto d = in.readAll();
        in.close();
        if (!turnJpeg(d, degrees))
            return "The information in this photo is damaged.";
        if (!out.open(QIODevice::WriteOnly) || out.write(d) != d.size() || !out.commit())
            return out.errorString();
        return {};
    }
    static const QList<QByteArray> lossless{"png", "bmp", "tiff", "tif", "webp", "ppm", "pgm", "pbm", "tga", "xpm", "qoi"};
    if (!lossless.contains(format) || (r.supportsAnimation() && r.imageCount() > 1))
        return "Pictures of this format can only be saved with a loss of quality.";
    r.setAutoTransform(true);
    const auto image = r.read().transformed(QTransform().rotate(degrees));
    if (image.isNull())
        return r.errorString();
    if (!out.open(QIODevice::WriteOnly))
        return out.errorString();
    QImageWriter w(&out, format);
    if (format == "webp")
        w.setQuality(100); // that means: without loss
    if (!w.write(image))
        return w.errorString();
    return out.commit() ? QString() : out.errorString();
}
