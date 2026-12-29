// SPDX-License-Identifier: GPL-2.0-or-later
// "Sound": the speakers and microphones, which of them programs use, and the sounds of events
#include "sheets.h"
#include "system.h"
#include <QAbstractItemDelegate>
#include <QComboBox>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>

using namespace Lin09;

namespace
{
/// A loudspeaker or a microphone, as "pactl" describes it
struct Device {
    QString id, name, card, icon, port, cardName;
    QList<QPair<QString, QString>> ports; ///< sockets of the device, with names
    QList<int> loud;                      ///< one for each channel, in percent
    QStringList channels;
    bool muted = false, usual = false, there = true;
    bool operator==(const Device &) const = default;
    int percent() const { return loud.isEmpty() ? 0 : *std::max_element(loud.begin(), loud.end()); }
};

QJsonArray list(const char *what) { return QJsonDocument::fromJson(output("pactl", {"-f", "json", "list", what}).toUtf8()).array(); }

QList<Device> devices(bool input)
{
    QList<Device> all;
    const auto usual = output("pactl", {input ? "get-default-source" : "get-default-sink"}).trimmed();
    for (const auto &v : list(input ? "sources" : "sinks")) {
        const auto o = v.toObject(), p = o["properties"].toObject();
        if (input && (p["device.class"].toString() == "monitor" || o["name"].toString().endsWith(".monitor")))
            continue;
        if (o["name"].toString().startsWith("auto_null")) // the sound server makes up a device when there is none
            continue;
        Device d;
        d.id = o["name"].toString();
        d.port = o["active_port"].toString();
        QString jack;
        for (const auto &x : o["ports"].toArray()) {
            const auto q = x.toObject();
            const bool in = q["availability"].toString() != "not available";
            if (in || q["name"].toString() == d.port)
                d.ports << qMakePair(q["name"].toString(), q["description"].toString());
            if (q["name"].toString() == d.port)
                jack = q["description"].toString(), d.there = in;
        }
        d.card = p["alsa.card_name"].toString();
        if (d.card.isEmpty())
            d.card = p["device.product.name"].toString();
        const auto about = o["description"].toString();
        d.name = jack.isEmpty() ? about : jack;
        if (d.card.isEmpty())
            d.card = jack.isEmpty() ? p["device.api"].toString().toUpper() : about;
        d.cardName = p["device.name"].toString();
        const auto form = (p["device.form_factor"].toString() + " " + d.port + " " + d.id).toLower();
        d.icon = input ? "audio-input-microphone" : form.contains("headphone") || form.contains("headset") ? "audio-headphones" : form.contains("hdmi") || form.contains("displayport") ? "video-display" : "audio-speakers";
        const auto volume = o["volume"].toObject();
        for (auto i = volume.begin(); i != volume.end(); ++i)
            d.channels << i.key(), d.loud << i.value().toObject()["value_percent"].toString().remove('%').trimmed().toInt();
        d.muted = o["mute"].toBool();
        d.usual = d.id == usual;
        all << d;
    }
    return all;
}

/// How loud a device is right now, for the green bars. The sound is only measured, never kept.
class Meter : public QProcess
{
public:
    Meter(const Device &d, bool input, QObject *parent) : QProcess(parent)
    {
        connect(this, &QProcess::readyReadStandardOutput, this, [this] {
            const auto data = readAllStandardOutput();
            const auto *x = reinterpret_cast<const qint16 *>(data.constData());
            int top = 0;
            for (qsizetype i = 0; i < data.size() / 2; ++i)
                top = qMax(top, std::abs(int(x[i])));
            // steps of three decibels, as the ear hears them
            level = top < 30 ? 0 : qBound(0, 10 + qRound(20 * std::log10(top / 32768.) / 4.5), 10);
        });
        start("parec", {"--device=" + d.id + (input ? "" : ".monitor"), "--format=s16le", "--rate=8000", "--channels=1", "--latency-msec=60", "--client-name=Lin09", "--property=media.role=production", "--property=node.passive=true"});
    }
    ~Meter() override
    {
        disconnect();
        kill();
        waitForFinished(300);
    }
    int level = 0;
};

class Painter : public QAbstractItemDelegate
{
public:
    enum { Card = Qt::UserRole, State, Usual, Muted, Level };
    using QAbstractItemDelegate::QAbstractItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, 62}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(o.rect).adjusted(1.5, 1.5, -1.5, -1.5);
        if (o.state & QStyle::State_Selected) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor(0xe9f2fd)), g.setColorAt(1, QColor(0xc9dffc));
            p->setPen(QColor(0x84acdd)), p->setBrush(g), p->drawRoundedRect(r, 3, 3);
        }
        const bool muted = i.data(Muted).toBool();
        i.data(Qt::DecorationRole).value<QIcon>().paint(p, QRect(o.rect.x() + 10, o.rect.y() + 11, 40, 40), Qt::AlignCenter, muted ? QIcon::Disabled : QIcon::Normal);
        if (i.data(Usual).toBool()) { // a green disc with a check mark
            const QPointF c(o.rect.x() + 45, o.rect.y() + 45);
            p->setPen(QPen(Qt::white, 1.2)), p->setBrush(QColor(0x2f9a2c)), p->drawEllipse(c, 7.5, 7.5);
            p->setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPolyline(QPolygonF{c + QPointF(-3.2, .2), c + QPointF(-.8, 2.8), c + QPointF(3.4, -2.6)});
        }
        const int x = o.rect.x() + 62, w = o.rect.width() - 62 - 24;
        QFont f = o.font;
        const int h = QFontMetrics(f).height();
        const int top = o.rect.y() + (o.rect.height() - 3 * h) / 2;
        const QString lines[] = {i.data().toString(), i.data(Card).toString(), i.data(State).toString()};
        for (int k = 0; k < 3; ++k) {
            p->setPen(k ? QColor(0x6d6d6d) : o.palette.color(QPalette::Text));
            p->drawText(QRect(x, top + k * h, w, h), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(f).elidedText(lines[k], Qt::ElideRight, w));
        }
        for (int k = 0; k < 10; ++k) { // the bars grow from below
            p->setPen(Qt::NoPen);
            p->setBrush(k < i.data(Level).toInt() ? (k > 8 ? QColor(0xe08a1e) : QColor(0x35b135)) : QColor(0xdcdcdc));
            p->drawRect(QRectF(o.rect.right() - 17, o.rect.bottom() - 10 - k * 4.4, 9, 3));
        }
        p->restore();
    }
};

void balance(QWidget *window, const Device &d, bool input)
{
    Dialog w(window, "Balance");
    QList<QSlider *> all;
    static const QHash<QString, QString> names{{"front-left", "Left"}, {"front-right", "Right"}, {"mono", "Volume"}, {"front-center", "Center"}, {"rear-left", "Rear left"}, {"rear-right", "Rear right"}, {"side-left", "Side left"}, {"side-right", "Side right"}, {"lfe", "Subwoofer"}};
    for (int i = 0; i < d.channels.size(); ++i) {
        auto *s = PropertySheet::slider(w.body(), names.value(d.channels[i], d.channels[i]), {}, {}, 0, 100, qMin(100, d.loud[i]));
        s->setMinimumWidth(180);
        all << s;
    }
    const auto set = [=] {
        QStringList args{input ? "set-source-volume" : "set-sink-volume", d.id};
        for (auto *s : all)
            args << QString::number(s->value()) + "%";
        QProcess::startDetached("pactl", args);
    };
    for (auto *s : all)
        QObject::connect(s, &QSlider::valueChanged, &w, set);
    w.addButton("OK", true);
    w.addButton("Cancel");
    if (w.choose() != 0) {
        for (int i = 0; i < all.size(); ++i)
            all[i]->setValue(d.loud[i]);
        set();
    }
}

void test(const Device &d)
{
    // first the left and then the right loudspeaker
    const auto sound = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "sounds/lin09/stereo/dialog-information.oga");
    QProcess::startDetached("pw-play", {"--target=" + d.id, sound});
}

/// "Speakers Properties"
void properties(QWidget *window, const Device &d, bool input)
{
    PropertySheet w(window, d.name + " Properties", icon(d.icon));
    auto *v = w.page("General");
    auto *h = new QHBoxLayout;
    auto *pic = new QLabel;
    pic->setPixmap(icon(d.icon).pixmap(QSize(48, 48), qApp->devicePixelRatio()));
    h->addWidget(pic), h->addSpacing(10), h->addWidget(label(d.name, 1.1), 1);
    v->addLayout(h);
    v->addSpacing(8);
    auto *b = PropertySheet::box(v, "Controller Information");
    b->addWidget(label(d.card));
    PropertySheet::row(b, {nullptr, PropertySheet::button("&Properties", [] { run("lin09-controlpanel", {"devicemanager"}); })});
    b = PropertySheet::box(v, "Jack Information");
    auto *jack = new QComboBox;
    for (const auto &[id, name] : d.ports)
        jack->addItem(name, id);
    if (d.ports.isEmpty())
        jack->addItem("This device has no jacks");
    jack->setCurrentIndex(qMax(0, jack->findData(d.port)));
    jack->setEnabled(d.ports.size() > 1);
    b->addWidget(jack);
    // a card can work in several ways: with a microphone or without, stereo or surround
    auto *mode = new QComboBox;
    QString modeNow;
    for (const auto &c : list("cards"))
        if (const auto o = c.toObject(); o["name"].toString() == d.cardName && !d.cardName.isEmpty()) {
            modeNow = o["active_profile"].toString();
            const auto all = o["profiles"].toObject();
            for (auto i = all.begin(); i != all.end(); ++i)
                if (const auto x = i.value().toObject(); x["available"].toBool(true) || i.key() == modeNow)
                    mode->addItem(i.key() == "off" ? QString("Don't use this device") : x["description"].toString(), i.key());
        }
    mode->setCurrentIndex(qMax(0, mode->findData(modeNow)));
    if (mode->count()) {
        b = PropertySheet::box(v, "Device usage");
        b->addWidget(mode);
    }
    v->addStretch(1);
    w.whenSaved([=, &w] {
        if (d.ports.size() > 1 && jack->currentData().toString() != d.port)
            output("pactl", {input ? "set-source-port" : "set-sink-port", d.id, jack->currentData().toString()});
        if (mode->count() && mode->currentData().toString() != modeNow)
            if (const auto e = output("pactl", {"set-card-profile", d.cardName, mode->currentData().toString()}).trimmed(); !e.isEmpty())
                return error(&w, "Sound", "This device can't work in that way", e), false;
        return true;
    });

    v = w.page("Levels");
    b = PropertySheet::box(v, d.name);
    auto *loud = new QSlider(Qt::Horizontal);
    loud->setRange(0, 150), loud->setTickPosition(QSlider::TicksBelow), loud->setTickInterval(50), loud->setValue(d.percent());
    auto *number = label(QString::number(d.percent()), 1, {}, false);
    number->setMinimumWidth(28);
    auto *mute = new QToolButton;
    mute->setCheckable(true), mute->setChecked(d.muted);
    const auto sign = [=] { mute->setIcon(icon(mute->isChecked() ? "audio-volume-muted" : input ? "audio-input-microphone" : "audio-volume-high")), mute->setToolTip(mute->isChecked() ? "Unmute" : "Mute"); };
    sign();
    auto *sides = PropertySheet::button("&Balance", [&w, d, input] {
        for (const auto &x : devices(input))
            if (x.id == d.id)
                balance(&w, x, input);
    });
    sides->setEnabled(d.channels.size() > 1);
    PropertySheet::row(b, {loud, number, mute, sides})->setStretch(0, 1);
    b->addWidget(label("Values above 100 can make the sound worse."));
    QObject::connect(loud, &QSlider::valueChanged, &w, [=](int x) {
        number->setText(QString::number(x));
        QProcess::startDetached("pactl", {input ? "set-source-volume" : "set-sink-volume", d.id, QString::number(x) + "%"});
    });
    QObject::connect(mute, &QToolButton::toggled, &w, [=](bool on) {
        sign();
        QProcess::startDetached("pactl", {input ? "set-source-mute" : "set-sink-mute", d.id, on ? "1" : "0"});
    });
    v->addStretch(1);
    w.whenSaved([] { return true; });
    w.setFixedWidth(400);
    w.exec();
}

/// The pages "Playback" and "Recording"
class Devices : public QObject
{
public:
    Devices(PropertySheet *sheet, bool input) : QObject(sheet), m_sheet(sheet), m_input(input)
    {
        auto *v = sheet->page(input ? "Recording" : "Playback");
        m_page = v->parentWidget();
        v->addWidget(label(input ? "Select a recording device below to modify its settings:" : "Select a playback device below to modify its settings:"));
        v->addSpacing(4);
        m_list = new QListWidget;
        m_list->setItemDelegate(new Painter(m_list));
        m_list->setMinimumHeight(200);
        m_list->setContextMenuPolicy(Qt::CustomContextMenu);
        m_list->setProperty("quiet", true);
        v->addWidget(m_list, 1);
        m_none = label(input ? "No microphone was found. Connect one, or open its settings when it is connected." : "No loudspeakers were found.");
        v->addWidget(m_none);
        m_test = PropertySheet::button("&Test", [this] { withCurrent([](const Device &d) { test(d); }); });
        m_test->setVisible(!input);
        m_usual = PropertySheet::button("&Set Default", [this] { withCurrent([this](const Device &d) { makeUsual(d); }); });
        m_more = PropertySheet::button("&Properties", [this] { withCurrent([this](const Device &d) { properties(m_sheet, d, m_input), fill(); }); });
        PropertySheet::row(v, {m_test, nullptr, m_usual, m_more});
        connect(m_list, &QListWidget::currentRowChanged, this, &Devices::buttons);
        connect(m_list, &QListWidget::itemActivated, m_more, &QPushButton::click);
        connect(m_list, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
            if (!m_list->itemAt(at))
                return;
            withCurrent([&](const Device &d) {
                QMenu m;
                auto *t = m_input ? nullptr : m.addAction("Test"), *mute = m.addAction(d.muted ? "Unmute" : "Mute"), *u = m.addAction("Set as Default Device");
                u->setEnabled(!d.usual);
                m.addSeparator();
                auto *p = m.addAction("Properties");
                m.setDefaultAction(p);
                auto *x = m.exec(m_list->viewport()->mapToGlobal(at));
                if (!x)
                    return;
                if (x == t)
                    test(d);
                else if (x == mute)
                    output("pactl", {m_input ? "set-source-mute" : "set-sink-mute", d.id, "toggle"}), fill();
                else if (x == u)
                    makeUsual(d);
                else if (x == p)
                    m_more->click();
            });
        });
        buttons();
        fill();
        // the sound server tells about every device that comes or goes
        auto *news = processOf(this);
        auto *soon = new QTimer(this);
        soon->setSingleShot(true), soon->setInterval(250);
        connect(soon, &QTimer::timeout, this, &Devices::fill);
        connect(news, &QProcess::readyReadStandardOutput, this, [news, soon] {
            if (const auto t = news->readAllStandardOutput(); t.contains("on sink #") || t.contains("on source #") || t.contains("on card") || t.contains("on server"))
                soon->start();
        });
        connect(this, &QObject::destroyed, news, &QProcess::kill);
        news->start("pactl", {"subscribe"});
        auto *beat = new QTimer(this);
        connect(beat, &QTimer::timeout, this, &Devices::measure);
        beat->start(70);
    }

private:
    void withCurrent(const std::function<void(const Device &)> &f)
    {
        if (const int r = m_list->currentRow(); r >= 0 && r < m_all.size())
            f(Device(m_all[r]));
    }
    void makeUsual(const Device &d)
    {
        output("pactl", {m_input ? "set-default-source" : "set-default-sink", d.id});
        fill();
    }
    void fill()
    {
        const auto all = devices(m_input);
        if (all == m_all && m_list->count() == all.size())
            return;
        const auto was = m_list->currentRow() >= 0 && m_list->currentRow() < m_all.size() ? m_all[m_list->currentRow()].id : QString();
        m_all = all;
        m_list->clear();
        qDeleteAll(m_meters), m_meters.clear();
        for (const auto &d : all) {
            auto *i = new QListWidgetItem(icon(d.icon), d.name, m_list);
            i->setData(Painter::Card, d.card);
            i->setData(Painter::Usual, d.usual), i->setData(Painter::Muted, d.muted);
            i->setData(Painter::State, !d.there ? "Not plugged in" : d.usual ? d.muted ? "Default Device, muted" : "Default Device" : d.muted ? "Muted" : "Ready");
            if (d.id == was)
                m_list->setCurrentItem(i);
        }
        m_none->setVisible(all.isEmpty());
        buttons();
    }
    void buttons()
    {
        const int r = m_list->currentRow();
        const bool one = r >= 0 && r < m_all.size();
        m_test->setEnabled(one), m_more->setEnabled(one), m_usual->setEnabled(one && !m_all[r].usual);
    }
    void measure()
    {
        if (!m_page->isVisible()) { // nothing listens to a microphone that nobody looks at
            qDeleteAll(m_meters), m_meters.clear();
            return;
        }
        if (m_meters.isEmpty())
            for (const auto &d : std::as_const(m_all))
                m_meters << new Meter(d, m_input, this);
        for (int i = 0; i < m_meters.size() && i < m_list->count(); ++i)
            if (auto *x = m_list->item(i); x->data(Painter::Level).toInt() != m_meters[i]->level)
                x->setData(Painter::Level, m_meters[i]->level);
    }

    PropertySheet *m_sheet;
    bool m_input;
    QWidget *m_page;
    QListWidget *m_list;
    QLabel *m_none;
    QPushButton *m_test, *m_usual, *m_more;
    QList<Device> m_all;
    QList<Meter *> m_meters;
};
}

void soundsPage(PropertySheet *sheet);

QDialog *soundProperties()
{
    auto *d = new PropertySheet(nullptr, "Sound", icon("audio-speakers"));
    d->setFixedWidth(420);
    new Devices(d, false);
    new Devices(d, true);
    soundsPage(d);
    return d;
}
