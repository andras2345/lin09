// SPDX-License-Identifier: GPL-2.0-or-later
// "Desktop Background": one picture, several pictures one after another, or a color
#include "look.h"
#include "pages.h"
#include <KConfig>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

using namespace Lin09;

namespace
{
struct Tile {
    QString path, name; ///< a picture, or the folder of a wallpaper with pictures for several screens
    QColor color;       ///< instead of a picture
    QImage thumb = {};
};
struct Group {
    QString name;
    QList<Tile> tiles;
};

/// The picture that stands for a wallpaper folder
QString fileOf(const QString &path)
{
    if (!QFileInfo(path).isDir())
        return path;
    for (const auto *f : {"/contents/screenshot.jpg", "/contents/screenshot.png"})
        if (QFile::exists(path + f))
            return path + f;
    const auto l = QDir(path + "/contents/images").entryInfoList(QDir::Files, QDir::Size | QDir::Reversed);
    return l.isEmpty() ? QString() : l.first().filePath();
}

QImage thumb(const QString &path, const QSize &size)
{
    QImageReader r(fileOf(path));
    r.setAutoTransform(true);
    auto s = r.size();
    if (!s.isValid())
        return {};
    if (r.transformation() & QImageIOHandler::TransformationRotate90)
        s.transpose();
    s.scale(size, Qt::KeepAspectRatioByExpanding);
    r.setScaledSize(r.transformation() & QImageIOHandler::TransformationRotate90 ? s.transposed() : s);
    const auto i = r.read();
    return i.copy(QRect(QPoint((i.width() - size.width()) / 2, (i.height() - size.height()) / 2), size));
}

/// Small pictures in groups. One is selected with a click, more with their check boxes.
class Pictures : public QWidget
{
    Q_OBJECT
public:
    Pictures()
    {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        auto s = QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        s.setHeightForWidth(true);
        setSizePolicy(s);
        m_pool.setMaxThreadCount(2);
    }
    ~Pictures() override { m_pool.clear(), m_pool.waitForDone(); }
    void setGroups(const QList<Group> &g)
    {
        m_pool.clear();
        m_round++;
        m_groups = g;
        m_hover = {-1, -1};
        lay(width());
        updateGeometry();
        update();
        const qreal dpr = devicePixelRatio();
        for (int i = 0; i < g.size(); ++i)
            for (int k = 0; k < g[i].tiles.size(); ++k)
                if (!g[i].tiles[k].color.isValid())
                    m_pool.start([this, i, k, path = g[i].tiles[k].path, round = m_round, size = picture * dpr] {
                        const auto t = thumb(path, size);
                        QMetaObject::invokeMethod(this, [=, this] {
                            if (round == m_round)
                                m_groups[i].tiles[k].thumb = t, update(rect(i, k));
                        }, Qt::QueuedConnection);
                    });
    }
    QStringList all() const
    {
        QStringList l;
        for (const auto &g : m_groups)
            for (const auto &t : g.tiles)
                l << key(t);
        return l;
    }
    void select(const QStringList &l) { m_selected = l, update(); }
    QStringList selected() const { return m_selected; }
    static QString key(const Tile &t) { return t.color.isValid() ? t.color.name() : t.path; }
    int heightForWidth(int w) const override { return const_cast<Pictures *>(this)->lay(w); }
    bool hasHeightForWidth() const override { return true; }
    QSize sizeHint() const override { return {400, heightForWidth(qMax(400, width()))}; }

Q_SIGNALS:
    void changed();

protected:
    void resizeEvent(QResizeEvent *) override { lay(width()), updateGeometry(); }
    void paintEvent(QPaintEvent *e) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        Look::dark = isDark(this);
        for (int g = 0; g < m_groups.size(); ++g) {
            const auto &group = m_groups[g];
            const QString title = QString("%1 (%2)").arg(group.name).arg(group.tiles.size());
            const QRect head(4, m_heads.value(g), width() - 8, 20);
            p.setPen(blue());
            p.drawText(head, Qt::AlignVCenter, title);
            p.setPen(Look::c(0xd6e2f0));
            const int x = head.x() + fontMetrics().horizontalAdvance(title) + 8;
            p.drawLine(x, head.center().y(), width() - 6, head.center().y());
            for (int k = 0; k < group.tiles.size(); ++k) {
                const QRect r = rect(g, k);
                if (!e->rect().intersects(r))
                    continue;
                const auto &t = group.tiles[k];
                const bool on = m_selected.contains(key(t)), hot = m_hover == std::pair{g, k};
                if (on || hot) {
                    QLinearGradient f(r.topLeft(), r.bottomLeft());
                    f.setColorAt(0, on ? QColor(0xdc, 0xeb, 0xfc, Look::dark ? 60 : 255) : QColor(0xf4, 0xf9, 0xff, Look::dark ? 30 : 255));
                    f.setColorAt(1, on ? QColor(0xc1, 0xdb, 0xfc, Look::dark ? 70 : 255) : QColor(0xe6, 0xf1, 0xfd, Look::dark ? 40 : 255));
                    p.setBrush(f);
                    p.setPen(on ? Look::c(0x7da2ce) : Look::c(0xb8d6fb));
                    p.drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, -.5), 3, 3);
                }
                const QRect in(r.topLeft() + QPoint(8, 8), picture);
                p.fillRect(in.translated(2, 2), QColor(0, 0, 0, 50));
                if (t.color.isValid())
                    p.fillRect(in, t.color);
                else if (t.thumb.isNull())
                    p.fillRect(in, Look::c(0xe8edf3));
                else
                    p.drawImage(in, t.thumb);
                p.setPen(QColor(0, 0, 0, 70));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(in).adjusted(-.5, -.5, .5, .5));
                if ((on || hot) && !t.color.isValid()) {
                    const QRectF c = box(r);
                    p.setPen(Look::c(0x8e9aa8));
                    p.setBrush(Look::c(0xfdfdfe));
                    p.drawRect(c.adjusted(.5, .5, -.5, -.5));
                    if (on) {
                        p.setPen(QPen(QColor(0x2a, 0x4a, 0x9a), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                        p.drawPolyline(QPolygonF{c.topLeft() + QPointF(3.5, 6.5), c.topLeft() + QPointF(5.8, 9.4), c.topLeft() + QPointF(9.6, 3.6)});
                    }
                }
                if (hasFocus() && m_at == std::pair{g, k} && !on) {
                    p.setPen(QPen(Look::c(0x7da2ce), 1, Qt::DotLine));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(r.adjusted(1, 1, -2, -2));
                }
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const auto h = at(e->pos());
        if (h == m_hover)
            return;
        m_hover = h;
        setToolTip(h.first < 0 ? QString() : m_groups[h.first].tiles[h.second].name);
        update();
    }
    void leaveEvent(QEvent *) override { m_hover = {-1, -1}, update(); }
    void mousePressEvent(QMouseEvent *e) override
    {
        const auto h = at(e->pos());
        if (h.first < 0 || e->button() != Qt::LeftButton)
            return;
        m_at = h;
        const auto &t = m_groups[h.first].tiles[h.second];
        choose(!t.color.isValid() && (box(rect(h.first, h.second)).adjusted(-3, -3, 3, 3).contains(e->position()) || e->modifiers() & Qt::ControlModifier));
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        const int by = e->key() == Qt::Key_Right ? 1 : e->key() == Qt::Key_Left ? -1 : e->key() == Qt::Key_Down ? m_columns : e->key() == Qt::Key_Up ? -m_columns : 0;
        if (e->key() == Qt::Key_Space && m_at.first >= 0)
            return choose(e->modifiers() & Qt::ControlModifier);
        if (!by || m_groups.isEmpty())
            return QWidget::keyPressEvent(e);
        QList<std::pair<int, int>> l;
        for (int g = 0; g < m_groups.size(); ++g)
            for (int k = 0; k < m_groups[g].tiles.size(); ++k)
                l << std::pair{g, k};
        const auto i = l.indexOf(m_at);
        m_at = l.value(i < 0 ? 0 : qBound(0, int(i) + by, int(l.size()) - 1));
        if (!(e->modifiers() & Qt::ControlModifier))
            choose(false);
        for (auto *w = parentWidget(); w; w = w->parentWidget())
            if (auto *a = qobject_cast<QScrollArea *>(w)) {
                const auto c = rect(m_at.first, m_at.second).center();
                a->ensureVisible(c.x(), c.y(), 80, 80);
                break;
            }
        update();
    }

private:
    static constexpr QSize picture{148, 93}, cell{164, 109};
    void choose(bool more)
    {
        const auto k = key(m_groups[m_at.first].tiles[m_at.second]);
        if (!more)
            m_selected = {k};
        else if (!m_selected.removeOne(k))
            m_selected << k;
        update();
        Q_EMIT changed();
    }
    QRectF box(const QRect &r) const { return {r.x() + 4., r.y() + 4., 13, 13}; }
    QRect rect(int g, int k) const { return {QPoint(4 + (k % m_columns) * (cell.width() + 2), m_heads.value(g) + 24 + (k / m_columns) * (cell.height() + 2)), cell}; }
    std::pair<int, int> at(const QPoint &p) const
    {
        for (int g = 0; g < m_groups.size(); ++g)
            for (int k = 0; k < m_groups[g].tiles.size(); ++k)
                if (rect(g, k).contains(p))
                    return {g, k};
        return {-1, -1};
    }
    int lay(int w)
    {
        m_columns = qMax(1, (w - 6) / (cell.width() + 2));
        m_heads.clear();
        int y = 6;
        for (const auto &g : std::as_const(m_groups)) {
            m_heads << y;
            y += 24 + int((g.tiles.size() + m_columns - 1) / m_columns) * (cell.height() + 2) + 10;
        }
        return qMax(60, y);
    }
    QList<Group> m_groups;
    QList<int> m_heads;
    QStringList m_selected;
    std::pair<int, int> m_hover{-1, -1}, m_at{-1, -1};
    int m_columns = 1, m_round = 0;
    QThreadPool m_pool;
};

QString local(QString p)
{
    if (p.startsWith("file://"))
        p = QUrl(p).toLocalFile();
    while (p.size() > 1 && p.endsWith('/'))
        p.chop(1);
    if (const int i = p.indexOf("/contents/images/"); i > 0)
        p.truncate(i);
    return p;
}

/// The picture of a wallpaper that suits a screen best: of the same shape, and not much smaller or larger
QString pictureFor(const QString &path, const QSize &screen)
{
    if (!QFileInfo(path).isDir())
        return path;
    QString best;
    qreal least = 1e9;
    for (const auto &f : QDir(path + "/contents/images").entryInfoList(QDir::Files)) {
        const QSize s = QImageReader(f.filePath()).size();
        if (s.isEmpty())
            continue;
        const qreal shape = std::log(qreal(s.width()) * screen.height() / s.height() / screen.width()), size = std::log(qreal(s.width()) / screen.width());
        if (const qreal k = qAbs(shape) * 20 + (size < 0 ? -size * 4 : size); k < least)
            least = k, best = f.filePath();
    }
    return best;
}
}

Background backgroundNow()
{
    const auto o = QJsonDocument::fromJson(desktopScript("const d = desktops()[0]; d.currentConfigGroup = ['Wallpaper', d.wallpaperPlugin, 'General'];"
                                                         "const r = (k) => d.readConfig(k); print(JSON.stringify({plugin: d.wallpaperPlugin, image: String(r('Image')), color: String(r('Color')),"
                                                         "paths: String(r('SlidePaths')).split(','), every: String(r('SlideInterval')), mode: String(r('SlideshowMode')), fill: String(r('FillMode'))}))").toUtf8())
                       .object();
    Background b;
    const auto plugin = o["plugin"].toString();
    if (plugin == "org.kde.color") {
        const auto c = o["color"].toString().split(',');
        b.color = c.size() > 2 ? QColor(c[0].toInt(), c[1].toInt(), c[2].toInt()) : QColor(o["color"].toString());
    } else if (plugin == "org.kde.slideshow") {
        for (const auto &p : o["paths"].toArray())
            if (!p.toString().isEmpty() && !p.toString().startsWith("preferred:"))
                b.pictures << local(p.toString());
        b.every = o["every"].toString().toInt() ?: 1800;
        b.shuffle = o["mode"].toString().toInt() == 0;
    } else
        b.pictures << (o["image"].toString().isEmpty() ? QStringLiteral("/usr/share/wallpapers/Lin09") : local(o["image"].toString()));
    bool ok = false;
    if (const int f = o["fill"].toString().toInt(&ok); ok)
        b.position = f;
    return b;
}

QImage backgroundPicture(const Background &b, const QSize &screen, qreal scale)
{
    QImage out(screen, QImage::Format_ARGB32_Premultiplied);
    out.fill(b.color.isValid() ? b.color : QColor(Qt::black));
    QImageReader r(b.pictures.isEmpty() ? QString() : pictureFor(b.pictures.first(), screen));
    r.setAutoTransform(true);
    const bool turned = r.transformation() & QImageIOHandler::TransformationRotate90;
    const QSize whole = turned ? r.size().transposed() : r.size();
    if (!whole.isValid())
        return out;
    const bool own = b.position == 3 || b.position == 6; // "Tile" and "Center" keep the size of the picture
    const QSize size = b.position == 0 ? screen : own ? whole * scale : whole.scaled(screen, b.position == 1 ? Qt::KeepAspectRatio : Qt::KeepAspectRatioByExpanding);
    r.setScaledSize(turned ? size.transposed() : size);
    const QImage i = r.read();
    QPainter p(&out);
    if (b.position == 3)
        p.fillRect(out.rect(), QBrush(i));
    else
        p.drawImage((screen.width() - i.width()) / 2, (screen.height() - i.height()) / 2, i);
    return out;
}

namespace
{

void setBackground(const Background &b)
{
    QJsonObject o{{"FillMode", b.position}};
    QString plugin = "org.kde.image";
    if (b.color.isValid()) {
        plugin = "org.kde.color";
        o = {{"Color", QString("%1,%2,%3").arg(b.color.red()).arg(b.color.green()).arg(b.color.blue())}};
    } else if (b.pictures.size() == 1) {
        const auto p = b.pictures.first();
        o["Image"] = QUrl::fromLocalFile(QFileInfo(p).isDir() ? p + "/" : p).toString();
    } else if (b.pictures.size() > 1) {
        plugin = "org.kde.slideshow";
        o["SlidePaths"] = QJsonArray::fromStringList(b.pictures);
        o["UncheckedSlides"] = QJsonArray();
        o["SlideInterval"] = b.every;
        o["SlideshowMode"] = b.shuffle ? 0 : 1; // in the order of their names
    } else
        return;
    desktopScript(QString("const v = %1; for (const d of desktops()) { d.wallpaperPlugin = '%2'; d.currentConfigGroup = ['Wallpaper', '%2', 'General']; for (const k in v) d.writeConfig(k, v[k]); d.reloadConfig(); }")
                      .arg(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)), plugin));
}

/// The small picture of a position: a screen with a picture on it
QIcon positionIcon(int mode)
{
    QPixmap m(QSize(36, 26) * 2);
    m.setDevicePixelRatio(2);
    m.fill(Qt::transparent);
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF screen(1, 1, 34, 24);
    p.fillRect(screen, QColor(0x2f, 0x3d, 0x52));
    p.setClipRect(screen);
    const auto draw = [&p](const QRectF &r) {
        QLinearGradient sky(r.topLeft(), r.bottomLeft());
        sky.setColorAt(0, QColor(0x6d, 0xb6, 0xf2));
        sky.setColorAt(1, QColor(0xcf, 0xe9, 0xfb));
        p.fillRect(r, sky);
        QPainterPath hill(QPointF(r.left(), r.bottom()));
        hill.quadTo(r.left() + r.width() * .3, r.top() + r.height() * .35, r.left() + r.width() * .62, r.bottom() - r.height() * .18);
        hill.quadTo(r.left() + r.width() * .8, r.top() + r.height() * .5, r.right(), r.bottom() - r.height() * .25);
        hill.lineTo(r.bottomRight());
        p.fillPath(hill, QColor(0x5d, 0xa8, 0x4a));
    };
    switch (mode) {
    case 0: draw(screen); break;
    case 1: draw({7, 1, 22, 24}); break;
    case 3:
        for (int x = 0; x < 3; ++x)
            for (int y = 0; y < 2; ++y)
                draw(QRectF(1 + x * 11.4, 1 + y * 12, 11, 11.6));
        break;
    case 6: draw({10, 7, 16, 12}); break;
    default: draw({-3, -5, 42, 34});
    }
    p.setClipping(false);
    p.setPen(QPen(QColor(0x55, 0x60, 0x6e), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(screen);
    return m;
}

class BackgroundPage : public PageView
{
public:
    explicit BackgroundPage(Panel *panel) : PageView(panel), m_was(backgroundNow()), m_now(m_was)
    {
        pane = false;
        auto *all = new QVBoxLayout(this);
        all->setContentsMargins(0, 0, 0, 0);
        all->setSpacing(0);
        auto *top = new QVBoxLayout;
        top->setContentsMargins(22, 16, 22, 8);
        top->setSpacing(6);
        top->addWidget(label("Choose your desktop background", 1.32, blue(), false));
        top->addWidget(label("Click a picture to make it your desktop background, or select more than one picture to create a slide show."));
        top->addSpacing(6);
        auto *row = new QHBoxLayout;
        row->addWidget(label("Picture location:", 1, {}, false));
        m_where = new QComboBox;
        m_where->setMinimumWidth(230);
        row->addWidget(m_where);
        auto *browse = new QPushButton("Browse...");
        row->addWidget(browse);
        row->addStretch(1);
        m_all = new QPushButton("Select all"), m_none = new QPushButton("Clear all"), m_more = new QPushButton("More colors...");
        row->addWidget(m_all), row->addWidget(m_none), row->addWidget(m_more);
        top->addLayout(row);
        all->addLayout(top);
        auto *area = new QScrollArea;
        area->setWidgetResizable(true);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *hold = new QWidget;
        auto *v = new QVBoxLayout(hold);
        v->setContentsMargins(4, 0, 4, 0);
        v->addWidget(m_pictures = new Pictures);
        v->addStretch(1);
        area->setWidget(hold);
        area->viewport()->setBackgroundRole(QPalette::Base);
        hold->setAutoFillBackground(false);
        auto *frame = new QHBoxLayout;
        frame->setContentsMargins(22, 0, 22, 10);
        frame->addWidget(area);
        all->addLayout(frame, 1);

        auto *options = new QHBoxLayout;
        options->setContentsMargins(22, 0, 22, 12);
        options->setSpacing(8);
        auto *left = new QVBoxLayout, *right = new QVBoxLayout;
        left->addWidget(m_positionText = label("Picture position:", 1, {}, false));
        m_position = new QComboBox;
        m_position->setIconSize({36, 26});
        for (const auto &[mode, name] : {std::pair{2, "Fill"}, {1, "Fit"}, {0, "Stretch"}, {3, "Tile"}, {6, "Center"}})
            m_position->addItem(positionIcon(mode), name, mode);
        m_position->setCurrentIndex(qMax(0, m_position->findData(m_now.position)));
        left->addWidget(m_position);
        right->addWidget(m_everyText = label("Change picture every:", 1, {}, false));
        auto *line = new QHBoxLayout;
        m_every = new QComboBox;
        for (const auto &[seconds, name] : {std::pair{10, "10 seconds"}, {30, "30 seconds"}, {60, "1 minute"}, {180, "3 minutes"}, {300, "5 minutes"}, {600, "10 minutes"}, {900, "15 minutes"}, {1200, "20 minutes"}, {1800, "30 minutes"},
                                            {3600, "1 hour"}, {7200, "2 hours"}, {10800, "3 hours"}, {14400, "4 hours"}, {21600, "6 hours"}, {43200, "12 hours"}, {86400, "1 day"}})
            m_every->addItem(name, seconds);
        if (m_every->findData(m_now.every) < 0)
            m_every->addItem(QString("%1 minutes").arg(m_now.every / 60), m_now.every);
        m_every->setCurrentIndex(m_every->findData(m_now.every));
        m_shuffle = new QCheckBox("Shuffle");
        m_shuffle->setChecked(m_now.shuffle);
        line->addWidget(m_every), line->addSpacing(8), line->addWidget(m_shuffle);
        right->addLayout(line);
        options->addLayout(left), options->addSpacing(24), options->addLayout(right), options->addStretch(1);
        all->addLayout(options);

        auto *foot = new QWidget;
        foot->setAutoFillBackground(true);
        auto *h = new QHBoxLayout(foot);
        h->setContentsMargins(14, 9, 14, 9);
        h->addStretch(1);
        m_save = new QPushButton("Save changes");
        auto *cancel = new QPushButton("Cancel");
        h->addWidget(m_save), h->addWidget(cancel);
        all->addWidget(foot);

        // the pictures of the desktop now decide which location is shown first
        m_where->addItem("Lin09 Desktop Backgrounds", "lin09");
        m_where->addItem("Pictures Library", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        for (const auto &f : App::config().readEntry("PictureFolders", QStringList()))
            if (QFileInfo(f).isDir())
                m_where->addItem(QFileInfo(f).fileName(), f);
        m_where->addItem("Solid Colors", "colors");
        const auto first = m_now.pictures.value(0);
        int at = m_now.color.isValid() ? m_where->findData("colors") : 0;
        if (!first.isEmpty() && !first.startsWith("/usr/share/wallpapers")) {
            at = -1;
            for (int i = 0; i < m_where->count(); ++i)
                if (const auto d = m_where->itemData(i).toString(); d.startsWith('/') && first.startsWith(d + "/"))
                    at = i;
            if (at < 0)
                m_where->insertItem(at = 2, QFileInfo(first).dir().dirName(), QFileInfo(first).path());
        }
        m_where->setCurrentIndex(at);
        m_pictures->select(m_now.color.isValid() ? QStringList{m_now.color.name()} : m_now.pictures);
        fill();

        m_later = new QTimer(this);
        m_later->setSingleShot(true);
        m_later->setInterval(150);
        connect(m_later, &QTimer::timeout, this, [this] { setBackground(m_now); });
        connect(m_where, &QComboBox::activated, this, [this] { fill(); });
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto f = QFileDialog::getExistingDirectory(this, "Browse For Folder", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
            if (f.isEmpty())
                return;
            if (m_where->findData(f) < 0) {
                m_where->insertItem(2, QFileInfo(f).fileName(), f);
                auto c = App::config();
                auto l = c.readEntry("PictureFolders", QStringList());
                l.prepend(f);
                c.writeEntry("PictureFolders", l.mid(0, 8));
                c.config()->syncNow();
            }
            m_where->setCurrentIndex(m_where->findData(f));
            fill();
        });
        connect(m_pictures, &Pictures::changed, this, [this] { take(); });
        connect(m_all, &QPushButton::clicked, this, [this] { m_pictures->select(m_pictures->all()), take(); });
        connect(m_none, &QPushButton::clicked, this, [this] { m_pictures->select({}), take(); });
        connect(m_more, &QPushButton::clicked, this, [this] {
            const auto c = QColorDialog::getColor(m_now.color.isValid() ? m_now.color : QColor(0x1d5a8e), this, "Color");
            if (!c.isValid())
                return;
            auto a = App::config();
            a.writeEntry("Color", c.name());
            a.config()->syncNow();
            fill();
            m_pictures->select({c.name()}), take();
        });
        connect(m_position, &QComboBox::activated, this, [this] { m_now.position = m_position->currentData().toInt(), take(); });
        connect(m_every, &QComboBox::activated, this, [this] { m_now.every = m_every->currentData().toInt(), take(); });
        connect(m_shuffle, &QCheckBox::clicked, this, [this](bool on) { m_now.shuffle = on, take(); });
        connect(m_save, &QPushButton::clicked, this, [this] {
            if (m_later->isActive())
                m_later->stop(), setBackground(m_now);
            m_changed = false;
            m_panel->go("personalization");
        });
        connect(cancel, &QPushButton::clicked, this, [this] { m_panel->go("personalization"); });
        enable();
    }
    /// What was only tried is taken back
    bool leave() override
    {
        if (m_changed) {
            m_later->stop();
            m_changed = false;
            setBackground(m_was);
        }
        return true;
    }

private:
    void take()
    {
        const auto l = m_pictures->selected();
        m_now.color = colors() && !l.isEmpty() ? QColor(l.first()) : QColor();
        m_now.pictures = colors() ? QStringList() : l;
        m_changed = true;
        enable();
        if (!l.isEmpty())
            m_later->start();
    }
    bool colors() const { return m_where->currentData() == "colors"; }
    void enable()
    {
        const bool many = m_now.pictures.size() > 1;
        for (QWidget *w : {static_cast<QWidget *>(m_every), static_cast<QWidget *>(m_shuffle), static_cast<QWidget *>(m_everyText)})
            w->setEnabled(many), w->setVisible(!colors());
        for (QWidget *w : {static_cast<QWidget *>(m_position), static_cast<QWidget *>(m_positionText), static_cast<QWidget *>(m_all), static_cast<QWidget *>(m_none)})
            w->setVisible(!colors());
        m_more->setVisible(colors());
        m_none->setEnabled(!m_pictures->selected().isEmpty());
        m_save->setEnabled(!m_pictures->selected().isEmpty());
    }
    void fill()
    {
        QList<Group> g;
        const auto where = m_where->currentData().toString();
        if (where == "lin09") {
            Group own{"Lin09", {}}, more{"More pictures", {}};
            QSet<QString> seen;
            for (const auto &dir : QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "wallpapers", QStandardPaths::LocateDirectory))
                for (const auto &f : QDir(dir).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name)) {
                    // links and the pictures of the desktop's makers are not for choosing
                    if (f.isSymLink() || seen.contains(f.fileName()) || QStringList{"Default", "Fedora", "Next"}.contains(f.fileName()) || (f.isDir() && fileOf(f.filePath()).isEmpty()))
                        continue;
                    seen << f.fileName();
                    QFile about(f.filePath() + "/metadata.json");
                    const auto name = about.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(about.readAll())["KPlugin"]["Name"].toString() : f.completeBaseName();
                    (f.fileName().startsWith("Lin09") ? own : more).tiles << Tile{f.filePath(), name, {}};
                }
            g << own;
            if (!more.tiles.isEmpty())
                g << more;
        } else if (where == "colors") {
            Group c{"Solid Colors", {}};
            QStringList l{"#000000", "#1d1d1d", "#4b4b4b", "#7a7a7a", "#ffffff", "#14375e", "#1d5a8e", "#2f7fc1", "#5aa7e0", "#a5d1f0", "#0f4c4a", "#16807a", "#3aa79b", "#2d5d2a", "#4f8a3b", "#8bbf5a",
                          "#6a1f2b", "#a83244", "#c9561f", "#e08a2e", "#f1c04b", "#4a2a63", "#7a4a9c", "#b06fb8", "#d98fb0", "#5b3d24", "#8d6a45", "#c5a880"};
            if (const auto own = App::config().readEntry("Color", QString()); !own.isEmpty() && !l.contains(own))
                l << own;
            if (m_now.color.isValid() && !l.contains(m_now.color.name()))
                l << m_now.color.name();
            for (const auto &x : std::as_const(l))
                c.tiles << Tile{{}, x, QColor(x)};
            g << c;
        } else {
            QStringList kinds;
            for (const auto &f : QImageReader::supportedImageFormats())
                kinds << "*." + QString::fromLatin1(f);
            QMap<QString, Group> found;
            int n = 0;
            QDirIterator i(where, kinds, QDir::Files, QDirIterator::Subdirectories);
            while (i.hasNext() && n++ < 600) { // a library with many thousand pictures would take minutes
                const auto f = i.nextFileInfo();
                auto &x = found[f.path()];
                x.name = f.dir().dirName();
                x.tiles << Tile{f.filePath(), f.completeBaseName(), {}};
            }
            for (auto &x : found) {
                std::sort(x.tiles.begin(), x.tiles.end(), [](const Tile &a, const Tile &b) { return a.name.localeAwareCompare(b.name) < 0; });
                g << x;
            }
            if (g.isEmpty())
                g << Group{m_where->currentText(), {}};
        }
        m_pictures->setGroups(g);
        enable();
    }

    Background m_was, m_now;
    bool m_changed = false;
    QComboBox *m_where, *m_position, *m_every;
    QCheckBox *m_shuffle;
    QLabel *m_positionText, *m_everyText;
    QPushButton *m_all, *m_none, *m_more, *m_save;
    Pictures *m_pictures;
    QTimer *m_later;
};
}

PageView *backgroundPage(Panel *panel, const QString &) { return new BackgroundPage(panel); }

#include "pages_background.moc"
