// SPDX-License-Identifier: GPL-2.0-or-later
// Personalization, Desktop Icons, Window Color, Taskbar and Start Menu, Desktop Gadgets
#include "pages.h"
#include "look.h"
#include "system.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <KUser>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

using namespace Lin09;

// ---------------------------------------------------------------- themes

namespace
{
struct Glass {
    QColor color;
    int intensity = 45;
    bool transparent = true;
    bool operator==(const Glass &o) const { return color.rgb() == o.color.rgb() && intensity == o.intensity && transparent == o.transparent; }
};
struct Theme {
    QString file, name, group, wallpaper, background, scheme, sounds, pointers;
    Glass glass;
    bool own() const { return file.startsWith(QDir::homePath()); }
};
}

static KConfigGroup glassGroup() { return KSharedConfig::openConfig("lin09glassrc", KConfig::SimpleConfig)->group("Glass"); }
static Glass glassNow()
{
    auto g = glassGroup();
    g.config()->reparseConfiguration();
    return {QColor(g.readEntry("Color", "#74b8fc")), g.readEntry("Intensity", 45), g.readEntry("Transparency", true)};
}
static void setGlass(const Glass &s)
{
    auto g = glassGroup();
    g.writeEntry("Color", s.color.name(), KConfig::Notify);
    g.writeEntry("Intensity", s.intensity, KConfig::Notify);
    g.writeEntry("Transparency", s.transparent, KConfig::Notify);
    g.config()->syncNow();
}

static QList<Theme> themes()
{
    QList<Theme> l;
    for (const auto &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "lin09/themes", QStandardPaths::LocateDirectory))
        for (const auto &f : QDir(dir).entryInfoList({"*.theme"}, QDir::Files, QDir::Name)) {
            const KConfig c(f.filePath(), KConfig::SimpleConfig);
            const auto g = c.group("Theme");
            l << Theme{f.filePath(), g.readEntry("Name"), g.readEntry("Group", "Aero"), g.readEntry("Wallpaper"), g.readEntry("Background"), g.readEntry("ColorScheme", "Lin09"), g.readEntry("Sounds", "lin09"), g.readEntry("Pointers", "lin09-aero"),
                       {QColor(g.readEntry("Color", "#74b8fc")), g.readEntry("Intensity", 45), g.readEntry("Transparency", true)}};
        }
    return l;
}

/// What is set now
static Theme themeNow()
{
    Theme t;
    t.name = "Unsaved Theme";
    const auto w = QJsonDocument::fromJson(desktopScript("const d = desktops()[0]; d.currentConfigGroup = ['Wallpaper', d.wallpaperPlugin, 'General'];"
                                                          "print(JSON.stringify({plugin: d.wallpaperPlugin, image: String(d.readConfig('Image')), color: String(d.readConfig('Color'))}))").toUtf8())
                       .object();
    t.wallpaper = w["image"].toString();
    if (t.wallpaper.startsWith("file://"))
        t.wallpaper = QUrl(t.wallpaper).toLocalFile();
    while (t.wallpaper.endsWith('/'))
        t.wallpaper.chop(1);
    if (w["plugin"].toString() == "org.kde.color") {
        const auto p = w["color"].toString().split(',');
        t.wallpaper.clear(), t.background = p.size() > 2 ? QColor(p[0].toInt(), p[1].toInt(), p[2].toInt()).name() : w["color"].toString();
    } else if (t.wallpaper.isEmpty())
        t.wallpaper = "/usr/share/wallpapers/Lin09";
    // a picture inside a wallpaper folder stands for the folder
    if (const int i = t.wallpaper.indexOf("/contents/images/"); i > 0)
        t.wallpaper.truncate(i);
    const auto k = KSharedConfig::openConfig("kdeglobals");
    k->reparseConfiguration();
    t.scheme = k->group("General").readEntry("ColorScheme", "Lin09");
    t.sounds = k->group("Sounds").readEntry("Theme", "lin09");
    t.pointers = KSharedConfig::openConfig("kcminputrc")->group("Mouse").readEntry("cursorTheme", "lin09-aero");
    t.glass = glassNow();
    return t;
}
static bool same(const Theme &a, const Theme &b)
{
    return QFileInfo(a.wallpaper).fileName() == QFileInfo(b.wallpaper).fileName() && (!a.wallpaper.isEmpty() || QColor(a.background) == QColor(b.background)) && a.scheme == b.scheme && a.sounds == b.sounds && a.pointers == b.pointers && a.glass == b.glass;
}

static void applyTheme(QObject *context, const Theme &t)
{
    // the glass first: it changes at once and softly
    setGlass(t.glass);
    const auto quoted = [](const QString &s) { return QString::fromUtf8(QJsonDocument(QJsonObject{{"x", s}}).toJson(QJsonDocument::Compact)).section(':', 1).chopped(1); };
    if (t.wallpaper.isEmpty()) {
        const QColor c(t.background);
        desktopScript(QString("for (const d of desktops()) { d.wallpaperPlugin = 'org.kde.color'; d.currentConfigGroup = ['Wallpaper', 'org.kde.color', 'General']; d.writeConfig('Color', '%1,%2,%3'); d.reloadConfig(); }").arg(c.red()).arg(c.green()).arg(c.blue()));
    } else
        desktopScript(QString("for (const d of desktops()) { d.wallpaperPlugin = 'org.kde.image'; d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General']; d.writeConfig('Image', %1); d.reloadConfig(); }").arg(quoted(QUrl::fromLocalFile(t.wallpaper).toString())));
    // other programs write these files too: look at them again before comparing
    const auto k = KSharedConfig::openConfig("kdeglobals"), mouse = KSharedConfig::openConfig("kcminputrc");
    k->reparseConfiguration();
    mouse->reparseConfiguration();
    if (k->group("Sounds").readEntry("Theme", "lin09") != t.sounds) {
        k->group("Sounds").writeEntry("Theme", t.sounds, KConfig::Notify);
        k->syncNow();
    }
    if (k->group("General").readEntry("ColorScheme", "Lin09") != t.scheme)
        runLater(context, "plasma-apply-colorscheme", {t.scheme});
    if (mouse->group("Mouse").readEntry("cursorTheme", "lin09-aero") != t.pointers)
        runLater(context, "plasma-apply-cursortheme", {t.pointers});
}

static QImage wallpaperImage(const Theme &t, const QSize &size)
{
    QString f = t.wallpaper;
    if (QFileInfo(f).isDir()) {
        f = t.wallpaper + "/contents/screenshot.jpg";
        if (!QFileInfo::exists(f))
            f = t.wallpaper + "/contents/screenshot.png";
        if (!QFileInfo::exists(f)) {
            const auto l = QDir(t.wallpaper + "/contents/images").entryInfoList(QDir::Files, QDir::Size | QDir::Reversed);
            f = l.isEmpty() ? QString() : l[0].filePath();
        }
    }
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(t.background.isEmpty() ? QColor(0x1f5fa8) : QColor(t.background));
    if (!f.isEmpty()) {
        QImageReader r(f);
        r.setAutoTransform(true);
        if (r.size().isValid())
            r.setScaledSize(r.size().scaled(size, Qt::KeepAspectRatioByExpanding));
        const auto i = r.read();
        QPainter p(&out);
        p.drawImage((size.width() - i.width()) / 2, (size.height() - i.height()) / 2, i);
    }
    return out;
}

static QColor glassTint(const Glass &g)
{
    // on white, as strong as the glass of a window
    const qreal k = g.transparent ? .25 + g.intensity / 100. * .6 : .92;
    return QColor(int(255 + (g.color.red() - 255) * k), int(255 + (g.color.green() - 255) * k), int(255 + (g.color.blue() - 255) * k));
}

/// The picture of a theme: the wallpaper with a corner of glass
static QPixmap themePicture(const Theme &t, const QSize &size, qreal dpr)
{
    QPixmap x(size * dpr);
    x.setDevicePixelRatio(dpr);
    x.fill(Qt::transparent);
    QPainter p(&x);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(1.5, 1.5, size.width() - 5, size.height() - 5);
    p.fillRect(r.translated(1.5, 1.5), QColor(0, 0, 0, 50));
    p.fillRect(r, Qt::white);
    const QRect in = r.adjusted(2, 2, -2, -2).toRect();
    p.drawImage(in, wallpaperImage(t, in.size() * dpr));
    p.setBrush(Qt::NoBrush);
    p.setPen(QColor(0, 0, 0, 110));
    p.drawRect(r);
    const QRectF g(in.right() - 33, in.bottom() - 33, 28, 28);
    QLinearGradient l(g.topLeft(), g.bottomLeft());
    const QColor c = glassTint(t.glass);
    l.setColorAt(0, c.lighter(125)), l.setColorAt(.48, c.lighter(108)), l.setColorAt(.5, c), l.setColorAt(1, c.lighter(116));
    p.setPen(QPen(QColor(20, 40, 70, 190), 1));
    p.setBrush(l);
    p.drawRoundedRect(g, 4, 4);
    p.setPen(QPen(QColor(255, 255, 255, 190), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(g.adjusted(1, 1, -1, -1), 3, 3);
    return x;
}

// ---------------------------------------------------------------- Personalization

/// Picture, blue name and what is set, at the bottom of the page
class Corner : public QAbstractButton
{
public:
    Corner(const QPixmap &pic, const QString &name, const QString &now) : m_pic(pic), m_now(now), m_hover(new Hover(this))
    {
        setText(name);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
    }
    QSize sizeHint() const override { return {152, 100}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const auto s = m_pic.deviceIndependentSize();
        p.drawPixmap(QPointF((width() - s.width()) / 2, 4 + (54 - s.height()) / 2), m_pic);
        QFont f = font();
        f.setUnderline(underMouse() || hasFocus());
        p.setFont(f);
        p.setPen(linkBlue());
        p.drawText(QRect(0, 62, width(), 18), Qt::AlignCenter, text());
        f.setUnderline(false);
        p.setFont(f);
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(4, 79, width() - 8, 18), Qt::AlignCenter, fontMetrics().elidedText(m_now, Qt::ElideRight, width() - 8));
    }

private:
    QPixmap m_pic;
    QString m_now;
    Hover *m_hover;
};

class PersonalizationPage : public PageView
{
public:
    explicit PersonalizationPage(Panel *panel) : PageView(panel)
    {
        left = {{"Change desktop icons", "personalization?icons"}, {"Change mouse pointers", "mouse/1"}, {"Change your account picture", "users/6"}, {"Turn animations on or off", "effects"}, {"Advanced appearance settings", "advancedlook/1"}};
        setBackgroundRole(QPalette::Base);
        setAutoFillBackground(true);
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(24, 16, 18, 8);
        v->setSpacing(6);
        v->addWidget(label("Change the visuals and sounds on your computer", 1.32, blue()));
        v->addWidget(label("Click a theme to change the desktop background, window color, sounds, and mouse pointers all at once."));
        v->addSpacing(4);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *in = new QWidget;
        area->setBackgroundRole(QPalette::Base);
        in->setBackgroundRole(QPalette::Base);
        in->setAutoFillBackground(true);
        m_in = new QVBoxLayout(in);
        m_in->setContentsMargins(10, 6, 10, 6);
        m_in->setSpacing(3);
        area->setWidget(in);
        v->addWidget(area, 1);
        m_corners = new QHBoxLayout;
        m_corners->setContentsMargins(0, 4, 0, 0);
        v->addLayout(m_corners);
        refresh();
    }
    void refresh() override
    {
        for (auto *l : {static_cast<QLayout *>(m_in), static_cast<QLayout *>(m_corners)})
            while (l->count()) {
                auto *i = l->takeAt(0);
                if (i->widget())
                    i->widget()->hide(), i->widget()->deleteLater();
                delete i;
            }
        m_views.clear();
        m_now = themeNow();
        m_themes = themes();
        m_current = -1;
        for (int i = 0; i < m_themes.size(); ++i)
            if (m_current < 0 && same(m_themes[i], m_now))
                m_current = i;
        if (m_current >= 0)
            m_now.name = m_themes[m_current].name;
        else {
            m_now.group = "Mine";
            m_themes.prepend(m_now);
            m_current = 0;
        }
        group("My Themes", [](const Theme &t) { return t.group == "Mine" || t.own(); });
        group("Aero Themes", [](const Theme &t) { return t.group == "Aero" && !t.own(); });
        group("Basic and High Contrast Themes", [](const Theme &t) { return t.group == "Basic" && !t.own(); });
        m_in->addStretch(1);
        // what the theme consists of
        const qreal dpr = devicePixelRatio();
        Theme bare = m_now;
        QPixmap wall(QSize(72, 48) * dpr);
        wall.setDevicePixelRatio(dpr);
        {
            QPainter p(&wall);
            p.drawImage(QRect(0, 0, 72, 48), wallpaperImage(bare, QSize(72, 48) * dpr));
            p.setPen(QColor(0, 0, 0, 120));
            p.drawRect(QRectF(.5, .5, 71, 47));
        }
        QPixmap glass(QSize(48, 48) * dpr);
        glass.setDevicePixelRatio(dpr);
        glass.fill(Qt::transparent);
        {
            QPainter p(&glass);
            p.setRenderHint(QPainter::Antialiasing);
            QLinearGradient l(0, 0, 0, 48);
            const QColor c = glassTint(m_now.glass);
            l.setColorAt(0, c.lighter(125)), l.setColorAt(.48, c.lighter(108)), l.setColorAt(.5, c), l.setColorAt(1, c.lighter(116));
            p.setPen(QPen(QColor(20, 40, 70, 200), 1));
            p.setBrush(l);
            p.drawRoundedRect(QRectF(1.5, 1.5, 45, 45), 6, 6);
            p.setPen(QPen(QColor(255, 255, 255, 200), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(2.5, 2.5, 43, 43), 5, 5);
        }
        const auto corner = [this](const QPixmap &pic, const QString &name, const QString &now, const QString &target) {
            auto *c = new Corner(pic, name, now);
            QObject::connect(c, &QAbstractButton::clicked, this, [this, target] { m_panel->go(target); });
            m_corners->addWidget(c);
        };
        m_corners->addStretch(1);
        corner(wall, "Desktop Background", m_now.wallpaper.isEmpty() ? "Solid color" : wallpaperName(m_now.wallpaper), "background");
        corner(glass, "Window Color", colorName(m_now.glass.color), "windowcolor");
        corner(icon("audio-speakers").pixmap(QSize(48, 48), dpr), "Sounds", soundName(m_now.sounds), "sound/2");
        corner(icon("lin09-lock", "system-lock-screen").pixmap(QSize(48, 48), dpr), "Screen Lock", KSharedConfig::openConfig("kscreenlockerrc")->group("Daemon").readEntry("Autolock", true) ? "On" : "Off", "lock");
        m_corners->addStretch(1);
    }
    static QString colorName(const QColor &c);
    static QString wallpaperName(const QString &path)
    {
        QFile f(path + "/metadata.json");
        if (f.open(QIODevice::ReadOnly))
            if (const auto n = QJsonDocument::fromJson(f.readAll())["KPlugin"]["Name"].toString(); !n.isEmpty())
                return n;
        return QFileInfo(path).completeBaseName();
    }
    static QString soundName(const QString &theme)
    {
        const auto f = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "sounds/" + theme + "/index.theme");
        return f.isEmpty() ? theme : KConfig(f, KConfig::SimpleConfig).group("Sound Theme").readEntry("Name", theme);
    }

private:
    void group(const QString &title, std::function<bool(const Theme &)> fits)
    {
        QList<int> l;
        for (int i = 0; i < m_themes.size(); ++i)
            if (fits(m_themes[i]))
                l << i;
        if (l.isEmpty())
            return;
        auto *head = new QWidget;
        auto *h = new QHBoxLayout(head);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(new Heading(QString("%1 (%2)").arg(title).arg(l.size())), 1);
        if (title == "My Themes" && m_themes[l[0]].group == "Mine") {
            auto *save = new Link("Save theme", nullptr, [this] { saveTheme(); });
            save->wrap = false;
            h->addWidget(save);
        }
        m_in->addWidget(head);
        auto *view = new Gallery({128, 82}, {144, 116});
        for (int i : l) {
            auto *item = new QListWidgetItem(QIcon(themePicture(m_themes[i], {128, 82}, devicePixelRatio())), m_themes[i].name, view);
            item->setData(Qt::UserRole, i);
            item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
            item->setSelected(i == m_current);
        }
        QObject::connect(view, &QListWidget::itemClicked, this, [this, view](QListWidgetItem *i) {
            for (auto *o : m_views)
                if (o != view)
                    o->clearSelection();
            const int n = i->data(Qt::UserRole).toInt();
            if (n == m_current)
                return;
            QApplication::setOverrideCursor(Qt::BusyCursor);
            applyTheme(this, m_themes[n]);
            QApplication::restoreOverrideCursor();
            QTimer::singleShot(900, this, [this] { refresh(); });
        });
        QObject::connect(view, &QListWidget::itemActivated, view, &QListWidget::itemClicked);
        QObject::connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &p) {
            const auto *i = view->itemAt(p);
            if (!i)
                return;
            const Theme t = m_themes[i->data(Qt::UserRole).toInt()];
            QMenu m;
            if (t.group == "Mine")
                m.addAction("Save theme", this, [this] { saveTheme(); });
            else if (t.own())
                m.addAction(icon("edit-delete"), "Delete theme", this, [this, t] {
                    QFile::remove(t.file);
                    refresh();
                });
            else
                m.addAction("This theme belongs to Lin09")->setEnabled(false);
            m.exec(view->viewport()->mapToGlobal(p));
        });
        m_views << view;
        m_in->addWidget(view);
    }
    void saveTheme()
    {
        Dialog d(m_panel, "Save Theme As");
        d.body()->addWidget(label("Theme name:"));
        auto *e = new QLineEdit;
        d.body()->addWidget(e);
        auto *ok = d.addButton("Save", true);
        ok->setEnabled(false);
        d.addButton("Cancel");
        QObject::connect(e, &QLineEdit::textChanged, ok, [ok](const QString &t) { ok->setEnabled(!t.trimmed().isEmpty()); });
        d.setMinimumWidth(340);
        e->setFocus();
        if (d.choose() != 0)
            return;
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/lin09/themes/";
        QDir().mkpath(dir);
        QString name = e->text().trimmed(), base = name;
        base.replace('/', '-');
        KConfig c(dir + base + ".theme", KConfig::SimpleConfig);
        auto g = c.group("Theme");
        g.writeEntry("Name", name), g.writeEntry("Group", "Aero"), g.writeEntry("Wallpaper", m_now.wallpaper), g.writeEntry("Background", m_now.background);
        g.writeEntry("Color", m_now.glass.color.name()), g.writeEntry("Intensity", m_now.glass.intensity), g.writeEntry("Transparency", m_now.glass.transparent);
        g.writeEntry("ColorScheme", m_now.scheme), g.writeEntry("Sounds", m_now.sounds), g.writeEntry("Pointers", m_now.pointers);
        c.syncNow();
        refresh();
    }
    QVBoxLayout *m_in;
    QHBoxLayout *m_corners;
    QList<Theme> m_themes;
    QList<Gallery *> m_views;
    Theme m_now;
    int m_current = -1;
};

// ---- the icons of Lin09 on the desktop

/// "Desktop Icon Settings"
static PageView *desktopIconsPage(Panel *panel)
{
    auto *s = new Sheet(panel, "Choose the icons of your desktop", "Select a check box to show an icon on the desktop.");
    const QDir from("/usr/share/lin09/desktop-icons"), desktop(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    auto *g = new QGridLayout;
    g->setContentsMargins(12, 0, 0, 0);
    g->setVerticalSpacing(10);
    int n = 0;
    for (const auto &[file, name, pic] : {std::tuple{"computer.desktop", "Computer", "computer"}, {"user-home.desktop", "User's Files", "user-home"}, {"network.desktop", "Network", "network-workgroup"}, {"recycle-bin.desktop", "Recycle Bin", "user-trash"}, {"control-panel.desktop", "Control Panel", "org.lin09.controlpanel"}}) {
        auto *b = new QCheckBox(name);
        b->setIcon(icon(pic));
        b->setIconSize({32, 32});
        b->setChecked(desktop.exists(file));
        QObject::connect(b, &QCheckBox::toggled, s, [=](bool on) {
            const auto to = desktop.filePath(file);
            if (!on)
                QFile::remove(to);
            else if (QFile::copy(from.filePath(file), to)) {
                QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::ReadOther);
                // the folder has the name of its owner
                if (const QString owner = KUser().property(KUser::FullName).toString(); file == QLatin1String("user-home.desktop") && !owner.isEmpty()) {
                    KConfig c(to, KConfig::SimpleConfig);
                    KConfigGroup g(&c, "Desktop Entry");
                    g.deleteEntry("Name[hu]");
                    g.writeEntry("Name", owner);
                }
            }
        });
        g->addWidget(b, n / 2, n % 2);
        ++n;
    }
    g->setColumnStretch(1, 1);
    g->setHorizontalSpacing(60);
    s->add(g);
    s->gap(10);
    s->link("Change the pictures of icons", "kcm:kcm_icons");
    s->stretch();
    return s;
}

PageView *personalizationPage(Panel *panel, const QString &args) { return args == "icons" ? desktopIconsPage(panel) : new PersonalizationPage(panel); }

// ---------------------------------------------------------------- Window Color

namespace
{
struct Swatch {
    const char *name;
    QRgb color;
    int intensity;
};
const Swatch swatches[] = {{"Sky", 0x74b8fc, 45}, {"Twilight", 0x0046ad, 66}, {"Sea", 0x32cdcd, 50}, {"Leaf", 0x14a600, 40}, {"Lime", 0x97d937, 40}, {"Sun", 0xfadc0e, 33}, {"Pumpkin", 0xff9c00, 50}, {"Ruby", 0xce0f0f, 66},
                           {"Fuchsia", 0xff0099, 40}, {"Blush", 0xfcc7f8, 44}, {"Violet", 0x6e3ba1, 52}, {"Lavender", 0x8d5a94, 32}, {"Taupe", 0x98844c, 40}, {"Chocolate", 0x4f1b1b, 66}, {"Slate", 0x555555, 50}, {"Frost", 0xfcfcfc, 33}};
}

QString PersonalizationPage::colorName(const QColor &c)
{
    for (const auto &s : swatches)
        if ((c.rgb() & 0xffffff) == s.color)
            return s.name;
    return "Custom";
}

class SwatchButton : public QAbstractButton
{
public:
    explicit SwatchButton(const Swatch &s) : m_hover(new Hover(this)), m_swatch(s)
    {
        setToolTip(s.name);
        setAccessibleName(s.name);
        setCheckable(true);
        setAutoExclusive(true);
        setFocusPolicy(Qt::TabFocus);
    }
    const Swatch &swatch() const { return m_swatch; }
    QSize sizeHint() const override { return {66, 66}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(4.5, 4.5, -4.5, -4.5);
        if (const qreal on = isChecked() ? 1 : m_hover->value() * .55; on > 0) {
            p.setPen(QPen(QColor(60, 127, 177, int(255 * on)), 1));
            p.setBrush(QColor(170, 215, 250, int(150 * on)));
            p.drawRoundedRect(r.adjusted(-4, -4, 4, 4), 5, 5);
        }
        const QColor c = glassTint({QColor::fromRgb(m_swatch.color), m_swatch.intensity + 12, true});
        QLinearGradient l(r.topLeft(), r.bottomLeft());
        l.setColorAt(0, c.lighter(130)), l.setColorAt(.48, c.lighter(112)), l.setColorAt(.5, c), l.setColorAt(1, c.lighter(122));
        p.setPen(QPen(QColor(40, 60, 90, 170), 1));
        p.setBrush(l);
        p.drawRoundedRect(r, 4, 4);
        p.setPen(QPen(QColor(255, 255, 255, 190), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 3, 3);
    }

private:
    Hover *m_hover;
    Swatch m_swatch;
};

/// The groove of a slider in the colours that it goes through
class ColorSlider : public QSlider
{
public:
    ColorSlider(int max) : QSlider(Qt::Horizontal)
    {
        setRange(0, max);
        setFixedWidth(250);
    }
    QList<QColor> colors;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r(6.5, height() / 2. - 5, width() - 13, 10);
        QLinearGradient l(r.topLeft(), r.topRight());
        for (int i = 0; i < colors.size(); ++i)
            l.setColorAt(double(i) / (colors.size() - 1), colors[i]);
        p.setPen(QColor(0x8a97a8));
        p.setBrush(l);
        p.drawRoundedRect(r, 2, 2);
        const qreal x = r.left() + r.width() * value() / qMax(1, maximum());
        QPainterPath thumb;
        thumb.moveTo(x - 5, r.top() - 4), thumb.lineTo(x + 5, r.top() - 4), thumb.lineTo(x + 5, r.bottom() + 1), thumb.lineTo(x, r.bottom() + 5), thumb.lineTo(x - 5, r.bottom() + 1), thumb.closeSubpath();
        QLinearGradient g(0, r.top() - 4, 0, r.bottom() + 5);
        g.setColorAt(0, Qt::white), g.setColorAt(.5, QColor(0xe8ecf1)), g.setColorAt(1, QColor(0xc6d0dc));
        p.setPen(hasFocus() || underMouse() ? QColor(0x3c7fb1) : QColor(0x707070));
        p.setBrush(g);
        p.drawPath(thumb);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        setValue(qRound((e->position().x() - 6.5) / (width() - 13) * maximum()));
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override { mousePressEvent(e); }
    void mouseReleaseEvent(QMouseEvent *e) override { e->accept(); }
};

class WindowColorPage : public Sheet
{
public:
    explicit WindowColorPage(Panel *panel) : Sheet(panel, "Change the color of your window borders, Start menu, and taskbar"), m_old(glassNow()), m_now(m_old)
    {
        auto *g = new QGridLayout;
        g->setSpacing(5);
        g->setContentsMargins(0, 4, 0, 4);
        int n = 0;
        for (const auto &s : swatches) {
            auto *b = new SwatchButton(s);
            b->setFixedSize(b->sizeHint());
            g->addWidget(b, n / 8, n % 8);
            m_buttons << b;
            ++n;
            QObject::connect(b, &QAbstractButton::clicked, this, [this, b] {
                m_now.color = QColor::fromRgb(b->swatch().color), m_now.intensity = b->swatch().intensity;
                show(true);
            });
        }
        g->setColumnStretch(8, 1);
        add(g);
        m_name = text({}, 1);
        gap(4);
        m_transparent = new QCheckBox("Enable transparency");
        add(m_transparent, 1, Qt::AlignLeft);
        const auto row = [this](QGridLayout *g, const QString &name, QWidget *w) {
            const int r = g->rowCount();
            g->addWidget(label(name, 1, {}, false), r, 0);
            g->addWidget(w, r, 1, Qt::AlignLeft);
            g->setColumnMinimumWidth(0, 116);
            g->setColumnStretch(1, 1);
        };
        auto *i = new QGridLayout;
        m_intensity = new QSlider(Qt::Horizontal);
        m_intensity->setRange(0, 100);
        m_intensity->setFixedWidth(250);
        row(i, "Color intensity:", m_intensity);
        add(i);
        gap(4);
        auto *more = action("Show color mixer", {});
        auto *mixer = new QWidget;
        auto *m = new QGridLayout(mixer);
        m->setContentsMargins(0, 0, 0, 0);
        row(m, "Hue:", m_hue = new ColorSlider(359));
        row(m, "Saturation:", m_sat = new ColorSlider(255));
        row(m, "Brightness:", m_val = new ColorSlider(255));
        for (int h = 0; h <= 360; h += 60)
            m_hue->colors << QColor::fromHsv(h % 360, 230, 235);
        mixer->hide();
        add(mixer);
        QObject::connect(more, &QAbstractButton::clicked, this, [=] {
            mixer->setVisible(mixer->isHidden());
            more->setText(mixer->isHidden() ? "Show color mixer" : "Hide color mixer");
        });
        gap(10);
        link("Advanced appearance settings...", "kcm:kcm_colors");
        stretch();
        auto *f = static_cast<QHBoxLayout *>(foot()->layout());
        f->addStretch(1);
        m_save = new QPushButton("Save changes");
        auto *cancel = new QPushButton("Cancel");
        cancel->setMinimumWidth(80);
        f->addWidget(m_save);
        f->addWidget(cancel);
        QObject::connect(m_save, &QPushButton::clicked, this, [this] {
            m_old = m_now;
            m_panel->step(-1);
        });
        QObject::connect(cancel, &QPushButton::clicked, this, [this] {
            setGlass(m_old), m_now = m_old;
            m_panel->step(-1);
        });
        QObject::connect(m_transparent, &QCheckBox::toggled, this, [this](bool on) { m_now.transparent = on, show(true); });
        QObject::connect(m_intensity, &QSlider::valueChanged, this, [this](int v) { m_now.intensity = v, show(true); });
        for (auto *s : {m_hue, m_sat, m_val})
            QObject::connect(s, &QSlider::valueChanged, this, [this] { m_now.color = QColor::fromHsv(m_hue->value(), m_sat->value(), m_val->value()), show(true); });
        m_later = new QTimer(this);
        m_later->setSingleShot(true);
        m_later->setInterval(30);
        QObject::connect(m_later, &QTimer::timeout, this, [this] { setGlass(m_now); });
        show(false);
    }
    bool leave() override
    {
        // without "Save changes" the old color comes back
        m_later->stop();
        if (!(m_now == m_old))
            setGlass(m_old), m_now = m_old;
        return true;
    }

private:
    void show(bool set)
    {
        const QSignalBlocker a(m_transparent), b(m_intensity), c(m_hue), d(m_sat), e(m_val);
        m_transparent->setChecked(m_now.transparent);
        m_intensity->setValue(m_now.intensity);
        if (m_now.color.hsvHue() >= 0 && !m_hue->isSliderDown())
            m_hue->setValue(m_now.color.hsvHue());
        m_sat->setValue(m_now.color.hsvSaturation());
        m_val->setValue(m_now.color.value());
        m_sat->colors = {QColor::fromHsv(m_hue->value(), 0, m_val->value()), QColor::fromHsv(m_hue->value(), 255, m_val->value())};
        m_val->colors = {Qt::black, QColor::fromHsv(m_hue->value(), m_sat->value(), 255)};
        m_sat->update(), m_val->update();
        const auto name = PersonalizationPage::colorName(m_now.color);
        m_name->setText("Current color: <b>" + name + "</b>");
        for (auto *s : m_buttons) {
            s->setAutoExclusive(false);
            s->setChecked(name == s->swatch().name);
            s->setAutoExclusive(true);
        }
        m_save->setEnabled(!(m_now == m_old));
        if (set)
            m_later->start();
    }
    Glass m_old, m_now;
    QList<SwatchButton *> m_buttons;
    QLabel *m_name;
    QCheckBox *m_transparent;
    QSlider *m_intensity;
    ColorSlider *m_hue, *m_sat, *m_val;
    QPushButton *m_save;
    QTimer *m_later;
};

PageView *windowColorPage(Panel *panel, const QString &) { return new WindowColorPage(panel); }

// ---------------------------------------------------------------- Taskbar and Start Menu

/// Finds a part of the taskbar in the desktop's scripts
static const char findPart[] = "function part(t) { for (const p of panels()) for (const w of p.widgets()) if (w.type == t) { w.currentConfigGroup = ['General']; return w; } return null; }"
                               "function bar() { for (const p of panels()) for (const w of p.widgets()) if (w.type == 'org.lin09.taskbar') return p; return panels()[0]; }";

PageView *taskbarPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Customize the taskbar and the Start menu", "Changes take effect at once.");
    const auto now = QJsonDocument::fromJson(desktopScript(QString(findPart) + R"(
        const b = bar(), t = part('org.lin09.taskbar'), m = part('org.lin09.startmenu'), d = part('org.lin09.showdesktop');
        print(JSON.stringify({height: b.height, hiding: String(b.hiding), location: String(b.location), combine: Number(t ? t.readConfig('combine', 0) : -1),
            power: String(m ? m.readConfig('powerButton', 'shutdown') : ''), large: String(m ? m.readConfig('largeIcons', true) : ''), recent: String(m ? m.readConfig('recentPrograms', true) : ''),
            places: String(m ? m.readConfig('places', 'home,documents,pictures,music,games,computer,controlpanel,devices,defaults,help') : ''), peek: String(d ? d.readConfig('peek', true) : '')})))").toUtf8()).object();
    const auto set = [](const QString &part, const QString &key, const QString &value) { desktopScript(QString(findPart) + QString("const w = part('%1'); if (w) { w.writeConfig('%2', %3); w.reloadConfig(); }").arg(part, key, value)); };
    const auto bar = [](const QString &script) { desktopScript(QString(findPart) + "const b = bar(); " + script); };
    const auto check = [s](QLayout *to, const QString &t, bool on, std::function<void(bool)> f) {
        auto *b = new QCheckBox(t);
        b->setChecked(on);
        QObject::connect(b, &QCheckBox::toggled, s, f);
        to->addWidget(b);
        return b;
    };
    const auto choose = [s](QGridLayout *g, const QString &t, const QStringList &all, int at, std::function<void(int)> f) {
        auto *c = new QComboBox;
        c->addItems(all);
        c->setCurrentIndex(at);
        c->setMinimumWidth(230);
        QObject::connect(c, &QComboBox::activated, s, f);
        const int r = g->rowCount();
        g->addWidget(label(t, 1, {}, false), r, 0);
        g->addWidget(c, r, 1, Qt::AlignLeft);
        g->setColumnStretch(1, 1);
        g->setColumnMinimumWidth(0, 200);
    };
    const auto grid = [] {
        auto *g = new QGridLayout;
        g->setContentsMargins(12, 0, 0, 0);
        return g;
    };
    const auto column = [] {
        auto *v = new QVBoxLayout;
        v->setContentsMargins(12, 0, 0, 0);
        v->setSpacing(5);
        return v;
    };
    s->section("Taskbar appearance");
    auto *v = column();
    check(v, "Auto-hide the taskbar", now["hiding"].toString() != "none", [bar](bool on) { bar(on ? "b.hiding = 'autohide'" : "b.hiding = 'none'"); });
    check(v, "Use small icons", now["height"].toInt() < 36, [bar](bool on) { bar(on ? "b.height = 30" : "b.height = 40"); });
    s->add(v);
    auto *g = grid();
    choose(g, "Taskbar location on screen:", {"Bottom", "Top"}, now["location"].toString() == "top", [bar](int i) { bar(i ? "b.location = 'top'" : "b.location = 'bottom'"); });
    choose(g, "Taskbar buttons:", {"Always combine, hide labels", "Combine when taskbar is full", "Never combine"}, qBound(0, now["combine"].toInt(), 2), [set](int i) { set("org.lin09.taskbar", "combine", QString::number(i)); });
    s->add(g);
    s->section("Notification area");
    s->text("Choose which icons and notifications appear near the clock.");
    auto *line = new QHBoxLayout;
    line->setContentsMargins(12, 0, 0, 0);
    auto *icons = new QPushButton("Customize...");
    auto *messages = new QPushButton("Notifications...");
    line->addWidget(icons);
    line->addWidget(messages);
    line->addStretch(1);
    s->add(line);
    QObject::connect(icons, &QPushButton::clicked, s, [panel] { panel->go("trayicons"); });
    QObject::connect(messages, &QPushButton::clicked, s, [panel] { panel->go("notifications"); });
    s->section("Preview desktop with Aero Peek");
    v = column();
    check(v, "Look through the windows when the pointer is on the Show desktop button at the end of the taskbar", now["peek"].toString() != "false", [set](bool on) { set("org.lin09.showdesktop", "peek", on ? "true" : "false"); });
    s->add(v);
    s->section("Start menu");
    static const QStringList powers{"shutdown", "switch", "logoff", "lock", "restart", "sleep"};
    g = grid();
    choose(g, "Power button action:", {"Shut down", "Switch user", "Log off", "Lock", "Restart", "Sleep"}, qMax(0, powers.indexOf(now["power"].toString())), [set](int i) { set("org.lin09.startmenu", "powerButton", "'" + powers[i] + "'"); });
    s->add(g);
    v = column();
    check(v, "Use large icons", now["large"].toString() != "false", [set](bool on) { set("org.lin09.startmenu", "largeIcons", on ? "true" : "false"); });
    check(v, "Show recently opened programs in the Start menu", now["recent"].toString() != "false", [set](bool on) { set("org.lin09.startmenu", "recentPrograms", on ? "true" : "false"); });
    s->add(v);
    s->text("Links at the right side of the Start menu:");
    auto *links = new QGridLayout;
    links->setContentsMargins(12, 0, 0, 0);
    links->setVerticalSpacing(4);
    const auto shown = now["places"].toString().split(',');
    QList<QCheckBox *> boxes;
    int n = 0;
    for (const auto &[id, name] : {std::pair{"home", "Personal folder"}, {"documents", "Documents"}, {"pictures", "Pictures"}, {"music", "Music"}, {"videos", "Videos"}, {"downloads", "Downloads"}, {"games", "Games"}, {"recent", "Recent Items"}, {"computer", "Computer"}, {"network", "Network"}, {"controlpanel", "Control Panel"}, {"devices", "Devices and Printers"}, {"defaults", "Default Programs"}, {"tools", "Administrative Tools"}, {"help", "Help and Support"}, {"run", "Run command"}}) {
        auto *b = new QCheckBox(name);
        b->setObjectName(id);
        b->setChecked(shown.contains(id));
        links->addWidget(b, n / 3, n % 3);
        ++n;
        boxes << b;
    }
    for (auto *b : boxes)
        QObject::connect(b, &QCheckBox::toggled, s, [boxes, set] {
            QStringList l;
            for (auto *x : boxes)
                if (x->isChecked())
                    l << x->objectName();
            set("org.lin09.startmenu", "places", "'" + l.join(',') + "'");
        });
    s->add(links);
    s->section("More");
    s->link("Set the clock and its format", "datetime");
    s->link("Clear the list of recently opened files", "privacy");
    s->stretch();
    return s;
}
