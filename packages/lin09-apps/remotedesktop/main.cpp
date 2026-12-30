// SPDX-License-Identifier: GPL-2.0-or-later
// Remote Desktop Connection. FreeRDP does the work; this chooses the settings and asks for the password.
#include "check.h"
#include "dialogs.h"
#include "look.h"
#include "rdp.h"
#include "system.h"
#include "window.h"
#include <KConfigGroup>
#include <KWallet>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QKeyEvent>
#include <QPainter>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>

using namespace Lin09;

namespace
{
const QString Title = "Remote Desktop Connection";

/// The blue picture at the top
class Banner : public QWidget
{
public:
    Banner() { setFixedHeight(78); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, width(), height() * .6);
        g.setColorAt(0, 0x0b3a92), g.setColorAt(.55, 0x2478d0), g.setColorAt(1, 0x7ccaf8);
        p.fillRect(rect(), g);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 3; ++i) { // soft beams
            QLinearGradient b(width() * (.45 + .17 * i), 0, width() * (.62 + .17 * i), 0);
            b.setColorAt(0, QColor(255, 255, 255, 0)), b.setColorAt(.5, QColor(255, 255, 255, 38)), b.setColorAt(1, QColor(255, 255, 255, 0));
            p.setBrush(b);
            const qreal x = width() * (.45 + .17 * i);
            p.drawPolygon(QPolygonF{{x + 40, 0}, {x + 120, 0}, {x + 50, qreal(height())}, {x - 30, qreal(height())}});
        }
        Lin09::icon("org.lin09.remotedesktop").paint(&p, QRect(18, 13, 52, 52));
        p.setPen(Qt::white);
        p.setFont(big(1.5));
        const int line = QFontMetrics(p.font()).height();
        p.drawText(QPointF(86, 34), "Remote Desktop");
        p.setFont(big(1.5, true));
        p.drawText(QPointF(86, 34 + line * .92), "Connection");
    }
};

/// The passwords lie in the wallet of the user, never in a file of this program
struct Passwords {
    static constexpr auto Folder = "Lin09 Remote Desktop";
    static KWallet::Wallet *open(QWidget *w)
    {
        static KWallet::Wallet *wallet = nullptr;
        if (!wallet || !wallet->isOpen())
            delete wallet, wallet = KWallet::Wallet::openWallet(KWallet::Wallet::NetworkWallet(), w->winId());
        if (wallet && !wallet->hasFolder(Folder))
            wallet->createFolder(Folder);
        if (wallet)
            wallet->setFolder(Folder);
        return wallet;
    }
    static bool known(const QString &host) { return !KWallet::Wallet::keyDoesNotExist(KWallet::Wallet::NetworkWallet(), Folder, host.toLower()); }
    static std::pair<QString, QString> get(QWidget *w, const QString &host)
    {
        QMap<QString, QString> m;
        if (auto *k = open(w))
            k->readMap(host.toLower(), m);
        return {m["user"], m["password"]};
    }
    static bool put(QWidget *w, const QString &host, const QString &user, const QString &password)
    {
        auto *k = open(w);
        return k && k->writeMap(host.toLower(), {{"user", user}, {"password", password}}) == 0;
    }
    static void remove(QWidget *w, const QString &host)
    {
        if (auto *k = open(w))
            k->removeEntry(host.toLower());
    }
};

class Remote : public Window
{
public:
    Remote()
    {
        setWindowTitle(Title);
        auto *w = new QWidget;
        auto *v = new QVBoxLayout(w);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        v->addWidget(new Banner);
        m_simple = simple(), m_tabs = tabs();
        v->addWidget(m_simple, 1), v->addWidget(m_tabs, 1);
        auto *foot = new QHBoxLayout;
        foot->setContentsMargins(14, 8, 14, 12);
        foot->setSpacing(8);
        m_more = new QToolButton;
        m_more->setAutoRaise(true);
        m_more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_connect = new QPushButton("Co&nnect");
        m_connect->setDefault(true);
        m_connect->setAutoDefault(true);
        auto *q = new QPushButton("&Help");
        q->setShortcut(Qt::Key_F1);
        foot->addWidget(m_more), foot->addStretch(1), foot->addWidget(m_connect), foot->addWidget(q);
        v->addLayout(foot);
        setCentralWidget(w);
        connect(q, &QPushButton::clicked, this, [] { help("remotedesktop"); });
        connect(m_connect, &QPushButton::clicked, this, [this] { take(), begin(); });
        enterPresses(m_computer, m_connect), enterPresses(m_computer2, m_connect);
        connect(m_more, &QToolButton::clicked, this, [this] { take(), expand(m_tabs->isHidden()); });
        const QStringList recent = App::config().readEntry("Recent", QStringList());
        m_computer->addItems(recent), m_computer2->addItems(recent);
        if (!m_rdp.load(ownFile()) && !recent.isEmpty())
            m_rdp.set("full address", recent.first());
        fill();
        expand(false);
        m_there.setSingleShot(true);
        connect(&m_there, &QTimer::timeout, this, [this] { // the window of the remote desktop has come
            if (m_wait)
                m_wait->disconnect(this), m_wait->close();
            hide();
        });
        QApplication::setQuitOnLastWindowClosed(false); // this window hides while the other one is open
    }
    void open(const QString &file, bool connect)
    {
        Rdp r;
        if (!r.load(file))
            return error(this, Title, "This connection could not be opened", "The file is not a saved remote desktop connection.");
        m_rdp = r, m_file = file;
        fill();
        if (connect)
            QTimer::singleShot(0, this, [this] { begin(); });
    }
    void computer(const QString &name, bool connect)
    {
        m_rdp.set("full address", name);
        fill();
        if (connect)
            QTimer::singleShot(0, this, [this] { begin(); });
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        take();
        m_rdp.save(ownFile());
        Window::closeEvent(e);
        qApp->quit();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            m_connect->click();
        else if (e->key() == Qt::Key_Escape)
            close();
        else
            Window::keyPressEvent(e);
    }

private:
    static QString ownFile() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/default.rdp"; }

    // --- the window
    QComboBox *computers()
    {
        auto *c = new QComboBox;
        typeInto(c);
        c->lineEdit()->setPlaceholderText("Name or address, for example office-pc or 192.168.1.20");
        c->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        c->setMinimumContentsLength(30);
        connect(c, &QComboBox::editTextChanged, this, [this, c](const QString &t) {
            if (!m_filling && c->isVisible())
                m_rdp.set("full address", t.trimmed()), tell();
        });
        return c;
    }
    QWidget *simple()
    {
        auto *w = new QWidget;
        auto *g = new QGridLayout(w);
        g->setContentsMargins(18, 18, 18, 4);
        g->setVerticalSpacing(9);
        m_computer = computers();
        auto *l = new QLabel("&Computer:");
        l->setBuddy(m_computer);
        g->addWidget(l, 0, 0), g->addWidget(m_computer, 0, 1);
        m_user = new QLabel;
        m_user->setTextFormat(Qt::PlainText);
        g->addWidget(new QLabel("User name:"), 1, 0), g->addWidget(m_user, 1, 1);
        m_note = label("", 1, {}, true);
        m_note->setMinimumHeight(m_note->fontMetrics().height() * 2 + 4);
        m_note->setAlignment(Qt::AlignTop);
        note(m_note);
        g->addWidget(m_note, 2, 0, 1, 2);
        g->setRowStretch(3, 1);
        g->setColumnStretch(1, 1);
        return w;
    }
    void note(QLabel *l)
    {
        l->setOpenExternalLinks(false);
        connect(l, &QLabel::linkActivated, this, [this](const QString &what) {
            const auto h = m_rdp.host();
            if (what == "delete") {
                if (ask(this, Title, "Delete the saved password?", QString("You will be asked for the password when you connect to %1.").arg(h), {"Delete", "Cancel"}) == 0)
                    Passwords::remove(this, h), tell();
            } else
                password(h, m_rdp.text("username"), {}, true), tell();
        });
    }
    QWidget *tabs()
    {
        auto *t = new QTabWidget;
        const auto page = [&](const QString &name) {
            auto *p = new QWidget;
            auto *v = new QVBoxLayout(p);
            v->setContentsMargins(10, 10, 10, 10);
            t->addTab(p, name);
            return v;
        };
        const auto group = [](QVBoxLayout *v, const QString &name) {
            auto *b = new QGroupBox(name);
            v->addWidget(b);
            return b;
        };
        const auto check = [](const QString &text) { return new QCheckBox(text); };
        // General
        auto *v = page("General");
        auto *b = group(v, "Logon settings");
        auto *g = new QGridLayout(b);
        m_computer2 = computers();
        m_name = new QLineEdit;
        connect(m_name, &QLineEdit::textEdited, this, [this](const QString &s) { m_rdp.set("username", s.trimmed()), tell(); });
        auto *l = new QLabel("&Computer:");
        l->setBuddy(m_computer2);
        g->addWidget(label("Enter the name of the remote computer."), 0, 0, 1, 2), g->addWidget(l, 1, 0), g->addWidget(m_computer2, 1, 1);
        l = new QLabel("&User name:");
        l->setBuddy(m_name);
        g->addWidget(l, 2, 0), g->addWidget(m_name, 2, 1);
        m_note2 = label("", 1, {}, true);
        note(m_note2);
        g->addWidget(m_note2, 3, 0, 1, 2);
        b = group(v, "Connection settings");
        auto *bv = new QVBoxLayout(b);
        bv->addWidget(label("Save the current connection settings to an RDP file or open a saved connection."));
        auto *h = new QHBoxLayout;
        const auto button = [&](const QString &text, std::function<void()> then) {
            auto *x = new QPushButton(text);
            connect(x, &QPushButton::clicked, this, std::move(then));
            h->addWidget(x);
        };
        h->addStretch(1);
        button("&Save", [this] { take(), save(m_file); });
        button("Sa&ve As...", [this] { take(), save({}); });
        button("Op&en...", [this] {
            if (const auto f = QFileDialog::getOpenFileName(this, "Open", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), "Remote desktop connections (*.rdp)"); !f.isEmpty())
                open(f, false);
        });
        bv->addLayout(h);
        v->addStretch(1);
        // Display
        v = page("Display");
        b = group(v, "Display configuration");
        bv = new QVBoxLayout(b);
        bv->addWidget(label("Choose the size of your remote desktop. Drag the slider all the way to the right to use the full screen."));
        h = new QHBoxLayout;
        m_size = new QSlider(Qt::Horizontal);
        m_size->setTickPosition(QSlider::TicksBelow);
        const QSize screen = QGuiApplication::primaryScreen()->size();
        for (const QSize s : {QSize(640, 480), QSize(800, 600), QSize(1024, 768), QSize(1280, 720), QSize(1280, 800), QSize(1366, 768), QSize(1440, 900), QSize(1600, 900), QSize(1680, 1050), QSize(1920, 1080), QSize(1920, 1200), QSize(2560, 1440), QSize(2560, 1600), QSize(3840, 2160)})
            if (s.width() < screen.width() && s.height() < screen.height())
                m_sizes << s;
        m_size->setRange(0, m_sizes.size());
        m_size->setPageStep(1);
        h->addWidget(new QLabel("Small")), h->addWidget(m_size, 1), h->addWidget(new QLabel("Large"));
        bv->addLayout(h);
        m_sizeText = new QLabel;
        m_sizeText->setAlignment(Qt::AlignCenter);
        bv->addWidget(m_sizeText);
        connect(m_size, &QSlider::valueChanged, this, [this] { tellSize(); });
        m_all = check("Use all my &monitors for the remote session");
        bv->addWidget(m_all);
        b = group(v, "Colors");
        bv = new QVBoxLayout(b);
        bv->addWidget(label("Choose the color depth of the remote session."));
        m_colors = new QComboBox;
        m_colors->addItem("High Color (15 bit)", 15), m_colors->addItem("High Color (16 bit)", 16), m_colors->addItem("True Color (24 bit)", 24), m_colors->addItem("Highest Quality (32 bit)", 32);
        bv->addWidget(m_colors, 0, Qt::AlignLeft);
        v->addStretch(1);
        // Local resources
        v = page("Local Resources");
        b = group(v, "Remote audio");
        auto *f = new QFormLayout(b);
        m_audio = new QComboBox;
        m_audio->addItem("Play on this computer", 0), m_audio->addItem("Do not play", 2), m_audio->addItem("Play on remote computer", 1);
        m_mic = check("&Record from this computer's microphone");
        f->addRow("Remote audio playback:", m_audio), f->addRow(m_mic);
        b = group(v, "Keyboard");
        f = new QFormLayout(b);
        m_keys = new QComboBox;
        m_keys->addItem("On this computer", 0), m_keys->addItem("On the remote computer", 1), m_keys->addItem("Only when using the full screen", 2);
        f->addRow("Windows key combinations:", m_keys);
        b = group(v, "Local devices and resources");
        bv = new QVBoxLayout(b);
        bv->addWidget(label("Choose what you want to use in your remote session."));
        m_printers = check("Prin&ters"), m_clipboard = check("C&lipboard"), m_drives = check("My personal folder and USB &drives");
        bv->addWidget(m_printers), bv->addWidget(m_clipboard), bv->addWidget(m_drives);
        v->addStretch(1);
        // Programs
        v = page("Programs");
        b = group(v, "Start a program");
        bv = new QVBoxLayout(b);
        m_starts = check("&Start the following program on connection");
        m_program = new QLineEdit, m_folder = new QLineEdit;
        bv->addWidget(m_starts), bv->addWidget(new QLabel("Program path and file name:")), bv->addWidget(m_program), bv->addWidget(new QLabel("Start in the following folder:")), bv->addWidget(m_folder);
        for (auto *x : {m_program, m_folder})
            connect(m_starts, &QCheckBox::toggled, x, &QWidget::setEnabled);
        v->addStretch(1);
        // Experience
        v = page("Experience");
        b = group(v, "Performance");
        bv = new QVBoxLayout(b);
        bv->addWidget(label("Choose your connection speed to optimize performance."));
        m_speed = new QComboBox;
        m_speed->addItem("Detect connection quality automatically", 7), m_speed->addItem("Modem (56 kbps)", 1), m_speed->addItem("Low-speed broadband (256 kbps - 2 Mbps)", 2), m_speed->addItem("High-speed broadband (2 Mbps - 10 Mbps)", 4), m_speed->addItem("WAN (10 Mbps or higher)", 5), m_speed->addItem("LAN (10 Mbps or higher)", 6);
        bv->addWidget(m_speed);
        bv->addWidget(label("Allow the following:"));
        m_background = check("Desktop &background"), m_fonts = check("Font s&moothing"), m_glass = check("Desktop com&position"), m_dragging = check("Show &window contents while dragging"), m_animation = check("Menu and window &animation"), m_themes = check("&Visual styles"), m_cache = check("Persistent bitmap cac&hing");
        for (auto *x : {m_background, m_fonts, m_glass, m_dragging, m_animation, m_themes, m_cache})
            bv->addWidget(x);
        connect(m_speed, &QComboBox::activated, this, [this] { // as Windows does it
            const int s = m_speed->currentData().toInt();
            m_background->setChecked(s >= 5), m_dragging->setChecked(s >= 4), m_animation->setChecked(s >= 4), m_glass->setChecked(s >= 4), m_fonts->setChecked(s >= 5), m_themes->setChecked(s >= 2);
        });
        m_again = check("&Reconnect if the connection is dropped");
        v->addWidget(m_again);
        v->addStretch(1);
        // Advanced
        v = page("Advanced");
        b = group(v, "Server authentication");
        bv = new QVBoxLayout(b);
        bv->addWidget(label("Server authentication verifies that you are connecting to the intended remote computer. If the identity of the remote computer can't be verified:"));
        m_identity = new QComboBox;
        m_identity->addItem("Connect and don't warn me", 0), m_identity->addItem("Warn me", 2), m_identity->addItem("Do not connect", 1);
        bv->addWidget(m_identity, 0, Qt::AlignLeft);
        b = group(v, "Connect from anywhere");
        bv = new QVBoxLayout(b);
        m_gateway = check("&Use a Remote Desktop Gateway to reach the computer from outside:");
        m_gatewayName = new QLineEdit;
        connect(m_gateway, &QCheckBox::toggled, m_gatewayName, &QWidget::setEnabled);
        bv->addWidget(m_gateway), bv->addWidget(m_gatewayName);
        v->addStretch(1);

        auto *w = new QWidget;
        auto *wv = new QVBoxLayout(w);
        wv->setContentsMargins(12, 12, 12, 0);
        wv->addWidget(t);
        return w;
    }
    void expand(bool on)
    {
        m_simple->setVisible(!on), m_tabs->setVisible(on);
        m_more->setText(on ? "Hide &Options" : "Show &Options");
        m_more->setIcon(icon(on ? "arrow-up" : "arrow-down", on ? "go-up" : "go-down"));
        fill();
        (on ? m_computer2 : m_computer)->setFocus();
        QMetaObject::invokeMethod(this, [this] {
            centralWidget()->layout()->activate(), layout()->activate();
            const auto s = layout()->totalSizeHint();
            setFixedSize(qMax(s.width(), 440), s.height());
        }, Qt::QueuedConnection);
    }

    // --- settings and widgets
    static void pick(QComboBox *c, int value) { c->setCurrentIndex(qMax(0, c->findData(value))); }
    void fill()
    {
        m_filling = true;
        const auto &r = m_rdp;
        m_computer->setEditText(r.text("full address")), m_computer2->setEditText(r.text("full address"));
        m_name->setText(r.text("username"));
        int s = m_sizes.size();
        if (r.number("screen mode id") == 1)
            for (s = 0; s < m_sizes.size() - 1 && m_sizes[s].width() * m_sizes[s].height() < r.number("desktopwidth") * r.number("desktopheight");)
                ++s;
        m_size->setValue(s);
        tellSize();
        m_all->setChecked(r.on("use multimon"));
        pick(m_colors, r.number("session bpp")), pick(m_audio, r.number("audiomode")), pick(m_keys, r.number("keyboardhook")), pick(m_speed, r.number("connection type")), pick(m_identity, r.number("authentication level"));
        m_mic->setChecked(r.on("audiocapturemode"));
        m_printers->setChecked(r.on("redirectprinters")), m_clipboard->setChecked(r.on("redirectclipboard")), m_drives->setChecked(!r.text("drivestoredirect").isEmpty());
        m_program->setText(r.text("alternate shell")), m_folder->setText(r.text("shell working directory"));
        m_starts->setChecked(!m_program->text().isEmpty());
        m_program->setEnabled(m_starts->isChecked()), m_folder->setEnabled(m_starts->isChecked());
        m_background->setChecked(!r.on("disable wallpaper")), m_fonts->setChecked(r.on("allow font smoothing")), m_glass->setChecked(r.on("allow desktop composition")), m_dragging->setChecked(!r.on("disable full window drag")), m_animation->setChecked(!r.on("disable menu anims")), m_themes->setChecked(!r.on("disable themes"));
        m_cache->setChecked(r.on("bitmapcachepersistenable")), m_again->setChecked(r.on("autoreconnection enabled"));
        m_gateway->setChecked(r.on("gatewayusagemethod")), m_gatewayName->setText(r.text("gatewayhostname")), m_gatewayName->setEnabled(m_gateway->isChecked());
        m_filling = false;
        tell();
    }
    void take()
    {
        auto &r = m_rdp;
        r.set("full address", (m_tabs->isHidden() ? m_computer : m_computer2)->currentText().trimmed());
        if (m_tabs->isHidden())
            return;
        r.set("username", m_name->text().trimmed());
        const int s = m_size->value();
        r.set("screen mode id", s < m_sizes.size() ? 1 : 2);
        if (s < m_sizes.size())
            r.set("desktopwidth", m_sizes[s].width()), r.set("desktopheight", m_sizes[s].height());
        r.set("use multimon", int(m_all->isChecked()));
        r.set("session bpp", m_colors->currentData().toInt()), r.set("audiomode", m_audio->currentData().toInt()), r.set("keyboardhook", m_keys->currentData().toInt()), r.set("connection type", m_speed->currentData().toInt()), r.set("authentication level", m_identity->currentData().toInt());
        r.set("audiocapturemode", int(m_mic->isChecked()));
        r.set("redirectprinters", int(m_printers->isChecked())), r.set("redirectclipboard", int(m_clipboard->isChecked())), r.set("drivestoredirect", m_drives->isChecked() ? QString("*") : QString());
        r.set("alternate shell", m_starts->isChecked() ? m_program->text() : QString()), r.set("shell working directory", m_starts->isChecked() ? m_folder->text() : QString());
        r.set("disable wallpaper", int(!m_background->isChecked())), r.set("allow font smoothing", int(m_fonts->isChecked())), r.set("allow desktop composition", int(m_glass->isChecked())), r.set("disable full window drag", int(!m_dragging->isChecked())), r.set("disable menu anims", int(!m_animation->isChecked())), r.set("disable themes", int(!m_themes->isChecked()));
        r.set("bitmapcachepersistenable", int(m_cache->isChecked())), r.set("autoreconnection enabled", int(m_again->isChecked()));
        r.set("gatewayusagemethod", int(m_gateway->isChecked())), r.set("gatewayhostname", m_gatewayName->text().trimmed());
    }
    void tellSize()
    {
        const bool full = m_size->value() >= m_sizes.size();
        m_sizeText->setText(full ? QString("Full Screen") : QString("%1 by %2 pixels").arg(m_sizes[m_size->value()].width()).arg(m_sizes[m_size->value()].height()));
        m_all->setEnabled(full);
    }
    void tell() ///< who signs in, and with which password
    {
        const auto h = m_rdp.host(), user = m_rdp.text("username");
        m_user->setText(user.isEmpty() ? "None specified" : user);
        const auto t = !h.isEmpty() && Passwords::known(h) ? QString("Saved credentials will be used to connect to this computer. You can <a href=\"edit\">edit</a> or <a href=\"delete\">delete</a> these credentials.") : QString("You will be asked for credentials when you connect.");
        m_note->setText(t), m_note2->setText(t);
    }
    void save(QString file)
    {
        if (file.isEmpty())
            file = QFileDialog::getSaveFileName(this, "Save As", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + '/' + (m_rdp.host().isEmpty() ? "Connection" : m_rdp.host()) + ".rdp", "Remote desktop connections (*.rdp)");
        if (file.isEmpty())
            return;
        if (!file.endsWith(".rdp", Qt::CaseInsensitive))
            file += ".rdp";
        if (m_rdp.save(file))
            m_file = file;
        else
            error(this, Title, "The connection could not be saved", "You may not have permission to write in this folder.");
    }

    // --- connecting
    /// Asks for name and password. Empty user: cancelled.
    std::pair<QString, QString> password(const QString &host, const QString &user, const QString &trouble = {}, bool keep = false)
    {
        Dialog d(this, "Lin09 Security");
        d.setInstruction("Enter your credentials", icon("dialog-password"));
        d.body()->addWidget(label(trouble.isEmpty() ? QString("These credentials will be used to connect to %1.").arg(host.toHtmlEscaped()) : trouble));
        auto *f = new QFormLayout;
        auto *name = new QLineEdit(user), *word = new QLineEdit;
        word->setEchoMode(QLineEdit::Password);
        f->addRow("User name:", name), f->addRow("Password:", word);
        d.body()->addLayout(f);
        auto *remember = new QCheckBox("&Remember my credentials");
        remember->setChecked(keep);
        d.body()->addWidget(remember);
        d.addButton("OK", true), d.addButton("Cancel");
        (user.isEmpty() ? name : word)->setFocus();
        for (;;) {
            if (d.choose() != 0)
                return {};
            if (!name->text().trimmed().isEmpty())
                break;
        }
        const auto u = name->text().trimmed();
        m_rdp.set("username", u);
        if (remember->isChecked() && !Passwords::put(this, host, u, word->text()))
            message(this, Title, "The password could not be saved", "The wallet of Lin09 is closed. You can connect anyway.");
        return {u, word->text()};
    }
    void begin()
    {
        const auto h = m_rdp.host();
        if (h.isEmpty()) {
            message(this, Title, "Enter the name of a computer", "Type the name or the address of the computer that you want to connect to.");
            return m_computer->setFocus();
        }
        if (m_process)
            return message(this, Title, "You are already connected", "Close the remote desktop first, or start this program again.");
        auto *d = new Dialog(this, Title); // "Connecting to"
        m_wait = d;
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setInstruction("Connecting to: " + h, icon("org.lin09.remotedesktop"));
        auto *what = label("Initiating remote connection...");
        d->body()->addWidget(what);
        auto *bar = new QProgressBar;
        bar->setRange(0, 0);
        d->body()->addWidget(bar);
        d->addButton("Cancel");
        d->setMinimumWidth(380);
        connect(d, &QDialog::finished, this, [this] {
            if (m_process)
                m_cancelled = true, m_process->terminate();
        });
        d->open();
        if (!m_rdp.text("gatewayhostname").isEmpty() && m_rdp.on("gatewayusagemethod"))
            return go({}); // only the gateway can reach it
        auto *c = new Check(h, m_rdp.port(), d);
        connect(c, &Check::failed, this, [this](const QString &why) { over(), error(this, Title, "Remote Desktop can't connect to the remote computer", why); });
        connect(c, &Check::done, this, [this, h](const QSslCertificate &x, bool trusted, const QStringList &faults) {
            const auto print = QString::fromLatin1(x.digest(QCryptographicHash::Sha256).toHex(':'));
            auto known = App::config("Trusted");
            const auto key = h.toLower() + ':' + QString::number(m_rdp.port());
            const auto old = known.readEntry(key, QString());
            if (trusted || (!old.isEmpty() && old == print) || m_rdp.number("authentication level") == 0)
                return go(print);
            m_wait->hide();
            if (m_rdp.number("authentication level") == 1)
                return over(), error(this, Title, "The identity of the remote computer can't be verified", "The settings of this connection say not to connect in this case.");
            Dialog q(this, Title);
            q.setInstruction(old.isEmpty() ? "The identity of the remote computer cannot be verified. Do you want to connect anyway?" : "The identity of the remote computer has changed. Do you want to connect anyway?", icon(old.isEmpty() ? "security-medium" : "security-low", "dialog-warning"));
            if (!old.isEmpty())
                q.body()->addWidget(label("<b>Somebody may be pretending to be this computer.</b> It may also have been installed again. If you are not sure, ask the person who looks after it."));
            auto *f = new QFormLayout;
            const auto name = x.subjectInfo(QSslCertificate::CommonName).join(", ");
            f->addRow("Name in the certificate:", new QLabel(x.isNull() ? "(none)" : name.isEmpty() ? "(no name)" : name));
            f->addRow("Certificate errors:", label(faults.join("<br>").toHtmlEscaped().replace("&lt;br&gt;", "<br>")));
            if (!x.isNull())
                f->addRow("Fingerprint (SHA-256):", label(print.left(47) + "<br>" + print.mid(48), .9));
            q.body()->addLayout(f);
            auto *never = new QCheckBox("&Don't ask me again for connections to this computer");
            never->setEnabled(!x.isNull());
            q.addFooter(never);
            q.addButton("Yes"), q.addButton("No", true);
            if (q.choose() != 0)
                return over();
            if (never->isChecked())
                known.writeEntry(key, print), known.syncNow();
            m_wait->show();
            go(print);
        });
    }
    void go(const QString &print, const QString &trouble = {})
    {
        const auto h = m_rdp.host();
        std::pair<QString, QString> who;
        if (trouble.isEmpty() && Passwords::known(h))
            who = Passwords::get(this, h);
        if (who.first.isEmpty()) {
            m_wait->hide();
            who = password(h, m_rdp.text("username"), trouble);
            if (who.first.isEmpty())
                return over();
            m_wait->show();
        }
        auto c = App::config();
        auto recent = c.readEntry("Recent", QStringList());
        recent.removeAll(m_rdp.text("full address")), recent.prepend(m_rdp.text("full address"));
        c.writeEntry("Recent", recent.mid(0, 10));
        m_rdp.save(ownFile());

        m_process = processOf(this);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("SDL_APP_ID", "org.lin09.remotedesktop");
        env.insert("XDG_CONFIG_HOME", settings());
        m_process->setProcessEnvironment(env);
        m_process->setStandardOutputFile(QProcess::nullDevice());
        m_process->setStandardErrorFile(QProcess::nullDevice());
        m_cancelled = false;
        connect(m_process, &QProcess::finished, this, [this, print](int code) {
            m_there.stop();
            m_process->deleteLater(), m_process = nullptr;
            QMetaObject::invokeMethod(this, [this, code, print] { ended(code, print); }, Qt::QueuedConnection);
        });
        connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart)
                return;
            m_there.stop();
            m_process->deleteLater(), m_process = nullptr;
            over();
            error(this, Title, "Remote Desktop could not be started", "The program sdl-freerdp is missing. Install the package freerdp.");
        });
        m_process->start("sdl-freerdp", {"/args-from:stdin"}); // on the command line everybody could read the password
        m_process->write(m_rdp.arguments(who.first, who.second, print).join('\n').toUtf8() + '\n');
        m_process->closeWriteChannel();
        m_there.start(2500);
    }
    void over() ///< back to the first window
    {
        if (m_wait)
            m_wait->disconnect(this), m_wait->close();
        show(), raise(), activateWindow();
    }
    void ended(int code, const QString &print)
    {
        const bool open = !isVisible();
        if (m_cancelled)
            return over();
        // the numbers of FreeRDP's clients (sdl_utils.hpp, xfreerdp.h)
        static const QMap<int, QString> why{
            {1, "The connection was ended by the remote computer."}, {3, "You were disconnected because nothing was done for a long time."}, {4, "The time for this session is over."}, {5, "Another person has connected to the remote computer."}, {6, "The remote computer has run out of memory."}, {7, "The remote computer has refused the connection."},
            {131, "The remote computer does not answer."}, {133, "The two computers could not agree on a way to connect safely."}, {135, "The account is locked because of too many wrong passwords. Try again later."}, {139, "The name of the computer could not be looked up."}, {140, "A computer with this name could not be found."}, {141, "The remote computer does not answer."}, {143, "A safe connection could not be made. The certificate of the remote computer may have changed."}, {144, "The account may not use remote desktop on this computer."}, {147, "The connection to the remote computer was lost."}, {148, "The password has expired. Change it on the remote computer first."}, {149, "The password must be changed before the first sign-in."}, {150, "The server that checks the password can't be reached."}, {151, "The account is turned off."}, {152, "The password has expired. Change it on the remote computer first."}, {156, "The account may not be used in this way, for example with an empty password or at this hour."}, {157, "The account has expired."}, {158, "The account may not use remote desktop on this computer."}};
        static const QList<int> wrong{132, 134, 153, 154, 155, 159};
        if (wrong.contains(code)) {
            show();
            Passwords::known(m_rdp.host()) ? Passwords::remove(this, m_rdp.host()) : void();
            if (m_wait)
                return go(print, "The logon attempt failed. Check the user name and the password.");
            return begin();
        }
        over();
        if (code == 0 || code == 2 || code == 11 || code == 12 || (code == 145 && open)) // signed out, or the window was closed
            return tell();
        error(this, Title, open ? "The remote desktop was disconnected" : "Remote Desktop can't connect to the remote computer", why.value(code, QString("The connection has ended (number %1).").arg(code)));
    }
    /// FreeRDP's own shortcuts need the right Shift key alone, which gets in the way of typing. These are the ones of Windows.
    static QString settings()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir + "/freerdp");
        QFile f(dir + "/freerdp/sdl-freerdp.json");
        if (f.open(QIODevice::WriteOnly))
            f.write(R"({"SDL_KeyModMask": ["KMOD_LCTRL", "KMOD_LALT"], "SDL_Fullscreen": "SDL_SCANCODE_PAUSE", "SDL_Minimize": "SDL_SCANCODE_HOME", "SDL_Grab": "SDL_SCANCODE_INSERT", "SDL_Resizeable": "SDL_SCANCODE_PAGEUP", "SDL_Info": "SDL_SCANCODE_PAGEDOWN", "SDL_Disconnect": "SDL_SCANCODE_SCROLLLOCK"})");
        return dir;
    }

    Rdp m_rdp;
    QString m_file;
    QWidget *m_simple, *m_tabs;
    QComboBox *m_computer, *m_computer2, *m_colors, *m_audio, *m_keys, *m_speed, *m_identity;
    QLabel *m_user, *m_note, *m_note2, *m_sizeText;
    QLineEdit *m_name, *m_program, *m_folder, *m_gatewayName;
    QSlider *m_size;
    QList<QSize> m_sizes;
    QCheckBox *m_all, *m_mic, *m_printers, *m_clipboard, *m_drives, *m_starts, *m_background, *m_fonts, *m_glass, *m_dragging, *m_animation, *m_themes, *m_cache, *m_again, *m_gateway;
    QToolButton *m_more;
    QPushButton *m_connect;
    QPointer<Dialog> m_wait;
    QProcess *m_process = nullptr;
    QTimer m_there;
    bool m_filling = false, m_cancelled = false;
};
}

int main(int argc, char **argv)
{
    App app(argc, argv, {"remotedesktop", Title, "Connects to another computer and uses its desktop here."});
    auto *w = new Remote;
    const auto args = app.arguments().mid(1);
    const bool edit = args.contains("--edit") || args.contains("/edit"); // "Edit" in the menu of a saved connection
    for (auto a : args) {
        if (a.startsWith("--") || a == "/edit")
            continue;
        if (a.startsWith("/v:", Qt::CaseInsensitive)) // mstsc /v:office-pc
            a = a.mid(3);
        const QUrl u(a);
        if (u.scheme() == "rdp") // rdp://office-pc
            w->computer(u.host() + (u.port() > 0 ? ':' + QString::number(u.port()) : QString()), !edit);
        else if (const auto file = app.files({a}).value(0); QFile::exists(file))
            w->open(file, !edit);
        else
            w->computer(a, !edit);
        break;
    }
    w->show();
    return app.exec();
}
