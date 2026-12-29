// SPDX-License-Identifier: GPL-2.0-or-later
// Magnifier: a small toolbar for the zoom of the window manager. When it isn't used it turns into a magnifying glass.
#include "dialogs.h"
#include "look.h"
#include "system.h"
#include "widgets.h"
#include <KConfigGroup>
#include <KGlobalAccel>
#include <KSharedConfig>
#include <QActionGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QWindow>
#include <cmath>
#include <unistd.h>

using namespace Lin09;

namespace
{
const QString Service = "org.lin09.magnifier", Effects = "org.kde.kwin.Effects";

/// The two effects of KWin that make things bigger. Only one of them can be loaded.
class Enlarger
{
public:
    enum View { Full, Lens };
    static QString name(View v) { return v == Lens ? "magnifier" : "zoom"; }
    View view() const { return m_view; }
    /// 1 is the normal size
    double now() const
    {
        const auto a = m_effects.call(Effects, "supportInformation", {name(m_view)}).arguments();
        for (const auto &line : a.value(0).toString().split('\n'))
            if (line.startsWith("targetZoom: "))
                return line.mid(12).toDouble();
        return 1;
    }
    void to(double zoom)
    {
        if (!m_effects.ask(Effects, "isEffectLoaded", {name(m_view)}).toBool())
            m_effects.call(Effects, "loadEffect", {name(m_view)});
        const double old = now();
        if (std::abs(old - zoom) < .001)
            return;
        // KWin only knows steps, so the step becomes what is missing
        auto c = KSharedConfig::openConfig("kwinrc")->group("Effect-zoom");
        c.writeEntry("ZoomFactor", zoom > old ? zoom / old : old / zoom);
        c.syncNow();
        m_effects.call(Effects, "reconfigureEffect", {name(m_view)});
        press(zoom > old ? "view_zoom_in" : "view_zoom_out");
        c.deleteEntry("ZoomFactor");
        c.syncNow();
        m_effects.call(Effects, "reconfigureEffect", {name(m_view)});
    }
    void setView(View v)
    {
        if (v == m_view)
            return;
        const double z = now();
        to(1);
        m_effects.call(Effects, "unloadEffect", {name(m_view)});
        m_view = v;
        to(z);
    }
    bool inverted() const { return m_inverted; }
    void invert(bool on)
    {
        if (on == m_inverted)
            return;
        m_inverted = on;
        if (on)
            m_effects.call(Effects, "loadEffect", {"invert"}), press("Invert");
        else
            m_effects.call(Effects, "unloadEffect", {"invert"});
    }
    void apply() const ///< settings that the user has changed
    {
        m_effects.call(Effects, "reconfigureEffect", {name(m_view)});
    }
    void reset()
    {
        invert(false);
        setView(Full);
        to(1);
    }

private:
    void press(const char *key) const { m_keys.call("org.kde.kglobalaccel.Component", "invokeShortcut", {QString(key)}); }
    const Bus m_effects{"org.kde.KWin", "/Effects", true}, m_keys{"org.kde.kglobalaccel", "/component/kwin", true};
    View m_view = Full;
    bool m_inverted = false;
};

QString autostart() { return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/autostart/org.lin09.magnifier.desktop"; }

class Toolbar : public QWidget
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.lin09.Magnifier")
public:
    Toolbar()
    {
        setWindowTitle("Magnifier");
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_Hover);
        m_bar = new QWidget(this);
        auto *h = new QHBoxLayout(m_bar);
        h->setContentsMargins(10, 8, 8, 8);
        h->setSpacing(6);
        auto *out = new RoundButton(Sign::Minus, "Zoom out (Windows key + Minus)", 28);
        auto *in = new RoundButton(Sign::Plus, "Zoom in (Windows key + Plus)", 28);
        connect(out, &QAbstractButton::clicked, this, &Toolbar::out);
        connect(in, &QAbstractButton::clicked, this, &Toolbar::in);
        m_percent = new QLabel;
        m_percent->setAlignment(Qt::AlignCenter);
        m_percent->setMinimumWidth(m_percent->fontMetrics().horizontalAdvance("1600%") + 8);
        auto *views = new QToolButton;
        views->setText("&Views");
        views->setAutoRaise(true);
        views->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(views);
        auto *g = new QActionGroup(this);
        const auto choice = [&](const QString &text, const QString &key, Enlarger::View v) {
            auto *a = action(text, key, [this, v] { m_zoom.setView(v), App::config().writeEntry("Lens", v == Enlarger::Lens), tell(); });
            a->setCheckable(true);
            g->addAction(a);
            menu->addAction(a);
            return a;
        };
        m_full = choice("&Full screen", "Ctrl+Alt+F", Enlarger::Full);
        m_lens = choice("&Lens", "Ctrl+Alt+L", Enlarger::Lens);
        menu->addSeparator();
        menu->addAction(action("&Preview full screen", "Ctrl+Alt+Space", [this] { preview(); }));
        views->setMenu(menu);
        action("Invert colors", "Ctrl+Alt+I", [this] { m_zoom.invert(!m_zoom.inverted()); });
        auto *options = new QToolButton;
        options->setAutoRaise(true);
        options->setIcon(icon("configure", "settings-configure"));
        options->setToolTip("Options");
        connect(options, &QToolButton::clicked, this, &Toolbar::options);
        auto *q = new QToolButton;
        q->setAutoRaise(true);
        q->setIcon(icon("help-contents"));
        q->setToolTip("Help");
        q->setShortcut(Qt::Key_F1);
        connect(q, &QToolButton::clicked, this, [] { help("magnifier"); });
        h->addWidget(out), h->addWidget(in), h->addWidget(m_percent), h->addSpacing(4), h->addWidget(views), h->addStretch(1), h->addWidget(options), h->addWidget(q);

        m_away.setSingleShot(true);
        m_away.setInterval(5000);
        connect(&m_away, &QTimer::timeout, this, [this] { isActiveWindow() && QApplication::activePopupWidget() ? m_away.start() : setSmall(true); });
        connect(&m_watch, &QTimer::timeout, this, [this] { tell(); }); // the wheel and the touchpad zoom too
        m_watch.start(700);
        setSmall(false);
        QDBusConnection::sessionBus().registerObject("/Magnifier", this, QDBusConnection::ExportScriptableSlots);
        if (App::config().readEntry("Lens", false))
            m_zoom.setView(Enlarger::Lens);
        follow();
        if (m_zoom.now() < 1.01)
            m_zoom.to(1 + qMax(step(), 1.));
        if (App::config().readEntry("Invert", false))
            m_zoom.invert(true);
        tell();
    }
    void open() { setSmall(false), show(), raise(), activateWindow(), m_away.start(); }

public Q_SLOTS:
    Q_SCRIPTABLE void in() { m_zoom.to(qMin(16., (std::floor(m_zoom.now() / step() + .01) + 1) * step())), tell(); }
    Q_SCRIPTABLE void out() { m_zoom.to(qMax(1., (std::ceil(m_zoom.now() / step() - .01) - 1) * step())), tell(); }
    Q_SCRIPTABLE void exit() { close(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        Look::dark = isDark(this);
        QPainter p(this);
        if (!m_small) {
            QLinearGradient g(0, 0, 0, height());
            g.setColorAt(0, Look::c(0xfdfeff)), g.setColorAt(.5, Look::c(0xeef4fb)), g.setColorAt(1, Look::c(0xdbe7f5));
            p.fillRect(rect(), g);
            return;
        }
        p.setOpacity(underMouse() ? 1 : .82);
        windowIcon().paint(&p, rect().adjusted(4, 4, -4, -4));
    }
    void resizeEvent(QResizeEvent *) override
    {
        // the frame comes back at the cost of the contents
        if (!m_small && size() != m_bar->size())
            QTimer::singleShot(0, this, [this] { resize(m_bar->size()); });
    }
    void enterEvent(QEnterEvent *) override { m_away.stop(), update(); }
    void leaveEvent(QEvent *) override { m_away.start(), update(); }
    void mousePressEvent(QMouseEvent *e) override { m_press = e->position(); }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton && (e->position() - m_press).manhattanLength() > QApplication::startDragDistance())
            windowHandle()->startSystemMove();
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (m_small && e->button() == Qt::LeftButton)
            setSmall(false), m_away.start();
    }
    void closeEvent(QCloseEvent *e) override
    {
        m_zoom.reset();
        QWidget::closeEvent(e);
    }

private:
    static double step() { return App::config().readEntry("Step", 100) / 100.; }
    QAction *action(const QString &text, const QString &key, std::function<void()> then)
    {
        auto *a = new QAction(text + '\t' + key, this);
        a->setObjectName(QString(text).remove('&'));
        a->setProperty("componentDisplayName", "Magnifier");
        connect(a, &QAction::triggered, this, std::move(then));
        KGlobalAccel::self()->setGlobalShortcut(a, QKeySequence(key));
        return a;
    }
    void tell()
    {
        m_percent->setText(QString("%1%").arg(std::lround(m_zoom.now() * 100)));
        (m_zoom.view() == Enlarger::Lens ? m_lens : m_full)->setChecked(true);
    }
    void preview()
    {
        const double z = m_zoom.now();
        if (z < 1.01)
            return;
        m_zoom.to(1);
        QTimer::singleShot(1800, this, [this, z] { m_zoom.to(z), tell(); });
    }
    void setSmall(bool on) ///< KWin's script lin09-windows takes the frame away from the small one
    {
        m_small = on;
        m_bar->setVisible(!on);
        const QSize s = on ? QSize(72, 72) : m_bar->sizeHint().expandedTo({300, 46});
        m_bar->resize(s);
        setFixedSize(s);
        setToolTip(on ? "Click to show the Magnifier toolbar" : "");
        update();
    }
    /// How the picture follows the pointer
    void follow()
    {
        const auto own = App::config();
        auto c = KSharedConfig::openConfig("kwinrc")->group("Effect-zoom");
        c.writeEntry("MouseTracking", own.readEntry("Follow", 2));
        c.writeEntry("EnableTextCaretTracking", own.readEntry("FollowText", false));
        auto l = KSharedConfig::openConfig("kwinrc")->group("Effect-magnifier");
        l.writeEntry("Width", own.readEntry("LensWidth", 420));
        l.writeEntry("Height", own.readEntry("LensHeight", 220));
        c.syncNow();
        m_zoom.apply();
    }
    void options()
    {
        m_away.stop();
        auto own = App::config();
        Dialog d(this, "Magnifier Options");
        const auto line = [&](const QString &text) { d.body()->addSpacing(4), d.body()->addWidget(label(text)); };
        const auto slider = [&](const QString &less, const QString &more, int from, int to, int value, QLayout *to_layout) {
            auto *h = new QHBoxLayout;
            auto *s = new QSlider(Qt::Horizontal);
            s->setRange(from, to), s->setValue(value);
            s->setTickPosition(QSlider::TicksBelow);
            h->addWidget(new QLabel(less)), h->addWidget(s, 1), h->addWidget(new QLabel(more));
            static_cast<QVBoxLayout *>(to_layout)->addLayout(h);
            return s;
        };
        const QList<int> steps{25, 50, 100, 150, 200, 400};
        line("Set how much the view changes when zooming in or out:");
        auto *zoom = slider("Less", "More", 0, steps.size() - 1, qMax<qsizetype>(0, steps.indexOf(own.readEntry("Step", 100))), d.body());
        auto *shown = new QLabel;
        shown->setAlignment(Qt::AlignCenter);
        const auto number = [=] { shown->setText(QString("%1%").arg(steps[zoom->value()])); };
        connect(zoom, &QSlider::valueChanged, shown, number), number();
        d.body()->addWidget(shown);
        auto *invert = new QCheckBox("Turn on color &inversion");
        invert->setChecked(m_zoom.inverted());
        d.body()->addWidget(invert);
        line("The full screen view moves:");
        auto *how = new QComboBox;
        how->addItem("When the pointer reaches the edge of the screen", 2);
        how->addItem("Together with the pointer", 0);
        how->addItem("So that the pointer stays in the middle", 1);
        how->addItem("Only when I zoom", 3);
        how->setCurrentIndex(how->findData(own.readEntry("Follow", 2)));
        d.body()->addWidget(how);
        auto *text = new QCheckBox("&Follow the place where I type");
        text->setChecked(own.readEntry("FollowText", false));
        d.body()->addWidget(text);
        line("Width and height of the lens:");
        auto *w = slider("Narrow", "Wide", 160, 1200, own.readEntry("LensWidth", 420), d.body());
        auto *h = slider("Low", "High", 100, 800, own.readEntry("LensHeight", 220), d.body());
        w->setTickInterval(130), h->setTickInterval(100);
        auto *start = new QCheckBox("&Start Magnifier when I sign in");
        start->setChecked(QFile::exists(autostart()));
        d.body()->addWidget(start);
        d.body()->addWidget(new Link("Make text and other items larger or smaller", &d, [] { run("lin09-controlpanel", {"display"}); }));
        d.addButton("OK", true), d.addButton("Cancel");
        if (d.choose() == 0) {
            own.writeEntry("Step", steps[zoom->value()]);
            own.writeEntry("Follow", how->currentData().toInt());
            own.writeEntry("FollowText", text->isChecked());
            own.writeEntry("LensWidth", w->value()), own.writeEntry("LensHeight", h->value());
            own.writeEntry("Invert", invert->isChecked());
            own.syncNow();
            m_zoom.invert(invert->isChecked());
            follow();
            if (!start->isChecked())
                QFile::remove(autostart());
            else if (!QFile::exists(autostart())) {
                QDir().mkpath(QFileInfo(autostart()).path());
                QFile::copy(QStandardPaths::locate(QStandardPaths::ApplicationsLocation, "org.lin09.magnifier.desktop"), autostart());
            }
        }
        m_away.start();
    }

    Enlarger m_zoom;
    QWidget *m_bar;
    QLabel *m_percent;
    QAction *m_full, *m_lens;
    QTimer m_away, m_watch;
    QPointF m_press;
    bool m_small = false;
};
}

int main(int argc, char **argv)
{
    // The keys start "lin09-magnifier --in". When the toolbar is there already it gets the word, which is much faster than a second program.
    if (const QByteArray what = argc > 1 ? argv[1] : ""; what == "--in" || what == "--out" || what == "--exit") {
        QCoreApplication a(argc, argv);
        auto m = QDBusMessage::createMethodCall(Service, "/Magnifier", "org.lin09.Magnifier", what.mid(2));
        m.setAutoStartService(false);
        if (QDBusConnection::sessionBus().call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage || what == "--out")
            return 0;
        if (what == "--exit") {
            Enlarger().reset();
            return 0;
        }
        ::execl("/proc/self/exe", argv[0], nullptr); // one process can't have two application objects with D-Bus
    }
    App app(argc, argv, {"magnifier", "Magnifier", "Makes a part of the screen or all of it larger.", true});
    auto *w = new Toolbar;
    QObject::connect(&app, &App::started, w, &Toolbar::open);
    w->open();
    return app.exec();
}
#include "main.moc"
