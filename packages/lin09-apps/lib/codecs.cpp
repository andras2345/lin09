// SPDX-License-Identifier: GPL-2.0-or-later
#include "codecs.h"
#include "system.h"
#include <QFile>
#include <QLocale>
#include <QRegularExpression>
#include <QtEndian>

namespace Lin09::Codecs
{
static const QString package = "libavcodec-freeworld"; // it stands beside the library of Fedora, and all programs take it first

/// What this package decodes and Fedora's doesn't: the difference between "ffmpeg -codecs" with one and with the other. H.264 is here
/// too, because Fedora's codec for it, OpenH264, plays only a part of the files.
static const QStringList &extra()
{
    static const auto l = QString("h264 aac_latm adpcm_circus adpcm_ima_escape adpcm_ima_hvqm2 adpcm_ima_hvqm4 adpcm_ima_magix adpcm_ima_pda adpcm_ima_xbox adpcm_n64 "
                                  "adpcm_psxc adpcm_sanyo agm ahx aptx aptx_hd atrac9 avrn avrp avs avui cavs cfhd cllc comfortnoise cri dsd_lsbf_planar dsd_msbf_planar dst dxv "
                                  "eac3 fastaudio fic fraps frwu g2m g728 hevc imm4 imm5 jpegxl_anim lead magicyuv mobiclip mp4als mss2 notchlc osq pdv pixlet ralf rtv1 rv30 rv40 "
                                  "rv60 scpr sga sheervideo vbn vc1 vc1image vmix vvc webp_anim wmalossless wmapro wmv3 wmv3image xma1 xma2").split(' ');
    return l;
}

/// The names that people know; the others keep the ones of FFmpeg
static QString nameOf(const QString &id, const QString &name)
{
    static const QHash<QString, QString> known{{"h264", "H.264"}, {"hevc", "H.265 (HEVC)"}, {"vvc", "H.266 (VVC)"}, {"eac3", "Dolby Digital Plus"}, {"vc1", "Windows Media Video 9"},
        {"wmv3", "Windows Media Video 9"}, {"wmapro", "Windows Media Audio Professional"}, {"rv30", "RealVideo"}, {"rv40", "RealVideo"}, {"rv60", "RealVideo"}, {"cfhd", "GoPro CineForm"}};
    return known.value(id, name);
}

bool there() { return output("rpm", {"-q", "--qf", "yes", package}) == "yes"; }

/// A program that was started before the download goes on with Fedora's library
static bool inUse()
{
    QFile maps("/proc/self/maps");
    return maps.open(QIODevice::ReadOnly) && maps.readAll().contains("/ffmpeg/libavcodec");
}

void turn(QObject *context, bool on, std::function<void(const QString &)> then)
{
    runLater(context, "pkexec", {"/usr/libexec/lin09-settings-helper", "codecs", on ? "yes" : "no"}, [then](int code, const QString &out) {
        then(!code ? QString() : code == 126 || code == 127 || out.isEmpty() ? cancelled : out);
    });
}

QString about() { return "They come from RPM Fusion, which offers programs that Fedora leaves out. You can remove them again under \"Turn Lin09 features on or off\" in the Control Panel."; }

bool neededForPicture(const QString &file)
{
    static const QList<QByteArray> brands{"heic", "heix", "heim", "heis", "hevc", "hevx", "hevm", "hevs"};
    QFile f(file);
    if (inUse() || !f.open(QIODevice::ReadOnly))
        return false;
    // it begins with a box: its size, "ftyp", the brand, a number, and all other brands that fit
    const auto box = f.read(256);
    if (box.mid(4, 4) != "ftyp")
        return false;
    const auto end = qMin<qint64>(box.size(), qFromBigEndian<quint32>(box.constData()));
    for (int i = 8; i + 4 <= end; i += 4)
        if (brands.contains(box.mid(i, 4)))
            return true;
    return false;
}

void needed(QObject *context, const QString &file, std::function<void(const QString &)> then)
{
    if (inUse())
        return then({});
    // not ffprobe: it says nothing when a codec refuses to work, as the empty one for H.264 does that Fedora comes with.
    // A server gets 10 seconds to answer.
    runLater(context, "ffmpeg", {"-nostdin", "-hide_banner", "-rw_timeout", "10000000", "-i", file}, [context, then](int, const QString &out) {
        static const QRegularExpression stream("^ *Stream #.*?: (?:Video|Audio): (\\w+)", QRegularExpression::MultilineOption);
        QStringList used;
        for (const auto &m : stream.globalMatch(out))
            if (extra().contains(m.captured(1)))
                used << m.captured(1);
        if (used.isEmpty())
            return then({});
        runLater(context, "ffmpeg", {"-nostdin", "-hide_banner", "-codecs"}, [used, then](int, const QString &out) {
            QStringList names;
            for (const auto &id : used) {
                const auto line = QRegularExpression("^ (\\S)\\S{5} " + id + " +([^\\n]*?)( \\(decoders:[^)]*\\))?( \\(encoders:[^)]*\\))?$", QRegularExpression::MultilineOption).match(out);
                // somebody may have all codecs from elsewhere already. Then the file is damaged.
                const bool decodes = line.captured(1) == "D" && (id != "h264" || line.captured(3).contains(" h264 "));
                if (there() || !decodes)
                    names << nameOf(id, line.captured(2));
            }
            names.removeDuplicates();
            then(QLocale(QLocale::English).createSeparatedList(names));
        });
    });
}
}
