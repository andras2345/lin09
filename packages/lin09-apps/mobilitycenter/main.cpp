// SPDX-License-Identifier: GPL-2.0-or-later
// Mobility Center: the settings that a laptop needs on the way
#include "dialogs.h"
#include "look.h"
#include "presenting.h"
#include "project.h"
#include "screens.h"
#include "system.h"
#include "window.h"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDBusArgument>
#include <QElapsedTimer>
#include <QGridLayout>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

namespace
{
/// The picture at the top of a tile. It opens the settings behind it.
class Picture : public QAbstractButton
{
public:
    Picture(const QString &pic, const QString &tip, std::function<void()> open) : m_hover(new Hover(this))
    {
        setIcon(Lin09::icon(pic));
        setToolTip(tip);
        setAccessibleName(tip);
        setFixedSize(46, 46);
        connect(this, &QAbstractButton::clicked, this, std::move(open));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect();
        Look::paint(&p, r, Look::normal(), Look::Corners{3});
        if (const qreal h = isDown() ? 1 : m_hover->value(); h > 0) {
            p.setOpacity(h);
            Look::paint(&p, r, isDown() ? Look::down() : Look::hot(), Look::Corners{3}, isDown());
            p.setOpacity(1);
        }
        icon().paint(&p, rect().adjusted(5, 5, -5, -5));
        if (hasFocus()) {
            QStyleOptionFocusRect o;
            o.initFrom(this);
            o.rect = rect().adjusted(3, 3, -3, -3);
            style()->drawPrimitive(QStyle::PE_FrameFocusRect, &o, &p, this);
        }
    }

private:
    Hover *m_hover;
};

class Tile : public QWidget
{
public:
    Tile(const QString &name, const QString &pic, const QString &tip, std::function<void()> open) : m_name(name)
    {
        setFixedSize(188, 158);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(10, 10, 10, 30);
        v->setSpacing(9);
        auto *h = new QHBoxLayout;
        h->setSpacing(9);
        h->addWidget(new Picture(pic, tip, std::move(open)));
        m_text = new QLabel;
        m_text->setWordWrap(true);
        m_text->setTextFormat(Qt::PlainText);
        h->addWidget(m_text, 1);
        v->addLayout(h);
        m_top = h;
        m_body = new QVBoxLayout;
        v->addLayout(m_body);
        v->addStretch(1);
    }
    void setText(const QString &t) { m_text->setText(t); }
    QHBoxLayout *top() const { return m_top; }
    QVBoxLayout *body() const { return m_body; }
    QLabel *text() const { return m_text; }
    bool wanted = true;

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, Look::c(0xffffff)), g.setColorAt(.55, Look::c(0xf6f8fb)), g.setColorAt(1, Look::c(0xe3e9f1));
        p.setBrush(g);
        p.setPen(Look::c(0xb3bbc6));
        p.drawRoundedRect(r, 3, 3);
        p.setPen(Look::c(0xffffff));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 2, 2);
        p.setPen(palette().placeholderText().color());
        p.drawText(rect().adjusted(6, 0, -6, -8), Qt::AlignHCenter | Qt::AlignBottom, m_name);
    }

private:
    QString m_name;
    QLabel *m_text;
    QHBoxLayout *m_top;
    QVBoxLayout *m_body;
};

const Bus network{"org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager"};

/// The adapter for Bluetooth, if there is one
Bus bluetooth()
{
    const Bus b{"org.bluez", "/"};
    if (b.there())
        for (const auto &[path, what] : b.managed().asKeyValueRange())
            if (what.contains("org.bluez.Adapter1"))
                return {b.service, path.path()};
    return {};
}
}

class Center : public Window
{
    Q_OBJECT
public:
    Center() : m_screens(new Screens(this))
    {
        setWindowTitle("Mobility Center");
        auto *w = new QWidget;
        m_grid = new QGridLayout(w);
        m_grid->setContentsMargins(12, 12, 12, 12);
        m_grid->setSpacing(9);
        m_grid->setSizeConstraint(QLayout::SetFixedSize);
        setCentralWidget(w);
        layout()->setSizeConstraint(QLayout::SetFixedSize);
        setWindowFlag(Qt::WindowMaximizeButtonHint, false);

        m_bright = tile("Brightness", "lin09-brightness", "Change power-saving display settings", [] { control("power"); });
        m_bright->setText("Display brightness");
        m_level = slider(m_bright, [](int v) { setBrightness(v); }, 2);

        m_loud = tile("Volume", "audio-speakers", "Change sound settings", [] { control("sound"); });
        m_loud->text()->hide();
        m_mute = new QCheckBox("Mute");
        m_loud->top()->addWidget(m_mute, 1);
        connect(m_mute, &QCheckBox::clicked, this, [](bool on) { Volume::mute(on); });
        m_volume = slider(m_loud, [this](int v) { Volume::set(v), m_mute->setChecked(false); });
        connect(m_volume, &QSlider::sliderReleased, this, [] { playSound("audio-volume-change"); });

        m_power = tile("Battery Status", "lin09-power", "Change power settings", [] { control("power"); });
        m_plan = new QComboBox;
        for (const auto &p : powerPlans())
            m_plan->addItem(p == "balanced" ? "Balanced" : p == "power-saver" ? "Power saver" : p == "performance" ? "High performance" : p, p);
        m_plan->setVisible(m_plan->count() > 0);
        m_power->body()->addWidget(m_plan);
        connect(m_plan, &QComboBox::activated, this, [this] {
            if (const auto e = setPowerPlan(m_plan->currentData().toString()); !e.isEmpty())
                error(this, "Mobility Center", "The power plan could not be changed", e);
            look();
        });

        m_wireless = tile("Wireless Network", "lin09-wifi", "Change wireless network settings", [] { control("network"); });
        m_radio = button(m_wireless, [this] {
            const bool on = network.get("org.freedesktop.NetworkManager", "WirelessEnabled").toBool();
            if (const auto e = network.set("org.freedesktop.NetworkManager", "WirelessEnabled", !on); !e.isEmpty())
                error(this, "Mobility Center", on ? "The wireless network could not be turned off" : "The wireless network could not be turned on", e);
        });

        m_blue = tile("Bluetooth", "lin09-bluetooth", "Add a Bluetooth device", [] { control("bluetooth"); });
        m_adapter = bluetooth();
        m_switch = button(m_blue, [this] {
            const bool on = m_adapter.get("org.bluez.Adapter1", "Powered").toBool();
            const auto turn = [this, on] {
                if (const auto e = m_adapter.set("org.bluez.Adapter1", "Powered", !on); !e.isEmpty())
                    error(this, "Mobility Center", on ? "Bluetooth could not be turned off" : "Bluetooth could not be turned on", e);
                look();
            };
            if (on)
                return turn();
            runLater(this, "rfkill", {"unblock", "bluetooth"}, [turn](int, const QString &) { turn(); }); // a key on the keyboard may have blocked it
        });

        m_turn = tile("Screen Orientation", "lin09-rotate-screen", "Change the screen settings", [] { control("display"); });
        button(m_turn, [this] {
            if (const auto e = m_screens->rotate(); !e.isEmpty())
                error(this, "Mobility Center", "The screen could not be turned", e);
        })->setText("Rotate screen");

        m_second = tile("External Display", "lin09-second-screen", "Change the settings of all screens", [] { control("display"); });
        button(m_second, [] { run("lin09-mobilitycenter", {"--project"}); })->setText("Connect display");

        m_talk = tile("Presentation Settings", "lin09-projector", "Change presentation settings", [this] {
            if (Presenting::settings(this))
                QTimer::singleShot(400, this, &Center::look);
        });
        m_present = button(m_talk, [this] {
            Presenting::set(!Presenting::now());
            QTimer::singleShot(400, this, &Center::look);
        });

        look();
        connect(m_screens, &Screens::changed, this, &Center::look);
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, &Center::look);
        t->start(2000);
    }

private:
    static void control(const QString &page) { run("lin09-controlpanel", {page}); }
    Tile *tile(const QString &name, const QString &pic, const QString &tip, std::function<void()> open)
    {
        auto *t = new Tile(name, pic, tip, std::move(open));
        m_tiles << t;
        return t;
    }
    QSlider *slider(Tile *t, std::function<void(int)> then, int from = 0)
    {
        auto *s = new QSlider(Qt::Horizontal);
        s->setRange(from, 100);
        s->setPageStep(10);
        s->setAccessibleName(t->text()->text());
        t->body()->addWidget(s);
        connect(s, &QSlider::valueChanged, this, [this, s, then](int v) {
            if (!m_looking)
                then(v), m_quiet.restart();
        });
        return s;
    }
    QPushButton *button(Tile *t, std::function<void()> then)
    {
        auto *b = new QPushButton;
        t->body()->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, then] { then(), look(); });
        return b;
    }

    /// Reads everything again
    void look()
    {
        m_looking = true;
        const bool still = m_quiet.isValid() && m_quiet.elapsed() < 1500; // a slider was moved a moment ago
        const int bright = brightness();
        m_bright->wanted = bright >= 0;
        if (bright >= 0 && !still)
            m_level->setValue(bright);
        const auto v = Volume::now();
        m_loud->wanted = v.there;
        if (v.there && !still)
            m_volume->setValue(v.percent), m_mute->setChecked(v.muted);

        const auto b = Battery::now();
        m_power->setText(b.there ? b.text() : "This computer runs on mains power");
        if (const int i = m_plan->findData(powerPlan()); i >= 0 && !m_plan->view()->isVisible())
            m_plan->setCurrentIndex(i);

        const auto nm = network.all("org.freedesktop.NetworkManager");
        QString name;
        bool adapter = false;
        for (const auto &d : qdbus_cast<QList<QDBusObjectPath>>(nm.value("Devices"))) {
            const auto dev = Bus{network.service, d.path()}.all("org.freedesktop.NetworkManager.Device");
            if (dev.value("DeviceType").toUInt() != 2)
                continue;
            adapter = true;
            if (const auto c = qvariant_cast<QDBusObjectPath>(dev.value("ActiveConnection")).path(); c.size() > 1 && dev.value("State").toUInt() == 100)
                name = Bus{network.service, c}.get("org.freedesktop.NetworkManager.Connection.Active", "Id").toString();
        }
        const bool on = nm.value("WirelessEnabled").toBool();
        m_wireless->wanted = adapter;
        m_wireless->setText(!on ? "Wireless off" : name.isEmpty() ? "Not connected" : "Connected to " + name);
        m_radio->setText(on ? "Turn wireless off" : "Turn wireless on");

        m_blue->wanted = !m_adapter.path.isEmpty();
        if (m_blue->wanted) {
            const bool powered = m_adapter.get("org.bluez.Adapter1", "Powered").toBool();
            QStringList names;
            if (powered)
                for (const auto &[path, what] : Bus{"org.bluez", "/"}.managed().asKeyValueRange())
                    if (const auto d = what.value("org.bluez.Device1"); d.value("Connected").toBool())
                        names << d.value("Alias").toString();
            m_blue->setText(!powered ? "Bluetooth off" : names.isEmpty() ? "Bluetooth on" : names.size() == 1 ? names[0] : QString("%1 devices connected").arg(names.size()));
            m_switch->setText(powered ? "Turn Bluetooth off" : "Turn Bluetooth on");
        }

        const auto own = m_screens->computer();
        m_turn->wanted = !own.isNull();
        if (own) {
            const auto r = own->rotation();
            const auto size = own->size();
            const bool wide = size.width() >= size.height();
            m_turn->setText(r == KScreen::Output::None ? wide ? "Primary landscape" : "Primary portrait" : r == KScreen::Output::Inverted ? wide ? "Secondary landscape" : "Secondary portrait" : (r == KScreen::Output::Left) == wide ? "Primary portrait" : "Secondary portrait");
        }
        const int more = int(m_screens->connected().size()) - 1;
        static const char *const how[] = {" (off)", ", duplicated", ", extended", " only"};
        m_second->wanted = !own.isNull();
        m_second->setText(more < 1 ? "No display connected" : (more == 1 ? "1 display connected" : QString("%1 displays connected").arg(more)) + how[int(m_screens->layout())]);

        const bool talk = Presenting::now();
        m_talk->setText(talk ? "Presenting" : "Not presenting");
        m_present->setText(talk ? "Turn off" : "Turn on");

        QList<Tile *> shown;
        for (auto *t : m_tiles)
            if (t->wanted)
                shown << t;
        if (shown != m_shown) {
            m_shown = shown;
            for (auto *t : m_tiles)
                m_grid->removeWidget(t), t->hide();
            const int columns = shown.size() > 6 ? 4 : 3;
            for (int i = 0; i < shown.size(); ++i)
                m_grid->addWidget(shown[i], i / columns, i % columns), shown[i]->show();
        }
        m_looking = false;
    }

    Screens *m_screens;
    QGridLayout *m_grid;
    QList<Tile *> m_tiles, m_shown;
    Tile *m_bright, *m_loud, *m_power, *m_wireless, *m_blue, *m_turn, *m_second, *m_talk;
    QSlider *m_level, *m_volume;
    QCheckBox *m_mute;
    QComboBox *m_plan;
    QPushButton *m_radio, *m_switch, *m_present;
    Bus m_adapter;
    QElapsedTimer m_quiet;
    bool m_looking = false;
};

int main(int argc, char **argv)
{
    const auto asked = [&](const char *what) { return std::any_of(argv + 1, argv + argc, [&](const char *a) { return !qstrcmp(a, what); }); };
    if (asked("--presenting")) {
        App app(argc, argv, {"mobilitycenter", "Mobility Center", "", false});
        return Presenting::run(app);
    }
    if (asked("--project")) {
        App app(argc, argv, {"project", "Connect to a projector", "", true});
        auto *p = new ProjectPanel;
        QObject::connect(&app, &App::started, p, &ProjectPanel::next);
        p->show();
        return app.exec();
    }
    App app(argc, argv, {"mobilitycenter", "Mobility Center", "Adjusts the settings that you need on the way.", true});
    auto *w = new Center;
    QObject::connect(&app, &App::started, w, [w] { w->showNormal(), w->raise(), w->activateWindow(); });
    w->show();
    return app.exec();
}
#include "main.moc"
