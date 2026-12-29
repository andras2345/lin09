// SPDX-License-Identifier: GPL-2.0-or-later
#include "window.h"
#include <KApplicationTrader>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KSycoca>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeDatabase>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>
#include <QXmlStreamWriter>
#include <algorithm>

using namespace Lin09;

// ---------------------------------------------------------------- the list

static constexpr int titleHeight = 27, tileHeight = 46, edge = 8;

ProgramList::ProgramList(QWidget *parent) : QAbstractScrollArea(parent)
{
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);
    viewport()->setBackgroundRole(QPalette::Base);
    viewport()->setAutoFillBackground(true);
    setFocusPolicy(Qt::StrongFocus);
    verticalScrollBar()->setSingleStep(tileHeight / 2);
}

void ProgramList::addGroup(const QString &title, const KService::List &programs, bool open)
{
    if (!programs.isEmpty())
        m_groups << Group{title, programs, open};
    lay();
}

void ProgramList::lay()
{
    m_places.clear();
    const int width = viewport()->width(), columns = qMax(1, width / 220), tile = (width - 2 * edge) / columns;
    int y = 4;
    for (int g = 0; g < m_groups.size(); ++g) {
        m_places << Place{{edge, y, width - 2 * edge, titleHeight}, g, {}};
        y += titleHeight;
        if (m_groups[g].open) {
            const auto &l = m_groups[g].programs;
            for (int i = 0; i < l.size(); ++i)
                m_places << Place{{edge + i % columns * tile, y + i / columns * tileHeight, tile - 4, tileHeight - 2}, g, l[i]};
            y += (l.size() + columns - 1) / columns * tileHeight;
        }
        y += 6;
    }
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, qMax(0, y - viewport()->height()));
    viewport()->update();
}

int ProgramList::at(const QPoint &p) const
{
    const auto q = p + QPoint(0, verticalScrollBar()->value());
    for (int i = 0; i < m_places.size(); ++i)
        if (m_places[i].rect.contains(q))
            return i;
    return -1;
}

void ProgramList::show(const QRect &r)
{
    auto *bar = verticalScrollBar();
    if (r.top() < bar->value())
        bar->setValue(r.top() - 4);
    else if (r.bottom() > bar->value() + viewport()->height())
        bar->setValue(r.bottom() - viewport()->height() + 4);
}

void ProgramList::toggle(int group)
{
    m_groups[group].open = !m_groups[group].open;
    lay();
    if (!m_groups[group].open)
        return;
    // as much of it as fits
    for (const auto &p : m_places)
        if (p.group == group && !p.program)
            verticalScrollBar()->setValue(p.rect.top() - 4);
}

void ProgramList::setCurrent(const KService::Ptr &p)
{
    const auto known = [&](const Group &g) { return std::any_of(g.programs.begin(), g.programs.end(), [&](const auto &x) { return x == p || x->storageId() == p->storageId(); }); };
    if (p) {
        const auto g = std::find_if(m_groups.begin(), m_groups.end(), known);
        if (g == m_groups.end()) {
            if (m_groups.isEmpty())
                m_groups << Group{"Other Programs", {}, true};
            m_groups.first().programs.prepend(p);
        } else {
            g->open = true;
        }
    }
    m_current = p;
    lay();
    for (const auto &x : std::as_const(m_places))
        if (p && x.program && x.program->storageId() == p->storageId())
            show(x.rect);
    Q_EMIT currentChanged();
}

void ProgramList::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    p.translate(0, -verticalScrollBar()->value());
    const bool dark = isDark(this);
    const auto dim = dark ? QColor(0xa8a8a8) : QColor(0x6d6d6d);
    for (int i = 0; i < m_places.size(); ++i) {
        const auto &x = m_places[i];
        const auto &r = x.rect;
        if (!x.program) {
            const auto &g = m_groups[x.group];
            const auto color = dark ? blue().lighter(150) : blue();
            p.setPen(i == m_under ? color.lighter(130) : color);
            p.drawText(r.adjusted(4, 0, -24, 0), Qt::AlignVCenter | Qt::AlignLeft, g.title);
            const int from = r.left() + 12 + fontMetrics().horizontalAdvance(g.title), mid = r.center().y() + 1;
            QLinearGradient line(from, 0, r.right() - 22, 0);
            line.setColorAt(0, dark ? QColor(0x5a5a5a) : QColor(0xb8c7dc));
            line.setColorAt(1, dark ? QColor(0x3c3c3c) : QColor(0xe2e8f1));
            p.fillRect(QRect(from, mid, r.right() - 22 - from, 1), line);
            QStyleOption o;
            o.initFrom(this);
            o.rect = QRect(r.right() - 16, r.top() + (r.height() - 12) / 2, 12, 12);
            style()->drawPrimitive(g.open ? QStyle::PE_IndicatorArrowUp : QStyle::PE_IndicatorArrowDown, &o, &p, this);
            continue;
        }
        QStyleOptionViewItem o;
        o.initFrom(this);
        o.rect = r;
        o.viewItemPosition = QStyleOptionViewItem::OnlyOne;
        o.state &= ~(QStyle::State_MouseOver | QStyle::State_HasFocus);
        o.showDecorationSelected = true;
        if (x.program == m_current)
            o.state |= QStyle::State_Selected;
        if (i == m_under)
            o.state |= QStyle::State_MouseOver;
        o.state.setFlag(QStyle::State_Active, hasFocus());
        style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &o, &p, this);
        icon(x.program->icon(), "application-x-executable").paint(&p, QRect(r.left() + 6, r.top() + (r.height() - 32) / 2, 32, 32));
        const QRect t = r.adjusted(46, 0, -4, 0);
        const auto fm = fontMetrics();
        auto more = x.program->storageId().startsWith("org.lin09.") ? QStringLiteral("Lin09") : x.program->genericName();
        if (more.isEmpty() || more == x.program->name())
            more = x.program->comment();
        const int top = r.top() + (r.height() - 2 * fm.height()) / 2;
        p.setPen(palette().text().color());
        p.drawText(QRect(t.left(), top, t.width(), fm.height()), Qt::AlignVCenter, fm.elidedText(x.program->name(), Qt::ElideRight, t.width()));
        p.setPen(dim);
        p.drawText(QRect(t.left(), top + fm.height(), t.width(), fm.height()), Qt::AlignVCenter, fm.elidedText(more, Qt::ElideRight, t.width()));
    }
}

void ProgramList::mousePressEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint());
    if (i < 0 || e->button() != Qt::LeftButton)
        return;
    if (!m_places[i].program)
        return toggle(m_places[i].group);
    m_current = m_places[i].program;
    viewport()->update();
    Q_EMIT currentChanged();
}
void ProgramList::mouseDoubleClickEvent(QMouseEvent *e)
{
    const int i = at(e->position().toPoint());
    if (i >= 0 && m_places[i].program)
        Q_EMIT activated();
    else
        mousePressEvent(e);
}
void ProgramList::mouseMoveEvent(QMouseEvent *e)
{
    if (const int i = at(e->position().toPoint()); i != m_under) {
        m_under = i;
        const auto text = i >= 0 && m_places[i].program ? m_places[i].program->comment() : QString();
        viewport()->setToolTip(text);
        viewport()->update();
    }
}
void ProgramList::leaveEvent(QEvent *e)
{
    m_under = -1;
    viewport()->update();
    QAbstractScrollArea::leaveEvent(e);
}
void ProgramList::focusInEvent(QFocusEvent *e) { viewport()->update(), QAbstractScrollArea::focusInEvent(e); }
void ProgramList::focusOutEvent(QFocusEvent *e) { viewport()->update(), QAbstractScrollArea::focusOutEvent(e); }

void ProgramList::keyPressEvent(QKeyEvent *e)
{
    QList<int> programs;
    int now = -1;
    for (int i = 0; i < m_places.size(); ++i)
        if (m_places[i].program) {
            if (m_places[i].program == m_current)
                now = programs.size();
            programs << i;
        }
    if (programs.isEmpty())
        return QAbstractScrollArea::keyPressEvent(e);
    const auto choose = [&](int n) {
        const auto &x = m_places[programs[qBound(0, n, int(programs.size()) - 1)]];
        m_current = x.program;
        show(x.rect);
        viewport()->update();
        Q_EMIT currentChanged();
    };
    const auto below = [&](int step) { // the nearest one in the row above or below
        if (now < 0)
            return 0;
        const auto from = m_places[programs[now]].rect.center();
        int best = now, distance = INT_MAX;
        for (int n = 0; n < programs.size(); ++n) {
            const auto c = m_places[programs[n]].rect.center();
            const int dy = (c.y() - from.y()) * step;
            if (dy > 8 && dy * 4 + qAbs(c.x() - from.x()) < distance)
                best = n, distance = dy * 4 + qAbs(c.x() - from.x());
        }
        return best;
    };
    switch (e->key()) {
    case Qt::Key_Left: return choose(now - 1);
    case Qt::Key_Right: return choose(now + 1);
    case Qt::Key_Up: return choose(below(-1));
    case Qt::Key_Down: return choose(below(1));
    case Qt::Key_Home: return choose(0);
    case Qt::Key_End: return choose(programs.size() - 1);
    default: break;
    }
    if (const auto t = e->text(); !t.isEmpty() && t[0].isPrint() && !t[0].isSpace() && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        for (int n = 1; n <= programs.size(); ++n) // the next one that begins with this letter
            if (const int k = (now + n + programs.size()) % programs.size(); m_places[programs[k]].program->name().startsWith(t, Qt::CaseInsensitive))
                return choose(k);
        return;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

// ---------------------------------------------------------------- the window

/// Some of the programs that take an address, such as the Control Panel, open no files
static bool takesFiles(const KService::Ptr &p)
{
    if (!p->exec().contains(QRegularExpression("%[fFuU]")) || p->categories().contains("Settings"))
        return false;
    const auto types = p->mimeTypes();
    return types.isEmpty() ? !p->storageId().startsWith("org.lin09.") : std::any_of(types.begin(), types.end(), [](const QString &t) { return !t.startsWith("x-scheme-handler/"); });
}

/// Nobody knows what is in such a file
static bool isUnknown(const QString &type) { return type.isEmpty() || type == "application/octet-stream" || type == "application/x-zerosize"; }

OpenWith::OpenWith(const QList<QUrl> &files, const QString &type, QWidget *parent) : Dialog(parent, "Open with"), m_type(type)
{
    setWindowIcon(icon("lin09-defaults", "org.lin09.defaults"));
    const bool one = files.size() == 1;
    m_suffix = files.isEmpty() ? QString() : QFileInfo(files.first().fileName()).suffix().toLower();
    // an ending that nobody knows: what is found out about the file comes from its content, and other files with that content are none of our business
    m_new = !m_suffix.isEmpty() && QMimeDatabase().mimeTypesForFileName(files.first().fileName()).isEmpty();
    const auto kind = QMimeDatabase().mimeTypeForName(type);
    setInstruction(one ? "Choose the program you want to use to open this file:" : files.isEmpty() ? "Choose the program you want to use to open this kind of file:" : "Choose the program you want to use to open these files:");
    auto *v = body();
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    auto *picture = new QLabel;
    picture->setPixmap(icon(kind.isValid() ? kind.iconName() : QString(), "application-octet-stream").pixmap(QSize(16, 16), devicePixelRatio()));
    row->addWidget(picture);
    auto *what = label("File:&nbsp;&nbsp;<b>" + (one ? files.first().fileName().toHtmlEscaped() : QStringLiteral("%1 files").arg(files.size())) + "</b>");
    what->setObjectName("what");
    row->addWidget(what, 1);
    v->addLayout(row);
    if (m_new) {
        v->addWidget(label("Type a description that you want to use for this kind of file:"));
        v->addWidget(m_about = new QLineEdit);
        m_about->setPlaceholderText("For example, 'Drawing' or 'Address Book'");
    }
    v->addWidget(m_list = new ProgramList, 1);
    KService::List good, others;
    const auto usable = [](const KService::Ptr &p) { return p->isApplication() && !p->noDisplay() && !p->exec().isEmpty() && p->showOnCurrentPlatform(); };
    if (!isUnknown(type)) {
        good = KApplicationTrader::queryByMimeType(type, usable);
        // what the desktop itself opens such files with does not have to be in the Start menu
        if (const auto p = KApplicationTrader::preferredService(type); p && std::none_of(good.begin(), good.end(), [&](const auto &x) { return x->storageId() == p->storageId(); }))
            good.prepend(p);
    }
    const auto all = KApplicationTrader::query([&](const KService::Ptr &p) { return usable(p) && takesFiles(p); });
    for (const auto &p : all)
        if (std::none_of(good.begin(), good.end(), [&](const auto &x) { return x->storageId() == p->storageId(); }))
            others << p;
    std::sort(others.begin(), others.end(), [](const auto &a, const auto &b) { return a->name().localeAwareCompare(b->name()) < 0; });
    m_list->addGroup("Recommended Programs", good, true);
    m_list->addGroup("Other Programs", others, good.isEmpty());

    auto *below = new QHBoxLayout;
    m_always = new QCheckBox("Always use the selected program to open this kind of file");
    m_always->setChecked(true);
    if (isUnknown(type) && !m_new) // nothing tells this kind from others
        m_always->setChecked(false), m_always->setEnabled(false);
    below->addWidget(m_always, 1);
    auto *b = new QPushButton("&Browse...");
    b->setAutoDefault(false);
    connect(b, &QPushButton::clicked, this, &OpenWith::browse);
    below->addWidget(b);
    v->addLayout(below);
    auto *web = new QHBoxLayout;
    web->setSpacing(4);
    web->addWidget(label("If the program you want is not in the list, look for it in", 1, {}, false));
    web->addWidget(new Link("Get Programs", nullptr, [this] {
        run("lin09-getprograms", isUnknown(m_type) ? QStringList() : QStringList{"--type", m_type});
        reject();
    }));
    web->addStretch(1);
    v->addLayout(web);
    m_ok = addButton("OK", true);
    addButton("Cancel");
    m_ok->setEnabled(false);
    connect(m_list, &ProgramList::currentChanged, this, [this] { m_ok->setEnabled(bool(m_list->current())); });
    connect(m_list, &ProgramList::activated, m_ok, &QPushButton::click);
    if (!good.isEmpty())
        m_list->setCurrent(good.first());
    m_list->setFocus();
    setMinimumSize(470, 420);
    resize(500, 470);
}

void OpenWith::browse()
{
    const auto file = QFileDialog::getOpenFileName(this, "Open with", QStandardPaths::writableLocation(QStandardPaths::HomeLocation), "Programs (*.AppImage *.sh *.exe *.desktop);;All files (*)");
    if (file.isEmpty())
        return;
    const QFileInfo f(file);
    if (f.suffix() == "desktop") {
        if (const KService::Ptr p(new KService(file)); p->isValid() && p->isApplication())
            return m_list->setCurrent(p);
    } else if (f.isExecutable() || f.suffix().compare("exe", Qt::CaseInsensitive) == 0) {
        // it gets an entry of its own, which the Start menu does not show
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        auto id = f.completeBaseName().toLower();
        id.replace(QRegularExpression("[^a-z0-9]+"), "-");
        const auto entry = dir + "/lin09-openwith-" + id + ".desktop";
        QDir().mkpath(dir);
        KDesktopFile d(entry);
        auto g = d.desktopGroup();
        const auto quoted = '"' + QString(file).replace('\\', "\\\\").replace('"', "\\\"").replace('$', "\\$").replace('`', "\\`").replace('%', "%%") + '"';
        g.writeEntry("Type", "Application");
        g.writeEntry("Name", f.completeBaseName());
        g.writeEntry("Exec", (f.suffix().compare("exe", Qt::CaseInsensitive) ? QString() : QStringLiteral("lin09-windowsprograms ")) + quoted + " %f");
        g.writeEntry("Icon", f.suffix().compare("exe", Qt::CaseInsensitive) ? "application-x-executable" : "application-x-ms-dos-executable");
        g.writeEntry("NoDisplay", true);
        if (d.sync())
            return m_list->setCurrent(KService::Ptr(new KService(entry)));
    }
    error(this, "Open with", "'" + f.fileName() + "' is not a program", "Choose a program file, or a file of a program such as those in " + QStringLiteral("/usr/share/applications") + ".");
}

/// A new kind of file for all that end like this one; `content` is what is known about it
static QString makeType(const QString &suffix, const QString &about, const QString &content)
{
    const auto name = "application/x-lin09-" + QString(suffix).replace(QRegularExpression("[^a-z0-9]"), "-");
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/mime";
    if (!QDir().mkpath(dir + "/packages"))
        return {};
    QFile f(dir + "/packages/lin09-" + name.section('-', -1) + ".xml");
    if (!f.open(QIODevice::WriteOnly))
        return {};
    QXmlStreamWriter x(&f);
    x.setAutoFormatting(true);
    x.writeStartDocument();
    x.writeStartElement("mime-info");
    x.writeDefaultNamespace("http://www.freedesktop.org/standards/shared-mime-info");
    x.writeStartElement("mime-type");
    x.writeAttribute("type", name);
    x.writeTextElement("comment", about.isEmpty() ? suffix.toUpper() + " File" : about);
    if (!isUnknown(content)) {
        x.writeEmptyElement("sub-class-of");
        x.writeAttribute("type", content);
    }
    x.writeEmptyElement("glob");
    x.writeAttribute("pattern", "*." + suffix);
    x.writeEndDocument();
    f.close();
    return QProcess::execute("update-mime-database", {dir}) ? QString() : name;
}

KService::Ptr OpenWith::finish()
{
    auto p = m_list->current();
    if (!p || !m_always->isChecked())
        return p;
    if (m_new)
        m_type = makeType(m_suffix, m_about->text().trimmed(), m_type);
    if (!m_type.isEmpty()) {
        KSycoca::self()->ensureCacheValid(); // a program or a kind of file may be new
        KApplicationTrader::setPreferredService(m_type, p);
    }
    return p;
}

KService::Ptr OpenWith::choose(const QList<QUrl> &files, const QString &type, QWidget *parent)
{
    if (files.size() == 1 && !isUnknown(type) && !KApplicationTrader::preferredService(type)) {
        Dialog d(parent, "Lin09");
        d.setInstruction("Lin09 can't open this file:");
        const auto kind = QMimeDatabase().mimeTypeForName(type);
        auto *row = new QHBoxLayout;
        row->setSpacing(10);
        auto *picture = new QLabel;
        picture->setPixmap(icon(kind.isValid() ? kind.iconName() : QString(), "application-octet-stream").pixmap(QSize(32, 32), d.devicePixelRatio()));
        row->addWidget(picture);
        row->addWidget(label("File:&nbsp;&nbsp;<b>" + files.first().fileName().toHtmlEscaped() + "</b>"), 1);
        d.body()->addLayout(row);
        d.body()->addSpacing(4);
        d.body()->addWidget(label("To open this file, Lin09 needs to know what program you want to use to open it. Lin09 can look for one in Get Programs, or you can select from a list of programs that are installed on your computer."));
        d.body()->addSpacing(6);
        d.body()->addWidget(label("What do you want to do?"));
        auto *look = new QRadioButton("Look for the correct program in Get Programs"), *list = new QRadioButton("Select a program from a list of installed programs");
        look->setChecked(true);
        d.body()->addWidget(look), d.body()->addWidget(list);
        d.addButton("OK", true);
        d.addButton("Cancel");
        if (d.choose() != 0)
            return {};
        if (look->isChecked()) {
            run("lin09-getprograms", {"--type", type});
            return {};
        }
    }
    OpenWith d(files, type, parent);
    return d.Dialog::choose() == 0 ? d.finish() : KService::Ptr();
}

bool OpenWith::chooseDefault(const QString &type, const QString &name, QWidget *parent)
{
    OpenWith d({}, type, parent);
    const auto kind = QMimeDatabase().mimeTypeForName(type);
    d.findChild<QLabel *>("what")->setText(QString("<b>%1</b>&nbsp;&nbsp;%2").arg(name.toHtmlEscaped(), kind.comment().toHtmlEscaped()));
    d.m_always->setChecked(true);
    d.m_always->hide();
    return d.Dialog::choose() == 0 && d.finish();
}
