// SPDX-License-Identifier: GPL-2.0-or-later
// Sound, printers, devices and Bluetooth
#include "checks.h"
#include "system.h"
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

using namespace Lin09;

// ---------------------------------------------------------------- sound

namespace
{
struct Audio {
    QString id, name;
    bool muted = false, plugged = true;
    int percent = 100;
};
}

/// Everything of a kind that the sound service knows: "sinks", "sources", "sink-inputs"
static void audio(QObject *context, const QString &kind, std::function<void(const QList<Audio> &)> then)
{
    ask(context, "pactl", {"-f", "json", "list", kind}, [=](int, const QString &out) {
        QList<Audio> l;
        const auto all = QJsonDocument::fromJson(out.toUtf8()).array();
        for (const auto &v : all) {
            const auto o = v.toObject();
            const bool program = !o.contains("name");
            Audio a;
            a.id = program ? QString::number(o["index"].toInt()) : o["name"].toString();
            a.name = program ? o["properties"].toObject()["application.name"].toString("A program") : o["description"].toString();
            a.muted = o["mute"].toBool();
            const auto volume = o["volume"].toObject();
            int loudest = volume.isEmpty() ? 100 : 0;
            for (const auto &channel : volume)
                loudest = qMax(loudest, channel.toObject()["value_percent"].toString().remove('%').toInt());
            a.percent = loudest;
            const auto ports = o["ports"].toArray();
            for (const auto &p : ports)
                if (p.toObject()["name"] == o["active_port"])
                    a.plugged = p.toObject()["availability"] != "not available";
            // the ones that stand for "no device", and those that listen to a loudspeaker
            if (!a.id.startsWith("auto_null") && !a.id.endsWith(".monitor"))
                l << a;
        }
        then(l);
    });
}

/// The device that programs use, and the others
static void standard(QObject *context, bool recording, std::function<void(const Audio &, const QList<Audio> &)> then)
{
    ask(context, "pactl", {recording ? "get-default-source" : "get-default-sink"}, [=](int, const QString &name) {
        audio(context, recording ? "sources" : "sinks", [=](const QList<Audio> &l) {
            for (const auto &a : l)
                if (a.id == name)
                    return then(a, l);
            then({}, l);
        });
    });
}

QList<Check> audioChecks(bool recording)
{
    const QString kind = recording ? "source" : "sink", it = recording ? "@DEFAULT_SOURCE@" : "@DEFAULT_SINK@";
    QList<Check> l;
    l << Check{
        .doing = "Checking the sound service",
        .problem = "The sound service does not run",
        .look = command("pactl", {"info"}, [](int code, const QString &) { return code ? "Programs get no answer from it." : QString(); }),
        .fixing = "Starting the sound service",
        .fix = [](QObject *o, Answer answer, Progress) {
            ask(o, "systemctl", {"--user", "restart", "pipewire.service", "pipewire-pulse.service", "wireplumber.service"}, [=](int code, const QString &out) {
                QTimer::singleShot(2500, o, [=] { answer(code ? out : QString()); }); // it needs a moment to find the devices
            });
        },
        .advice = "Restart the computer. If that does not help, the Event Viewer shows what the sound service reports.",
        .link = "run:lin09-events",
        .linkText = "Open the Event Viewer",
        .essential = true,
    };
    l << Check{
        .doing = recording ? "Looking for microphones" : "Looking for loudspeakers and headphones",
        .problem = recording ? "No microphone was found" : "No loudspeakers or headphones were found",
        .look = [=](QObject *o, Answer answer, Progress) {
            audio(o, kind + 's', [=](const QList<Audio> &l) { answer(l.isEmpty() ? QStringLiteral("The computer reports no device for this.") : QString()); });
        },
        .advice = recording ? "Connect a microphone or a headset. A device that is connected already may need a restart of the computer."
                            : "Connect loudspeakers or headphones, and turn them on. A device that is connected already may need a restart of the computer.",
        .link = "devicemanager",
        .linkText = "Open the Device Manager",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the default device",
        .problem = recording ? "Programs listen to a microphone that is not plugged in" : "Programs play on a device that is not plugged in",
        .look = [=](QObject *o, Answer answer, Progress) {
            standard(o, recording, [=](const Audio &a, const QList<Audio> &all) {
                const bool other = std::any_of(all.begin(), all.end(), [&](const Audio &b) { return b.plugged && b.id != a.id; });
                answer((a.id.isEmpty() || !a.plugged) && other ? a.id.isEmpty() ? QStringLiteral("No device is chosen.") : a.name : QString());
            });
        },
        .fixing = "Choosing a device that is plugged in",
        .fix = [=](QObject *o, Answer answer, Progress progress) {
            standard(o, recording, [=](const Audio &a, const QList<Audio> &all) {
                for (const auto &b : all)
                    if (b.plugged && b.id != a.id)
                        return command("pactl", {"set-default-" + kind, b.id})(o, answer, progress);
                answer("There is no other device.");
            });
        },
        .advice = "Plug in the device, or choose another one.",
        .link = "sound",
        .linkText = "Open Sound",
    };
    l << Check{
        .doing = recording ? "Checking the microphone" : "Checking the volume",
        .problem = recording ? "The microphone is turned off" : "The sound is turned off",
        .look = [=](QObject *o, Answer answer, Progress) { standard(o, recording, [=](const Audio &a, const QList<Audio> &) { answer(a.muted ? a.name + " is muted." : QString()); }); },
        .fixing = recording ? "Turning the microphone on" : "Turning the sound on",
        .fix = command("pactl", {"set-" + kind + "-mute", it, "0"}),
        .advice = recording ? "Turn the microphone on in Sound." : "Click the loudspeaker near the clock, and then the blue sign below the slider.",
        .link = "sound",
        .linkText = "Open Sound",
    };
    l << Check{
        .doing = recording ? "Checking how sensitive the microphone is" : "Checking how loud the device plays",
        .problem = recording ? "The microphone is set so low that nobody hears you" : "The volume is so low that nothing can be heard",
        .look = [=](QObject *o, Answer answer, Progress) { standard(o, recording, [=](const Audio &a, const QList<Audio> &) { answer(!a.id.isEmpty() && a.percent < 8 ? QString("%1 is at %2%.").arg(a.name).arg(a.percent) : QString()); }); },
        .fixing = "Changing the level",
        .fix = command("pactl", {"set-" + kind + "-volume", it, recording ? "70%" : "40%"}),
        .advice = "Change the level in Sound.",
        .link = "sound",
        .linkText = "Open Sound",
    };
    if (recording)
        l << Check{
            .doing = "Listening for a second",
            .problem = "The microphone sends only silence",
            .look = [](QObject *o, Answer answer, Progress) {
                // what is heard is only looked at for being all zero, and never kept
                auto *p = processOf(o);
                p->start("parec", {"--device=@DEFAULT_SOURCE@", "--raw", "--format=s16le", "--rate=16000", "--channels=1", "--latency-msec=50"});
                QTimer::singleShot(1500, p, [=] {
                    const auto heard = p->readAllStandardOutput();
                    p->disconnect();
                    p->terminate();
                    p->waitForFinished(500);
                    p->deleteLater();
                    answer(heard.size() > 8000 && heard.count('\0') == heard.size() ? QStringLiteral("Not even a noise arrives.") : QString());
                });
            },
            .advice = "Many headsets and laptops have a switch or a key that turns the microphone off. If there is another microphone, choose it in Sound.",
            .link = "sound",
            .linkText = "Open Sound",
        };
    else
        l << Check{
            .doing = "Checking the volume of programs",
            .problem = "A program is muted",
            .look = [](QObject *o, Answer answer, Progress) {
                audio(o, "sink-inputs", [=](const QList<Audio> &l) {
                    QStringList names;
                    for (const auto &a : l)
                        if (a.muted && !names.contains(a.name))
                            names << a.name;
                    answer(names.join(", "));
                });
            },
            .fixing = "Turning the sound of the program on",
            .fix = [](QObject *o, Answer answer, Progress) {
                audio(o, "sink-inputs", [=](const QList<Audio> &l) {
                    for (const auto &a : l)
                        if (a.muted)
                            QProcess::startDetached("pactl", {"set-sink-input-mute", a.id, "0"});
                    QTimer::singleShot(400, o, [=] { answer({}); });
                });
            },
            .advice = "Open the Volume Mixer, and turn the sound of the program on.",
            .link = "run:lin09-mixer",
            .linkText = "Open the Volume Mixer",
        };
    return l;
}

// ---------------------------------------------------------------- printers

/// The word between "printer" and "is" or "disabled" in the lines that @p match, for example "Office_Laser"
static QStringList printers(const QString &output, const QString &match)
{
    QStringList l;
    const auto lines = output.split('\n');
    for (const auto &line : lines)
        if (line.contains(match))
            l << (line.startsWith("printer ") ? line.section(' ', 1, 1) : line.section(' ', 0, 0));
    return l;
}

QList<Check> printerChecks()
{
    const auto names = [](const QStringList &l) { return QString(l.join(", ")).replace('_', ' '); };
    QList<Check> l;
    l << Check{
        .doing = "Checking the print service",
        .problem = "The print service does not run",
        .look = command("lpstat", {"-r"}, [](int, const QString &out) { return out.contains("is running") ? QString() : QStringLiteral("It does not answer."); }),
        .fixing = "Starting the print service",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "cups.service", [=](const QString &e) { QTimer::singleShot(1500, o, [=] { answer(e); }); }); },
        .admin = true,
        .advice = "Turn \"Printing\" on in Lin09 Features.",
        .link = "features",
        .linkText = "Turn Lin09 features on or off",
        .essential = true,
    };
    l << Check{
        .doing = "Looking for printers",
        .problem = "No printer is installed",
        .look = command("lpstat", {"-e"}, [](int, const QString &out) { return out.trimmed().isEmpty() ? QStringLiteral("The list of printers is empty.") : QString(); }),
        .advice = "Turn the printer on, connect it with its cable or with your network, and add it.",
        .link = "printers",
        .linkText = "Add a printer",
        .essential = true,
        .seconds = 20,
    };
    l << Check{
        .doing = "Checking the default printer",
        .problem = "No printer is the default printer",
        .look = command("lpstat", {"-d"}, [](int, const QString &out) { return out.contains(": ") ? QString() : QStringLiteral("Programs do not know where to print."); }),
        .fixing = "Choosing the default printer",
        .fix = [](QObject *o, Answer answer, Progress progress) {
            ask(o, "lpstat", {"-e"}, [=](int, const QString &out) { command("lpoptions", {"-d", out.section('\n', 0, 0).trimmed()})(o, answer, progress); });
        },
        .advice = "Right-click the printer in Devices and Printers, and then click \"Set as default printer\".",
        .link = "devices",
        .linkText = "Open Devices and Printers",
    };
    l << Check{
        .doing = "Checking whether a printer is paused",
        .problem = "A printer is paused",
        .look = command("lpstat", {"-p"}, [names](int, const QString &out) { return names(printers(out, " disabled ")); }),
        .fixing = "Continuing",
        .fix = [](QObject *o, Answer answer, Progress progress) {
            ask(o, "lpstat", {"-p"}, [=](int, const QString &out) { command("pkexec", QStringList{"cupsenable"} + printers(out, " disabled "))(o, answer, progress); });
        },
        .admin = true,
        .advice = "Open the printer in Printers, and then click \"Resume\".",
        .link = "printers",
        .linkText = "Open Printers",
    };
    l << Check{
        .doing = "Checking whether a printer takes documents",
        .problem = "A printer takes no new documents",
        .look = command("lpstat", {"-a"}, [names](int, const QString &out) { return names(printers(out, "not accepting")); }),
        .fixing = "Letting it take documents again",
        .fix = [](QObject *o, Answer answer, Progress progress) {
            ask(o, "lpstat", {"-a"}, [=](int, const QString &out) { command("pkexec", QStringList{"cupsaccept"} + printers(out, "not accepting"))(o, answer, progress); });
        },
        .admin = true,
        .advice = "Open the printer in Printers.",
        .link = "printers",
        .linkText = "Open Printers",
    };
    l << Check{
        .doing = "Asking the printers for messages",
        .problem = "A printer reports a problem",
        .look = command("lpstat", {"-l", "-p"},
                        [names](int, const QString &out) {
                            static const QList<QPair<QString, QString>> words{{"offline", "it can't be reached"}, {"media-empty", "there is no paper"}, {"media-needed", "there is no paper"}, {"media-jam", "paper is stuck"}, {"toner-empty", "the toner is empty"},
                                                                              {"marker-supply-empty", "the ink is empty"}, {"door-open", "a door is open"}, {"cover-open", "a cover is open"}, {"connecting-to-device", "it does not answer"}, {"timed-out", "it does not answer"}};
                            QStringList found;
                            QString name;
                            const auto lines = out.split('\n');
                            for (const auto &line : lines)
                                if (line.startsWith("printer "))
                                    name = line.section(' ', 1, 1);
                                else if (line.trimmed().startsWith("Alerts:"))
                                    for (const auto &[word, text] : words)
                                        if (line.contains(word)) {
                                            found << name + ": " + text;
                                            break;
                                        }
                            return names(found);
                        }),
        .advice = "Look at the printer: its display or its lights say what it needs. Turn it off and on again when it does not answer.",
        .link = "devices",
        .linkText = "Open Devices and Printers",
    };
    l << Check{
        .doing = "Looking for documents that are stuck",
        .problem = "Documents are waiting to be printed",
        .look = command("lpstat", {"-o"}, [](int, const QString &out) { return out.isEmpty() ? QString() : plural(out.count('\n') + 1, "document") + " in the queue."; }),
        .fixing = "Deleting the waiting documents",
        .fix = command("cancel", {"-a"}),
        .question = "A document that can't be printed holds up all others. This deletes your waiting documents from the queue. Your files stay, and you can print them again.",
        .advice = "Turn the printer off and on again, and then look whether the documents are printed.",
        .link = "devices",
        .linkText = "Open Devices and Printers",
    };
    return l;
}

// ---------------------------------------------------------------- devices

QList<Check> deviceChecks()
{
    /// Lines of the kernel since the computer was started
    const auto kernel = [](const QString &words, std::function<QString(const QStringList &)> judge) {
        return command("journalctl", {"-k", "-b", "-q", "-o", "cat", "--no-pager", "-g", words, "-n", "200"}, [judge](int code, const QString &out) { return code || out.isEmpty() ? QString() : judge(out.split('\n')); });
    };
    QList<Check> l;
    l << Check{
        .doing = "Looking for new hardware",
        .problem = "The service that looks after devices does not answer",
        .look = command("udevadm", {"settle", "--timeout=8"}, [](int code, const QString &) { return code ? QStringLiteral("It is busy for a long time.") : QString(); }),
        .advice = "Restart the computer. If it stays, unplug the devices one by one to find the one that causes it.",
    };
    l << Check{
        .doing = "Looking for devices without their software",
        .problem = "The software for a device is missing",
        .look = kernel("firmware",
                       [](const QStringList &lines) {
                           QStringList found;
                           static const QRegularExpression words("(?:Direct firmware load for|failed to load(?: firmware)?|firmware: failed to load|Failed to load firmware \"?)\\s*([\\w./-]+)", QRegularExpression::CaseInsensitiveOption);
                           for (const auto &line : lines)
                               if (const auto m = words.match(line); m.hasMatch() && !found.contains(m.captured(1)) && !line.contains("regulatory.db"))
                                   found << m.captured(1);
                           return found.mid(0, 6).join(", ");
                       }),
        .advice = "New devices often get their software with an update. Install all updates, and then restart the computer. A device that works in spite of this message needs nothing.",
        .link = "update",
        .linkText = "Open Lin09 Update",
    };
    l << Check{
        .doing = "Looking for USB devices that do not answer",
        .problem = "A USB device does not work",
        .look = kernel("unable to enumerate USB device|device descriptor read|device not accepting address|Not enough bandwidth",
                       [](const QStringList &lines) {
                           QStringList ports;
                           static const QRegularExpression port("usb ([\\d.-]+)");
                           for (const auto &line : lines)
                               if (const auto m = port.match(line); m.hasMatch() && !ports.contains(m.captured(1)))
                                   ports << m.captured(1);
                           return "Port " + ports.join(", ");
                       }),
        .advice = "Unplug the device, wait a moment, and plug it in again, directly into the computer and not into a hub. Try another cable, too.",
        .link = "devicemanager",
        .linkText = "Open the Device Manager",
    };
    l << Check{
        .doing = "Checking the drives",
        .problem = "A drive is about to fail",
        .look = now([] {
            QStringList bad;
            const auto all = Bus{"org.freedesktop.UDisks2", "/org/freedesktop/UDisks2"}.managed("/org/freedesktop/UDisks2");
            for (const auto &o : all) {
                const auto name = o.value("org.freedesktop.UDisks2.Drive").value("Model").toString();
                if (o.value("org.freedesktop.UDisks2.Drive.Ata").value("SmartFailing").toBool() || !o.value("org.freedesktop.UDisks2.NVMe.Controller").value("SmartCriticalWarning").toStringList().isEmpty())
                    bad << name;
            }
            return bad.join(", ");
        }),
        .advice = "Copy your files to another drive now. Then have this drive replaced.",
        .link = "run:lin09-disks",
        .linkText = "Open Disk Management",
    };
    l << Check{
        .doing = "Looking for drives with errors",
        .problem = "A drive could not read or write everything",
        .look = kernel("I/O error, dev|critical medium error|Buffer I/O error on dev",
                       [](const QStringList &lines) {
                           QStringList drives;
                           static const QRegularExpression name("dev (sd[a-z]+|nvme\\d+n\\d+|mmcblk\\d+)");
                           for (const auto &line : lines)
                               if (const auto m = name.match(line); m.hasMatch() && !drives.contains(m.captured(1)))
                                   drives << m.captured(1);
                           return drives.join(", ");
                       }),
        .advice = "This happens when a stick is pulled out too early. If it is a drive inside of the computer, copy your files to another one now.",
        .link = "run:lin09-disks",
        .linkText = "Open Disk Management",
    };
    return l;
}

// ---------------------------------------------------------------- Bluetooth

/// The switches for radio that the computer has: one line for each that blocks Bluetooth
static bool blocked(const char *how)
{
    const QDir dir("/sys/class/rfkill");
    const auto all = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto &r : all)
        if (firstLine(dir.filePath(r + "/type")) == "bluetooth" && firstLine(dir.filePath(r + '/' + how)) == "1")
            return true;
    return false;
}

/// The first Bluetooth adapter
static QString adapter()
{
    const auto all = Bus{"org.bluez", "/"}.managed();
    for (auto i = all.begin(); i != all.end(); ++i)
        if (i->contains("org.bluez.Adapter1"))
            return i.key().path();
    return {};
}

QList<Check> bluetoothChecks()
{
    static const char face[] = "org.bluez.Adapter1";
    QList<Check> l;
    l << Check{
        .doing = "Looking for a Bluetooth adapter",
        .problem = "This computer has no Bluetooth",
        .look = now([] { return QDir("/sys/class/bluetooth").isEmpty() && !blocked("soft") && !blocked("hard") ? QStringLiteral("No adapter was found.") : QString(); }),
        .advice = "In some computers Bluetooth is turned off in the setup that you reach before the system starts. A small USB adapter brings Bluetooth to a computer without it.",
        .link = "devicemanager",
        .linkText = "Open the Device Manager",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the switch for radio",
        .problem = "Bluetooth is turned off with a switch or a key of the computer",
        .look = now([] { return blocked("hard") ? QStringLiteral("The computer blocks its radio.") : QString(); }),
        .advice = "Look for a small switch at the edge of the computer, or for a key with an airplane or an antenna on it.",
        .essential = true,
    };
    l << Check{
        .doing = "Checking airplane mode",
        .problem = "Bluetooth is turned off",
        .look = now([] { return blocked("soft") ? QStringLiteral("Airplane mode, or Bluetooth itself.") : QString(); }),
        .fixing = "Turning Bluetooth on",
        .fix = command("rfkill", {"unblock", "bluetooth"}),
        .advice = "Click the Bluetooth sign near the clock.",
        .link = "bluetooth",
        .linkText = "Open Bluetooth",
        .essential = true,
    };
    l << Check{
        .doing = "Checking the Bluetooth service",
        .problem = "The Bluetooth service does not run",
        .look = now([] { return Units::state("bluetooth.service") == "active" && !adapter().isEmpty() ? QString() : QStringLiteral("It knows no adapter."); }),
        .fixing = "Starting the Bluetooth service",
        .fix = [](QObject *o, Answer answer, Progress) { Units::restart(o, "bluetooth.service", [=](const QString &e) { QTimer::singleShot(2000, o, [=] { answer(e); }); }); },
        .admin = true,
        .advice = "Turn \"Bluetooth\" on in Lin09 Features, and then restart the computer.",
        .link = "features",
        .linkText = "Turn Lin09 features on or off",
        .essential = true,
    };
    l << Check{
        .doing = "Checking whether the adapter is on",
        .problem = "The Bluetooth adapter is turned off",
        .look = now([] { return Bus{"org.bluez", adapter()}.get(face, "Powered").toBool() ? QString() : QStringLiteral("It can't find other devices."); }),
        .fixing = "Turning the adapter on",
        .fix = [](QObject *o, Answer answer, Progress) {
            const auto e = Bus{"org.bluez", adapter()}.set(face, "Powered", true);
            QTimer::singleShot(800, o, [=] { answer(e); });
        },
        .advice = "Click the Bluetooth sign near the clock.",
        .link = "bluetooth",
        .linkText = "Open Bluetooth",
        .essential = true,
    };
    l << Check{
        .doing = "Checking your Bluetooth devices",
        .problem = "A device that you use is not connected",
        .look = now([] {
            QStringList away;
            const auto all = Bus{"org.bluez", "/"}.managed();
            for (const auto &o : all)
                if (const auto d = o.value("org.bluez.Device1"); d["Paired"].toBool() && !d["Connected"].toBool())
                    away << d["Alias"].toString();
            return away.join(", ");
        }),
        .advice = "Turn the device on, charge its battery, and hold it near the computer. If it stays away, remove it in Bluetooth and add it again.",
        .link = "bluetooth",
        .linkText = "Open Bluetooth",
    };
    return l;
}
