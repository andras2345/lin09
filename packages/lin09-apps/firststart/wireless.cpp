// SPDX-License-Identifier: GPL-2.0-or-later
// "Join a wireless network"
#include "dialogs.h"
#include "firststart.h"
#include "system.h"
#include <QCheckBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Setup
{
/// The fields of a line of "nmcli --terse", which writes a colon inside a field as "\:"
static QStringList fields(const QString &line)
{
    QStringList list{{}};
    for (int i = 0; i < line.size(); i++) {
        if (line[i] == '\\' && i + 1 < line.size())
            list.last() += line[++i];
        else if (line[i] == ':')
            list << QString();
        else
            list.last() += line[i];
    }
    return list;
}

static QStringList ask(const QStringList &question)
{
    QProcess p;
    p.start("nmcli", QStringList{"--terse", "--fields"} + question);
    if (!p.waitForFinished(4000))
        return {};
    return QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
}

bool LocationPage::needed()
{
    for (const QString &line : ask({"TYPE,STATE", "device"})) {
        const QStringList f = fields(line);
        if (f.size() > 1 && (f[0] == "ethernet" || f[0] == "wifi" || f[0] == "gsm") && f[1].startsWith("connected"))
            return true;
    }
    return false;
}

bool WirelessPage::needed()
{
    if (LocationPage::needed())
        return false;
    for (const QString &line : ask({"TYPE,STATE", "device"})) {
        const QStringList f = fields(line);
        if (f.size() > 1 && f[0] == "wifi" && f[1] != "unmanaged")
            return true;
    }
    return false;
}

WirelessPage::WirelessPage()
    : Page("Join a wireless network")
    , m_list(new QTreeWidget)
    , m_note(label({}))
{
    body()->addWidget(label("Please choose your wireless network. If you're not sure, choose your network later by clicking Skip."));
    m_list->setHeaderHidden(true);
    m_list->setColumnCount(3);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setIconSize({24, 24});
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    body()->addWidget(m_list, 1);
    auto *links = new QHBoxLayout;
    m_refresh = new Link("&Refresh", nullptr, [this] { look(); });
    m_other = new Link("&Connect to a hidden wireless network", nullptr, [this] { connectTo({}, {}, true); });
    for (Link *l : {m_refresh, m_other}) {
        l->mnemonic = true;
        l->wrap = false;
        links->addWidget(l);
        links->addSpacing(24);
    }
    links->addStretch(1);
    body()->addLayout(links);
    m_note->setTextFormat(Qt::PlainText);
    body()->addWidget(m_note);
    auto *skip = addButton("&Skip");
    connect(skip, &QPushButton::clicked, this, &Page::next);
    QPushButton *join = addButton("&Next");
    connect(join, &QPushButton::clicked, this, &WirelessPage::join);
    connect(m_list, &QTreeWidget::itemSelectionChanged, join, [this, join] { join->setEnabled(m_list->currentItem()); });
    connect(m_list, &QTreeWidget::itemActivated, this, &WirelessPage::join);
    join->setEnabled(false);
}

void WirelessPage::shown()
{
    m_list->setFocus();
    look();
}

void WirelessPage::setBusy(const QString &text)
{
    m_note->setText(text);
    setEnabled(text.isEmpty());
}

void WirelessPage::look()
{
    if (m_scan)
        return;
    m_note->setText("Looking for wireless networks...");
    m_refresh->setEnabled(false);
    m_scan = Lin09::processOf(this);
    connect(m_scan, &QProcess::finished, this, [this] {
        const QString lines = QString::fromUtf8(m_scan->readAllStandardOutput());
        m_scan->deleteLater();
        m_scan = nullptr;
        m_refresh->setEnabled(true);
        const QString before = m_list->currentItem() ? m_list->currentItem()->text(0) : QString();
        m_list->clear();
        QSet<QString> seen;
        for (const QString &line : lines.split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = fields(line); // strongest first
            if (f.size() < 3 || f[0].isEmpty() || seen.contains(f[0]))
                continue;
            seen << f[0];
            const int strength = f[1].toInt();
            auto *item = new QTreeWidgetItem(m_list, {f[0], f[2].isEmpty() ? "Open network" : "Security-enabled network", {}});
            item->setIcon(2, icon(QString("network-wireless-%1%2").arg(qBound(20, (strength + 19) / 20 * 20, 100)).arg(f[2].isEmpty() ? "" : "-locked")));
            item->setData(0, Qt::UserRole, f[2]);
            if (f[0] == before)
                m_list->setCurrentItem(item);
        }
        m_note->setText(m_list->topLevelItemCount() ? QString() : QString("No wireless networks were found. Check that the wireless switch of the computer is on, and click Refresh."));
    });
    m_scan->start("nmcli", {"--terse", "--fields", "SSID,SIGNAL,SECURITY", "device", "wifi", "list", "--rescan", "yes"});
}

void WirelessPage::join()
{
    if (const QTreeWidgetItem *item = m_list->currentItem()) {
        const QString security = item->data(0, Qt::UserRole).toString();
        if (security.isEmpty() || security == "OWE")
            connectTo(item->text(0), {}, false);
        else if (security.contains("802.1X"))
            message(this, "Set Up Lin09", "This network needs a user name", "Networks of companies and universities can be set up on the desktop, in the network list at the right end of the taskbar. Click Skip for now.");
        else
            connectTo(item->text(0), "?", false);
    }
}

void WirelessPage::connectTo(const QString &name, const QString &key, bool hidden)
{
    QString network = name, password = key;
    if (hidden || key == "?") {
        Dialog d(this, "Set Up Lin09");
        d.setInstruction(hidden ? QString("Type the information for the wireless network") : "Type the network security key");
        auto *form = new QFormLayout;
        auto *ssid = new QLineEdit(name), *secret = new QLineEdit;
        secret->setEchoMode(QLineEdit::Password);
        secret->setMinimumWidth(260);
        ssid->setMinimumWidth(260);
        if (hidden)
            form->addRow("&Network name:", ssid);
        form->addRow("&Security key:", secret);
        auto *hide = new QCheckBox("&Hide characters");
        hide->setChecked(true);
        connect(hide, &QCheckBox::toggled, secret, [secret](bool on) { secret->setEchoMode(on ? QLineEdit::Password : QLineEdit::Normal); });
        form->addRow({}, hide);
        d.body()->addLayout(form);
        d.addButton("OK", true);
        d.addButton("Cancel");
        (hidden ? ssid : secret)->setFocus();
        if (d.choose() != 0)
            return;
        network = ssid->text();
        password = secret->text();
    }
    if (network.isEmpty())
        return;
    QStringList arguments{"--wait", "40", "device", "wifi", "connect", network};
    if (!password.isEmpty())
        arguments << "password" << password;
    if (hidden)
        arguments << "hidden" << "yes";
    setBusy("Connecting to " + network + "...");
    auto *p = Lin09::processOf(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [this, p, network](int code) {
        p->deleteLater();
        setBusy({});
        if (code == 0) {
            Q_EMIT next();
            return;
        }
        qWarning().noquote() << "Not connected:" << p->readAll();
        run("nmcli", {"connection", "delete", "id", network}); // or the wrong key would be tried again and again
        error(this, "Set Up Lin09", "Lin09 can't connect to " + network, "Check the security key and the distance to the router, and try again.");
    });
    p->start("nmcli", arguments);
}
}
