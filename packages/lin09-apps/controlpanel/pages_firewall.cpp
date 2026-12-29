// SPDX-License-Identifier: GPL-2.0-or-later
// The firewall: whether it is on in private and in public networks, and what other computers may reach
#include "dialogs.h"
#include "firewall.h"
#include "look.h"
#include "pages.h"
#include "system.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeWidget>
#include <QXmlStreamReader>

using namespace Lin09;
using namespace Lin09::Firewall;

namespace
{
// ---- on, off, or closed for everything

enum class State { On, Closed, Off };

// The first rules of a zone decide. Without them only what is on the list comes in. IPv6 needs its own messages.
const QStringList closing{R"(rule priority="-32768" protocol value="ipv6-icmp" accept)", R"(rule priority="-32768" service name="dhcpv6-client" accept)", R"(rule priority="-32767" drop)"};
const QStringList opening{R"(rule priority="-32767" accept)"};

State state(Place place)
{
    if (!fw.there())
        return State::Off;
    const auto has = [&](const QString &rule) { return fw.ask(zoneFace, "queryRichRule", {zones[place][0], rule}).toBool(); };
    return has(opening[0]) ? State::Off : has(closing.last()) ? State::Closed : State::On;
}

QString setState(Place place, State to)
{
    for (const auto &zone : zones[place])
        for (const auto &[rules, wanted] : {std::pair(closing, to == State::Closed), std::pair(opening, to == State::Off)})
            for (const auto &rule : rules)
                if (const auto e = change(zone, "RichRule", {rule}, wanted); !e.isEmpty())
                    return e;
    return {};
}

// ---- what can be let through

struct Service {
    QString key, name, text;
    QStringList ports; ///< "TCP 445"
};

/// The names that people know. The first ones are always on the list.
const QList<std::pair<QString, QString>> known{
    {"dhcpv6-client", "Core Networking"}, {"mdns", "Network Discovery"}, {"samba", "File and Printer Sharing"}, {"samba-client", "Shared Folders of Other Computers"}, {"ipp", "Shared Printers"},
    {"rdp", "Remote Desktop"}, {"ssh", "Remote Command Prompt (SSH)"}, {"http", "Web Server"}, {"https", "Secure Web Server"}, {"steam-streaming", "Steam Remote Play"}, {"spotify-sync", "Spotify"},
    {"kdeconnect", "KDE Connect"}, {"vnc-server", "Remote Desktop (VNC)"}, {"ftp", "File Server (FTP)"}, {"nfs", "File Sharing for Linux (NFS)"}, {"syncthing", "Syncthing"},
};
const int always = 9;

QString shownPort(const QString &key) { return key.section('/', 1).toUpper() + ' ' + key.section('/', 0, 0); }

Service read(const QString &key)
{
    Service s{key, {}, {}, {}};
    if (key.contains('/')) {
        s.name = "Port " + key.section('/', 0, 0) + " (" + key.section('/', 1).toUpper() + ')';
        s.text = "A port that was opened by its number.", s.ports = {shownPort(key)};
        return s;
    }
    QFile file("/usr/lib/firewalld/services/" + key + ".xml");
    if (file.open(QFile::ReadOnly)) {
        QXmlStreamReader xml(&file);
        while (xml.readNext() != QXmlStreamReader::EndDocument && !xml.hasError()) {
            if (!xml.isStartElement())
                continue;
            if (xml.name() == u"short")
                s.name = xml.readElementText().trimmed();
            else if (xml.name() == u"description")
                s.text = xml.readElementText().simplified();
            else if (xml.name() == u"port")
                s.ports << xml.attributes().value("protocol").toString().toUpper() + ' ' + xml.attributes().value("port").toString();
        }
    }
    for (const auto &[k, name] : known)
        if (k == key)
            s.name = name;
    if (s.name.isEmpty())
        s.name = key;
    s.ports.removeIf([](const QString &p) { return p.endsWith(' '); });
    return s;
}

QPushButton *shieldButton(const QString &text)
{
    auto *b = new QPushButton(icon("lin09-shield", "security-high"), text);
    b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return b;
}

void report(QWidget *w, const QString &e)
{
    if (e != cancelled && !e.contains("NotAuthorized") && !e.contains("Not Authorized")) // the user has closed the question for the password
        error(w, "Firewall", "This could not be changed", e.section(": ", 1).isEmpty() ? e : e.section(": ", 1));
}

/// Asks for the password once. After that everything on the page works for some minutes.
void unlock(QWidget *w, std::function<void()> then)
{
    authorize(w, changeServices, [then](bool yes) {
        if (yes)
            then();
    });
}

/// Starts the firewall if it isn't running, and gets the permission to change it
void start(QWidget *w, std::function<void(const QString &error)> then)
{
    if (fw.there())
        return authorize(w, changeServices, [then](bool yes) { then(yes ? QString() : cancelled); });
    Units::set(w, unit, true, [=](const QString &e) {
        if (!e.isEmpty())
            return then(e);
        // systemd answers at once, but the firewall needs some seconds before it can be talked to
        auto *wait = new QTimer(w);
        QObject::connect(wait, &QTimer::timeout, w, [=, tries = 0]() mutable {
            if (!fw.there() && ++tries < 200)
                return;
            wait->stop();
            wait->deleteLater();
            fw.later(w, face, "authorizeAll", {}, [then](const QDBusMessage &r) { then(r.type() == QDBusMessage::ErrorMessage ? r.errorMessage() : QString()); });
        });
        wait->start(300);
    });
}

/// Buttons at the bottom of a page
QPushButton *footButton(Sheet *s, const QString &text, std::function<void()> f)
{
    auto *foot = static_cast<QHBoxLayout *>(s->foot()->layout());
    if (!foot->count())
        foot->addStretch(1);
    auto *b = new QPushButton(text);
    b->setMinimumWidth(84);
    foot->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, s, f);
    return b;
}

// ---- the first page

/// "Home or work (private) networks": a bar in the color of the state, and the facts below it
class NetworkBox : public QWidget
{
public:
    NetworkBox(const QString &title, State state, const QStringList &networks, const QList<std::pair<QString, QString>> &facts, const QString &text, bool open)
        : m_title(title), m_state(state), m_connected(!networks.isEmpty()), m_body(new QWidget(this)), m_hover(new Hover(this))
    {
        auto *v = new QVBoxLayout(this);
        v->setContentsMargins(0, high, 0, 0);
        v->addWidget(m_body);
        auto *g = new QGridLayout(m_body);
        g->setContentsMargins(14, 12, 14, 14);
        g->setHorizontalSpacing(20);
        g->setVerticalSpacing(9);
        g->setColumnMinimumWidth(0, 190);
        g->setColumnStretch(1, 1);
        g->addWidget(label(text), 0, 0, 1, 2);
        int row = 1;
        for (const auto &[name, value] : facts) {
            g->addWidget(label(name, 1, {}, false), row, 0, Qt::AlignTop);
            g->addWidget(label(value), row++, 1);
        }
        m_body->setVisible(open);
        setFocusPolicy(Qt::TabFocus);
        setAccessibleName(title);
    }
    void toggle()
    {
        m_body->setVisible(!m_body->isVisible());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = isDark(this);
        p.setPen(dark ? QColor(0x56606e) : QColor(0xb9c9dc));
        if (m_body->isVisible())
            p.drawRect(QRectF(.5, high - .5, width() - 1, height() - high));
        const QRectF bar(.5, .5, width() - 1, high - 1);
        QLinearGradient g(0, 0, 0, high);
        g.setColorAt(0, dark ? QColor(0x3a4554) : QColor(0xffffff)), g.setColorAt(1, dark ? QColor(0x2c3644) : m_hover->value() > .5 ? QColor(0xd9ebfa) : QColor(0xe8f0f8));
        p.setBrush(g);
        p.drawRect(bar);
        const QColor c = m_state == State::On ? QColor(0x3f9e3a) : m_state == State::Off ? QColor(0xc0392b) : QColor(0xe0a526);
        QLinearGradient block(0, 0, 0, high);
        block.setColorAt(0, c.lighter(125)), block.setColorAt(.5, c), block.setColorAt(1, c.lighter(110));
        p.fillRect(QRectF(1, 1, 24, high - 2), block);
        icon(m_state == State::On ? "security-high" : m_state == State::Off ? "security-low" : "security-medium").paint(&p, QRect(33, (high - 22) / 2, 22, 22));
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 1.12);
        p.setFont(f);
        p.setPen(blue());
        p.drawText(QRect(64, 0, width() - 64, high), Qt::AlignVCenter, m_title);
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRect(0, 0, width() - 38, high), Qt::AlignVCenter | Qt::AlignRight, m_connected ? "Connected" : "Not Connected");
        paintFold(&p, {width() - 19., high / 2.}, m_body->isVisible(), dark);
        if (hasFocus() && testAttribute(Qt::WA_KeyboardFocusChange)) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(palette().color(QPalette::Text), 1, Qt::DotLine));
            p.drawRect(bar.adjusted(3, 3, -3, -3));
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && e->position().y() < high)
            toggle();
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Space || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            return toggle();
        QWidget::keyPressEvent(e);
    }

private:
    static constexpr int high = 36;
    QString m_title;
    State m_state;
    bool m_connected;
    QWidget *m_body;
    Hover *m_hover;
};

// ---- the list of what is let through

/// Check boxes that are gray as long as nothing may be changed. In the second and the third column they are in the middle.
class Boxes : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    QRect box(const QStyleOptionViewItem &o) const
    {
        const auto *style = o.widget ? o.widget->style() : QApplication::style();
        const QSize s(style->pixelMetric(QStyle::PM_IndicatorWidth), style->pixelMetric(QStyle::PM_IndicatorHeight));
        return QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, s, o.rect);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &i) const override
    {
        QStyleOptionViewItem o = option;
        initStyleOption(&o, i);
        const auto *style = o.widget ? o.widget->style() : QApplication::style();
        QStyleOptionButton b;
        if (i.column()) {
            o.features &= ~QStyleOptionViewItem::HasCheckIndicator;
            o.text.clear();
            b.rect = box(option);
        } else {
            b.rect = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &o, o.widget);
        }
        style->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
        b.palette = o.palette;
        b.state = (i.flags() & Qt::ItemIsUserCheckable ? QStyle::State_Enabled : QStyle::State_None) | (i.data(Qt::CheckStateRole).toInt() == Qt::Checked ? QStyle::State_On : QStyle::State_Off);
        style->drawPrimitive(QStyle::PE_IndicatorCheckBox, &b, p, o.widget);
    }
    bool editorEvent(QEvent *e, QAbstractItemModel *m, const QStyleOptionViewItem &o, const QModelIndex &i) override
    {
        if (!i.column())
            return QStyledItemDelegate::editorEvent(e, m, o, i);
        if (!(i.flags() & Qt::ItemIsUserCheckable) || (e->type() != QEvent::MouseButtonRelease && e->type() != QEvent::MouseButtonDblClick))
            return false;
        const auto *me = static_cast<QMouseEvent *>(e);
        if (me->button() != Qt::LeftButton || !box(o).adjusted(-4, -4, 4, 4).contains(me->position().toPoint()))
            return false;
        return m->setData(i, i.data(Qt::CheckStateRole).toInt() == Qt::Checked ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
    }
};

class Programs : public QTreeWidget
{
public:
    Programs()
    {
        setHeaderLabels({"Name", "Home/Work (Private)", "Public"});
        setRootIsDecorated(false);
        setIndentation(0);
        setUniformRowHeights(true);
        setAllColumnsShowFocus(true);
        setMinimumHeight(250);
        header()->setStretchLastSection(false);
        header()->setSectionsClickable(false);
        header()->setSectionResizeMode(0, QHeaderView::Stretch);
        for (int c : {1, 2}) {
            header()->setSectionResizeMode(c, QHeaderView::Fixed);
            header()->resizeSection(c, c == 1 ? 150 : 80);
            headerItem()->setTextAlignment(c, Qt::AlignCenter);
        }
        setItemDelegate(new Boxes(this));
        connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *i, int column) {
            const QSignalBlocker b(this);
            if (column == 0) { // the box in front of the name is for the network that is in use now
                const bool on = i->checkState(0) == Qt::Checked;
                if (!on)
                    i->setCheckState(1, Qt::Unchecked), i->setCheckState(2, Qt::Unchecked);
                else
                    i->setCheckState(m_usual, Qt::Checked);
            }
            i->setCheckState(0, i->checkState(1) == Qt::Checked || i->checkState(2) == Qt::Checked ? Qt::Checked : Qt::Unchecked);
            viewport()->update();
        });
    }
    QTreeWidgetItem *addRow(const Service &s, bool inPrivate, bool inPublic)
    {
        const QSignalBlocker b(this);
        auto *i = new QTreeWidgetItem(this, {s.name});
        i->setData(0, Qt::UserRole, s.key);
        i->setData(1, Qt::UserRole, inPrivate), i->setData(2, Qt::UserRole, inPublic);
        i->setCheckState(1, inPrivate ? Qt::Checked : Qt::Unchecked), i->setCheckState(2, inPublic ? Qt::Checked : Qt::Unchecked);
        i->setCheckState(0, inPrivate || inPublic ? Qt::Checked : Qt::Unchecked);
        i->setToolTip(0, s.text);
        lock(i);
        return i;
    }
    void unlock()
    {
        m_open = true;
        const QSignalBlocker b(this);
        for (int n = 0; n < topLevelItemCount(); ++n)
            lock(topLevelItem(n));
        viewport()->update();
    }
    bool isOpen() const { return m_open; }
    QTreeWidgetItem *find(const QString &key) const
    {
        for (int n = 0; n < topLevelItemCount(); ++n)
            if (topLevelItem(n)->data(0, Qt::UserRole) == key)
                return topLevelItem(n);
        return nullptr;
    }
    void setUsual(int column) { m_usual = column; }
    int usual() const { return m_usual; }

private:
    void lock(QTreeWidgetItem *i) { i->setFlags(m_open ? i->flags() | Qt::ItemIsUserCheckable : i->flags() & ~Qt::ItemIsUserCheckable); }
    bool m_open = false;
    int m_usual = 1;
};

/// "Add a Program": everything that firewalld knows, or a port by its number. Gives the key, or nothing.
QString chooseProgram(QWidget *parent, const Programs *list)
{
    Dialog d(parent, "Add a Program");
    d.setInstruction("Which program may other computers reach?", icon("org.lin09.programs"));
    d.body()->addWidget(label("Select the program or service, or enter the number of the port that it uses."));
    auto *search = new SearchBox("Search programs and services");
    d.body()->addWidget(search);
    auto *all = new QListWidget;
    all->setMinimumSize(440, 240);
    all->setSortingEnabled(true);
    for (const auto &f : QDir("/usr/lib/firewalld/services").entryInfoList({"*.xml"}, QDir::Files)) {
        const auto key = f.completeBaseName();
        if (list->find(key))
            continue;
        const auto s = read(key);
        auto *i = new QListWidgetItem(s.name, all);
        i->setData(Qt::UserRole, key);
        i->setData(Qt::UserRole + 1, s.name + ' ' + key + ' ' + s.text);
        i->setToolTip(s.text.isEmpty() ? s.ports.join(", ") : s.text);
    }
    d.body()->addWidget(all);
    QObject::connect(search, &QLineEdit::textChanged, all, [all](const QString &words) {
        for (int n = 0; n < all->count(); ++n)
            all->item(n)->setHidden(!all->item(n)->data(Qt::UserRole + 1).toString().contains(words.trimmed(), Qt::CaseInsensitive));
    });
    auto *row = new QHBoxLayout;
    auto *byNumber = new QCheckBox("&Port:");
    auto *from = new QSpinBox, *to = new QSpinBox;
    auto *kind = new QComboBox;
    kind->addItems({"TCP", "UDP"});
    for (auto *box : {from, to})
        box->setRange(1, 65535), box->setValue(8080);
    row->addWidget(byNumber), row->addWidget(from), row->addWidget(label("to", 1, {}, false)), row->addWidget(to), row->addWidget(kind), row->addStretch(1);
    d.body()->addLayout(row);
    QObject::connect(from, &QSpinBox::valueChanged, to, [to, last = 8080](int now) mutable {
        if (to->value() == last || to->value() < now)
            to->setValue(now);
        last = now;
    });
    auto *add = d.addButton("Add", true);
    d.addButton("Cancel");
    const auto check = [=] {
        const bool number = byNumber->isChecked();
        for (QWidget *w : {static_cast<QWidget *>(from), static_cast<QWidget *>(to), static_cast<QWidget *>(kind)})
            w->setEnabled(number);
        all->setEnabled(!number), search->setEnabled(!number);
        add->setEnabled(number || all->currentItem());
    };
    QObject::connect(byNumber, &QCheckBox::toggled, &d, check);
    QObject::connect(all, &QListWidget::currentRowChanged, &d, check);
    QObject::connect(all, &QListWidget::itemDoubleClicked, add, &QPushButton::click);
    check();
    if (d.choose() != 0)
        return {};
    if (!byNumber->isChecked())
        return all->currentItem() ? all->currentItem()->data(Qt::UserRole).toString() : QString();
    const int a = from->value(), b = qMax(a, to->value());
    return (a == b ? QString::number(a) : QString("%1-%2").arg(a).arg(b)) + '/' + kind->currentText().toLower();
}

void showDetails(QWidget *parent, Programs *list, QTreeWidgetItem *i)
{
    const auto s = read(i->data(0, Qt::UserRole).toString());
    Dialog d(parent, "Edit a Program");
    d.setInstruction(s.name, icon("org.lin09.programs"));
    if (!s.text.isEmpty())
        d.body()->addWidget(label(s.text.toHtmlEscaped()));
    if (!s.ports.isEmpty())
        d.body()->addWidget(label("Ports: " + s.ports.join(", ")));
    d.body()->addSpacing(8);
    d.body()->addWidget(label("Other computers may reach it in these network locations:"));
    QCheckBox *boxes[] = {new QCheckBox("Home/Work (Private)"), new QCheckBox("Public")};
    for (int n : {0, 1}) {
        boxes[n]->setChecked(i->checkState(n + 1) == Qt::Checked);
        boxes[n]->setEnabled(list->isOpen());
        d.body()->addWidget(boxes[n]);
    }
    d.addButton("OK", true);
    d.addButton("Cancel");
    d.setMinimumWidth(460);
    if (d.choose() != 0 || !list->isOpen())
        return;
    for (int n : {0, 1})
        i->setCheckState(n + 1, boxes[n]->isChecked() ? Qt::Checked : Qt::Unchecked);
}
}

bool firewallOn() { return state(Public) != State::Off; }

void turnOnFirewall(QWidget *w, std::function<void()> then)
{
    start(w, [=](const QString &e) {
        auto wrong = e;
        for (const Place place : {Private, Public})
            if (wrong.isEmpty() && state(place) == State::Off)
                wrong = setState(place, State::On);
        if (!wrong.isEmpty())
            report(w, wrong);
        then();
    });
}

PageView *firewallPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Help protect your computer with the firewall",
                        "The firewall can help prevent hackers or malicious software from gaining access to your computer through the internet or a network.");
    s->tabs = false;
    s->left = {{"Allow a program or feature through the firewall", "firewall/1"}, {"Turn the firewall on or off", "firewall/2"}, {"Restore defaults", "firewall/3"}, {"Troubleshoot my network", "run:lin09-troubleshoot internet"}};
    s->action("How does a firewall help protect my computer?", [] { help("firewall"); });
    s->action("What are network locations?", [] { help("firewall"); });
    s->gap(6);
    const struct {
        const char *title, *text, *active;
    } boxes[] = {{"Home or work (private) networks", "Networks at home or work where you know and trust the people and devices on the network", "Active private networks:"},
                 {"Public networks", "Networks in public places such as airports or coffee shops", "Active public networks:"}};
    const QStringList active[] = {activeNetworks(true), activeNetworks(false)};
    for (const Place place : {Private, Public}) {
        const auto now = state(place);
        const auto networks = active[place];
        s->add(new NetworkBox(boxes[place].title, now, networks,
                              {{"Firewall state:", now == State::Off ? "Off" : "On"},
                               {"Incoming connections:", now == State::Off      ? "Allow all connections"
                                                         : now == State::Closed ? "Block all connections, including those to programs on the list of allowed programs"
                                                                                : "Block all connections to programs that are not on the list of allowed programs"},
                               {boxes[place].active, networks.isEmpty() ? "None" : networks.join(", ")}},
                              boxes[place].text, !networks.isEmpty() || (active[Private].isEmpty() && active[Public].isEmpty())));
        s->gap(4);
    }
    if (!firewallOn() || state(Private) == State::Off) {
        auto *on = shieldButton("Turn on the firewall");
        QObject::connect(on, &QPushButton::clicked, s, [=] {
            on->setEnabled(false);
            turnOnFirewall(s, [panel] { panel->go("firewall", false); });
        });
        s->add(on);
    }
    s->stretch();
    return s;
}

PageView *firewallProgramsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Allow programs to communicate through the firewall", "To add, change, or remove allowed programs and ports, click Change settings.");
    s->pane = false;
    const auto back = [panel] { panel->go("firewall"); };
    if (!fw.there()) {
        s->text("The firewall is off, so all programs can be reached.");
        s->link("Turn the firewall on or off", "firewall/2");
        s->stretch();
        return s;
    }
    auto *top = new QHBoxLayout;
    auto *risks = new Link("What are the risks of allowing a program to communicate?", nullptr, [] { help("firewall"); });
    auto *open = shieldButton("Change settings");
    top->addWidget(risks, 1, Qt::AlignVCenter), top->addWidget(open);
    s->add(top);
    s->gap(4);
    s->text("Allowed programs and features:");

    auto *list = new Programs;
    const auto inHome = allowed("home"), inWork = allowed("work"), inPublic = allowed("public");
    QStringList keys;
    for (int n = 0; n < always; ++n)
        keys << known[n].first;
    for (const auto &key : inHome + inWork + inPublic)
        if (!keys.contains(key))
            keys << key;
    QList<Service> rows;
    for (const auto &key : keys)
        rows << read(key);
    std::sort(rows.begin(), rows.end(), [](const Service &a, const Service &b) { return a.name.localeAwareCompare(b.name) < 0; });
    for (const auto &row : rows)
        list->addRow(row, inHome.contains(row.key) || inWork.contains(row.key), inPublic.contains(row.key));
    list->setUsual(activeNetworks(false).isEmpty() ? 1 : 2);
    s->add(list);

    auto *under = new QHBoxLayout;
    auto *details = new QPushButton("Detai&ls..."), *remove = new QPushButton("Re&move");
    under->addStretch(1), under->addWidget(details), under->addWidget(remove);
    s->add(under);
    s->gap(4);
    auto *last = new QHBoxLayout;
    auto *another = new QPushButton("Allow anothe&r program...");
    last->addStretch(1), last->addWidget(another);
    s->add(last);
    s->stretch();

    const auto gone = std::make_shared<QStringList>();
    const auto update = [=] {
        auto *i = list->currentItem();
        details->setEnabled(i);
        const auto key = i ? i->data(0, Qt::UserRole).toString() : QString();
        remove->setEnabled(i && list->isOpen() && std::none_of(known.begin(), known.begin() + always, [&](const auto &k) { return k.first == key; }));
        another->setEnabled(list->isOpen());
    };
    QObject::connect(list, &QTreeWidget::currentItemChanged, s, update);
    QObject::connect(details, &QPushButton::clicked, s, [=] { showDetails(panel, list, list->currentItem()); });
    QObject::connect(list, &QTreeWidget::itemDoubleClicked, s, [=](QTreeWidgetItem *i, int column) {
        if (column == 0)
            showDetails(panel, list, i);
    });
    QObject::connect(remove, &QPushButton::clicked, s, [=] {
        auto *i = list->currentItem();
        if (ask(panel, "Remove a Program", QString("Do you want to delete \"%1\"?").arg(i->text(0)), "Other computers can't reach it any more.", {"Yes", "No"}, 1, icon("dialog-warning")) != 0)
            return;
        *gone << i->data(0, Qt::UserRole).toString();
        delete i;
        update();
    });
    QObject::connect(another, &QPushButton::clicked, s, [=] {
        const auto key = chooseProgram(panel, list);
        if (key.isEmpty())
            return;
        auto *i = list->find(key);
        if (!i) {
            i = list->addRow(read(key), false, false);
            gone->removeAll(key);
        }
        i->setCheckState(list->usual(), Qt::Checked);
        list->setCurrentItem(i);
        list->scrollToItem(i);
    });
    auto *ok = footButton(s, "OK", [=] {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString wrong;
        const auto set = [&](const QStringList &to, const QString &key, bool yes) {
            for (const auto &zone : to)
                if (wrong.isEmpty())
                    wrong = allow(zone, key, yes);
        };
        for (const auto &key : *gone)
            set(everywhere, key, false);
        for (int n = 0; n < list->topLevelItemCount(); ++n) {
            const auto *i = list->topLevelItem(n);
            for (const Place place : {Private, Public})
                if (const bool yes = i->checkState(place + 1) == Qt::Checked; yes != i->data(place + 1, Qt::UserRole).toBool())
                    set(zones[place], i->data(0, Qt::UserRole).toString(), yes);
        }
        QApplication::restoreOverrideCursor();
        if (!wrong.isEmpty())
            report(panel, wrong);
        back();
    });
    footButton(s, "Cancel", back);
    ok->setEnabled(false);
    QObject::connect(open, &QPushButton::clicked, s, [=] {
        unlock(s, [=] {
            open->setEnabled(false), ok->setEnabled(true);
            list->unlock();
            update();
        });
    });
    update();
    return s;
}

PageView *firewallSettingsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Customize settings for each type of network", "You can modify the firewall settings for each type of network location that you use.");
    s->pane = false;
    s->action("What are network locations?", [] { help("firewall"); });
    struct Choice {
        QRadioButton *on, *off;
        QCheckBox *closed;
        State before;
        State now() const { return off->isChecked() ? State::Off : closed->isChecked() ? State::Closed : State::On; }
    };
    QList<Choice> choices;
    for (const Place place : {Private, Public}) {
        s->section(place == Private ? "Home or work (private) network location settings" : "Public network location settings");
        const auto before = state(place);
        auto *box = new QWidget;
        auto *g = new QGridLayout(box);
        g->setContentsMargins(0, 2, 0, 4);
        g->setHorizontalSpacing(12);
        g->setColumnStretch(1, 1);
        const auto picture = [&](const QString &name, int row) {
            auto *l = new QLabel;
            l->setPixmap(icon(name).pixmap(QSize(32, 32), panel->devicePixelRatio()));
            g->addWidget(l, row, 0, 2, 1, Qt::AlignTop);
        };
        Choice c{new QRadioButton("Turn on the firewall"), new QRadioButton("Turn off the firewall (not recommended)"), new QCheckBox("Block all incoming connections, including those in the list of allowed programs"), before};
        picture("security-high", 0), picture("security-low", 3);
        auto *under = new QHBoxLayout;
        under->setContentsMargins(20, 0, 0, 0);
        under->addWidget(c.closed);
        g->addWidget(c.on, 0, 1), g->addLayout(under, 1, 1), g->setRowMinimumHeight(2, 8), g->addWidget(c.off, 3, 1);
        (before == State::Off ? c.off : c.on)->setChecked(true);
        c.closed->setChecked(before == State::Closed);
        c.closed->setEnabled(before != State::Off);
        QObject::connect(c.on, &QRadioButton::toggled, c.closed, &QWidget::setEnabled);
        s->add(box, 14);
        choices << c;
    }
    s->stretch();
    const auto back = [panel] { panel->go("firewall"); };
    auto *ok = footButton(s, "OK", [=] {
        const State to[] = {choices[Private].now(), choices[Public].now()};
        if (to[Private] == choices[Private].before && to[Public] == choices[Public].before)
            return back();
        // nothing left to do for the service when both are off
        const bool run = to[Private] != State::Off || to[Public] != State::Off;
        if (!run && ask(panel, "Firewall", "Turn off the firewall?", "Other computers on the same network can then reach all programs on this computer.", {"Turn off", "Cancel"}, 1, icon("dialog-warning")) != 0)
            return;
        s->setEnabled(false);
        const auto rules = [=] {
            for (const Place place : {Private, Public})
                if (const auto e = setState(place, run ? to[place] : State::On); !e.isEmpty())
                    return e;
            return QString();
        };
        const auto end = [=](const QString &e) {
            if (!e.isEmpty())
                report(panel, e);
            back();
        };
        if (run)
            start(s, [=](const QString &e) { end(e.isEmpty() ? rules() : e); });
        else
            Units::set(s, unit, false, end);
    });
    ok->setIcon(icon("lin09-shield", "security-high"));
    footButton(s, "Cancel", back);
    return s;
}

PageView *firewallDefaultsPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Restore default settings",
                        "Restoring default settings will remove all firewall settings that you have configured for all network locations. This might cause some programs to stop working.");
    s->pane = false;
    s->gap(6);
    auto *b = shieldButton("Restore defaults");
    s->add(b);
    s->stretch();
    QObject::connect(b, &QPushButton::clicked, s, [=] {
        if (ask(panel, "Restore Defaults Confirmation", "Do you want to continue?", "Restoring default settings will remove all firewall settings that you have configured for all network locations. This might cause some programs to stop working.",
                {"Yes", "No"}, 1, icon("dialog-warning")) != 0)
            return;
        b->setEnabled(false);
        start(s, [=](const QString &e) {
            auto wrong = e;
            for (const auto &zone : everywhere)
                if (wrong.isEmpty())
                    wrong = problem(kept(zone).call(zoneConfig, "loadDefaults"));
            // as the package lin09-desktop has them
            for (const auto &zone : everywhere)
                for (const auto &[method, service] : {std::pair("addService", "mdns"), std::pair("addService", "samba-client"), std::pair("removeService", "ssh")})
                    if (wrong.isEmpty())
                        wrong = problem(kept(zone).call(zoneConfig, method, {QString(service)}));
            if (wrong.isEmpty())
                wrong = problem(fw.call(face, "reload"));
            if (!wrong.isEmpty())
                report(panel, wrong);
            panel->go("firewall");
        });
    });
    footButton(s, "Cancel", [panel] { panel->go("firewall"); });
    return s;
}
