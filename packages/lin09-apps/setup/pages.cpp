// SPDX-License-Identifier: GPL-2.0-or-later
// The pages before anything is changed: language, start, license, type of installation, sizes
#include "dialogs.h"
#include "glass.h"
#include "installer.h"
#include "look.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QKeyEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace Setup
{
constexpr double GB = 1024. * 1024 * 1024;

QString gigabytes(double bytes)
{
    return bytes < GB ? QString::number(qMax(1., bytes / 1024 / 1024), 'f', 0) + " MB" : QString::number(bytes / GB, 'f', 1) + " GB";
}

QString placeName(const QJsonArray &drives, const QString &path)
{
    for (int i = 0; i < drives.size(); i++) {
        const QJsonObject drive = drives[i].toObject();
        if (drive["path"].toString() == path)
            return QString("Disk %1").arg(i);
        for (const QJsonValue &v : drive["partitions"].toArray()) {
            const QJsonObject part = v.toObject();
            if (part["path"].toString() == path)
                return QString("Disk %1 Partition %2").arg(i).arg(part["number"].toInt());
        }
    }
    return path;
}

static QLabel *white(const QString &text, qreal factor = 1)
{
    QLabel *l = label(text, factor, Qt::white, false);
    l->setTextFormat(Qt::PlainText);
    return l;
}

static QLabel *legalLine()
{
    return white("Lin09 is free software. It comes without any warranty.", .88);
}

// Language

LanguagePage::LanguagePage(Plan *plan)
    : m_plan(plan)
    , m_language(new QComboBox)
    , m_formats(new QComboBox)
    , m_keyboard(new QComboBox)
{
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(30, 62, 26, 22);
    all->addWidget(new Logo(true), 0, Qt::AlignHCenter);
    all->addSpacing(26);
    auto *rows = new QGridLayout;
    rows->setHorizontalSpacing(6);
    rows->setVerticalSpacing(20);
    const auto fill = [&](QComboBox *box, const QString &text, const QList<Entry> &entries, const QString &chosen) {
        for (const Entry &e : entries)
            box->addItem(e.name, e.id);
        box->setCurrentIndex(qMax(0, box->findData(chosen)));
        box->setMaxVisibleItems(16);
        QLabel *l = white(text);
        l->setTextFormat(Qt::AutoText); // for the letter with a line under it
        l->setBuddy(box);
        box->setFixedWidth(390);
        const int row = rows->rowCount();
        rows->addWidget(l, row, 0, Qt::AlignRight | Qt::AlignVCenter);
        rows->addWidget(box, row, 1, Qt::AlignLeft);
    };
    fill(m_language, "Lan&guage to install:", languages(), currentLocale());
    fill(m_formats, "&Time and currency format:", formats(), qEnvironmentVariable("LC_TIME", currentLocale()).replace("utf8", "UTF-8"));
    fill(m_keyboard, "&Keyboard or input method:", keyboards(), "us");
    rows->setColumnStretch(0, 2);
    rows->setColumnStretch(1, 5);
    all->addLayout(rows);
    all->addStretch(3);
    all->addWidget(white("Enter your language and other preferences and click \"Next\" to continue."), 0, Qt::AlignHCenter);
    all->addStretch(2);
    auto *foot = new QHBoxLayout;
    auto *next = new QPushButton("&Next");
    next->setMinimumWidth(86);
    next->setDefault(true);
    next->setAutoDefault(true);
    foot->addWidget(legalLine(), 0, Qt::AlignBottom);
    foot->addStretch(1);
    foot->addWidget(next);
    all->addLayout(foot);
    // the formats follow the language, as long as nobody chose something else
    connect(m_language, &QComboBox::activated, this, [this] {
        const int same = m_formats->findData(m_language->currentData());
        if (same >= 0)
            m_formats->setCurrentIndex(same);
    });
    // so that the right keys can be tried at once
    connect(m_keyboard, &QComboBox::activated, this, [this] { useKeyboard(m_keyboard->currentData().toString()); });
    connect(next, &QPushButton::clicked, this, [this] {
        save();
        Q_EMIT this->next();
    });
    save();
    next->setFocus();
}

void LanguagePage::save()
{
    m_plan->language = m_language->currentData().toString();
    m_plan->formats = m_formats->currentData().toString();
    m_plan->keyboard = m_keyboard->currentData().toString();
}

// Start

/// "Install now" with its arrow, on the wallpaper
class StartButton : public QAbstractButton
{
public:
    StartButton(const QString &text, bool large)
        : m_large(large)
        , m_hover(new Hover(this, 200))
    {
        setText(text);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setFont(big(large ? 1.36 : 1.1));
    }
    QSize sizeHint() const override { return m_large ? QSize(216, 48) : QSize(270, 40); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal hot = m_hover->value();
        const QRectF r = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setStops({{0, QColor(255, 255, 255, 26 + 60 * hot)}, {.5, QColor(255, 255, 255, 10 + 34 * hot)}, {.51, QColor(120, 190, 255, 60 * hot)}, {1, QColor(160, 220, 255, 14 + 90 * hot)}});
        p.setBrush(isDown() ? QBrush(QColor(0, 20, 60, 60)) : QBrush(g));
        p.setPen(QPen(QColor(255, 255, 255, hasFocus() ? 170 : 90 + 90 * hot), 1));
        p.drawRoundedRect(r, 2, 2);
        const int orb = m_large ? 28 : 22, pad = m_large ? 18 : 12;
        const QRectF o(width() - orb - pad, (height() - orb) / 2., orb, orb);
        paintOrb(&p, o, true, hot, isDown());
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawPath(arrowPath(o, false));
        p.setPen(Qt::white);
        p.setFont(font());
        p.drawText(QRectF(pad, 0, o.left() - pad - 8, height()), Qt::AlignCenter | Qt::TextShowMnemonic, text());
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            click();
        else
            QAbstractButton::keyPressEvent(e);
    }

private:
    bool m_large;
    Hover *m_hover;
};

StartPage::StartPage(bool fromDesktop)
    : m_buttons(new QWidget)
    , m_busy(white({}, 1.36))
{
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(30, 62, 26, 22);
    all->addWidget(new Logo(true), 0, Qt::AlignHCenter);
    all->addSpacing(20);
    auto *buttons = new QVBoxLayout(m_buttons);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(14);
    auto *install = new StartButton("&Install now", true);
    buttons->addWidget(install, 0, Qt::AlignHCenter);
    connect(install, &QAbstractButton::clicked, this, &StartPage::install);
    if (!fromDesktop) {
        auto *tryOut = new StartButton("&Try Lin09 without installing", false);
        tryOut->setToolTip("Opens the desktop from the stick. Nothing on your drives is changed.");
        buttons->addWidget(tryOut, 0, Qt::AlignHCenter);
        connect(tryOut, &QAbstractButton::clicked, this, &StartPage::tryOut);
    }
    all->addWidget(m_buttons);
    all->addWidget(m_busy, 0, Qt::AlignHCenter);
    all->addStretch(1);
    const auto link = [&](const QString &text, const std::function<void()> &action) {
        auto *l = new Link(text, nullptr, action);
        l->color = Qt::white;
        l->wrap = false;
        l->mnemonic = true;
        all->addWidget(l, 0, Qt::AlignLeft);
        all->addSpacing(8);
    };
    link("&What to know before installing Lin09", [this] { showTopic(this, "setup"); });
    link("&Repair your computer", [this] { Q_EMIT repair(); });
    all->addWidget(legalLine());
    m_busy->hide();
}

void StartPage::setBusy(const QString &text)
{
    m_busy->setText(text);
    m_busy->setVisible(!text.isEmpty());
    m_buttons->setVisible(text.isEmpty());
}

// License

LicensePage::LicensePage()
    : Page("Please read the license terms")
    , m_text(new QTextBrowser)
{
    m_text->setOpenLinks(false);
    QFile full("/usr/share/licenses/lin09-apps/COPYING");
    QString gpl;
    if (full.open(QFile::ReadOnly))
        gpl = QString::fromUtf8(full.readAll()).toHtmlEscaped();
    m_text->setHtml(R"(<p><b>LIN09 LICENSE TERMS</b></p>
<p><b>LIN09 1.0</b></p>
<p>Lin09 is free software. It is made of many programs, and each of them has its own free license. These terms give you the right to:</p>
<ul><li>use Lin09 for any purpose, on as many computers as you like,</li><li>look at how it works, and change it,</li>
<li>give it to other people, changed or not.</li></ul>
<p>Lin09 comes <b>without any warranty</b>. Nobody promises that it is free of mistakes or fit for a certain purpose. Make a copy of your files before you install it.</p>
<p>Lin09 is built from Fedora Linux and KDE Plasma. It is not connected to or supported by either project. The licenses of all parts are in the folder /usr/share/licenses. Some drivers for devices (firmware) come from the makers of these devices and may be passed on, but not changed.</p>
<p>Lin09 sends no information about you or your computer to its makers.</p>
<p>Lin09's own programs are under the following license, version 2 or, if you like, any later version:</p><hr>
<pre style="white-space: pre-wrap">)" + gpl + "</pre>");
    body()->addWidget(m_text, 1);
    auto *accept = new QCheckBox("I &accept the license terms");
    body()->addSpacing(6);
    body()->addWidget(accept);
    body()->addSpacing(8);
    QPushButton *next = addButton("&Next", true);
    next->setEnabled(false);
    connect(accept, &QCheckBox::toggled, next, &QWidget::setEnabled);
}

void LicensePage::shown()
{
    m_text->setFocus();
}

// Type

static QString several(const QStringList &names)
{
    return names.size() < 2 ? names.value(0) : names.mid(0, names.size() - 1).join(", ") + " and " + names.last();
}

TypePage::TypePage()
    : Page("Which type of installation do you want?")
    , m_nextTo(new Choice(icon("lin09-setup-nextto"), "&Install next to another system", {}, nullptr, 64))
    , m_custom(new Choice(icon("lin09-setup-custom"), "&Custom (advanced)",
                          "Install only Lin09, or choose the place yourself. This option does not keep the files, settings and programs on the drive or partition that you choose. "
                          "The option to make changes to drives and partitions is available here. We recommend backing up your files before you proceed.",
                          nullptr, 64))
{
    hasFooter = true;
    m_nextTo->textColor = m_custom->textColor = linkBlue();
    body()->addWidget(m_nextTo);
    body()->addWidget(m_custom);
    body()->addSpacing(18);
    auto *help = new Link("&Help me decide", nullptr, [this] { showTopic(this, "setup"); });
    help->mnemonic = true;
    body()->addWidget(help, 0, Qt::AlignLeft);
    body()->addStretch(1);
    connect(m_nextTo, &QAbstractButton::clicked, this, &TypePage::nextTo);
    connect(m_custom, &QAbstractButton::clicked, this, &TypePage::custom);
}

void TypePage::setSystems(const QJsonObject &found)
{
    QStringList names;
    for (const QJsonValue &v : found["names"].toArray())
        names << v.toString();
    const bool possible = found["possible"].toBool();
    m_nextTo->setEnabled(possible);
    m_nextTo->setTitle("&Install next to " + (names.isEmpty() ? QString("another system") : several(names).replace('&', "&&")));
    m_nextTo->setText(possible ? QString("Keep %1 with all files, settings and programs, and add Lin09. Setup shows you the new sizes before it changes anything on the drive. "
                                         "At every start of the computer you choose between the systems. We recommend backing up your files before you proceed.")
                                     .arg(several(names))
                               : found["why"].toString());
    (possible ? m_nextTo : m_custom)->setFocus();
}

// Sizes

/// The partition of the other system and the one of Lin09, side by side
class SizePage::Picture : public QWidget
{
public:
    Picture() { setFixedHeight(74); }
    void set(const QString &other, double otherSize, double ownSize)
    {
        m_other = other, m_otherSize = otherSize, m_ownSize = ownSize;
        QWidget::update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double all = qMax(1., m_otherSize + m_ownSize);
        const int cut = m_other.isEmpty() ? 0 : qBound(90, int(width() * m_otherSize / all), width() - 90);
        if (cut)
            block(&p, QRectF(0, 0, cut - 1, height()), QColor(58, 126, 204), m_other, m_otherSize);
        block(&p, QRectF(cut ? cut + 1 : 0, 0, width() - cut - 1, height()), QColor(92, 168, 44), "Lin09", m_ownSize);
    }

private:
    void block(QPainter *p, const QRectF &r, const QColor &c, const QString &name, double size)
    {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setStops({{0, c.lighter(150)}, {.48, c.lighter(115)}, {.5, c}, {1, c.lighter(125)}});
        p->setBrush(g);
        p->setPen(QPen(c.darker(150), 1));
        p->drawRoundedRect(r.adjusted(.5, .5, -.5, -.5), 3, 3);
        p->setPen(QPen(QColor(255, 255, 255, 110), 1));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 2, 2);
        p->setPen(Qt::white);
        p->setFont(big(1.1, true));
        const QRectF t = r.adjusted(8, 14, -8, -14);
        p->drawText(QRectF(t.left(), t.top(), t.width(), t.height() / 2), Qt::AlignCenter, p->fontMetrics().elidedText(name, Qt::ElideRight, int(t.width())));
        p->setFont(font());
        p->drawText(QRectF(t.left(), t.center().y(), t.width(), t.height() / 2), Qt::AlignCenter, gigabytes(size));
    }
    QString m_other;
    double m_otherSize = 0, m_ownSize = 1;
};

SizePage::SizePage(Plan *plan, Engine *engine)
    : Page("How much room should Lin09 get?")
    , m_plan(plan)
    , m_engine(engine)
    , m_explain(label({}))
    , m_note(label({}))
    , m_problem(label({}))
    , m_place(new QComboBox)
    , m_sizes(new QWidget)
    , m_slider(new QSlider(Qt::Horizontal))
    , m_size(new QSpinBox)
    , m_picture(new Picture)
{
    for (QLabel *l : {m_explain, m_note, m_problem})
        l->setTextFormat(Qt::PlainText);
    body()->addWidget(m_place, 0, Qt::AlignLeft);
    body()->addWidget(m_explain);
    body()->addSpacing(8);
    body()->addWidget(m_picture);
    auto *row = new QHBoxLayout(m_sizes);
    row->setContentsMargins(0, 6, 0, 0);
    row->addWidget(m_slider, 1);
    row->addSpacing(16);
    auto *text = label("&Size of Lin09:", 1, {}, false);
    text->setBuddy(m_size);
    row->addWidget(text);
    row->addWidget(m_size);
    row->addWidget(label("GB", 1, {}, false));
    m_size->setMinimumWidth(84);
    body()->addWidget(m_sizes);
    body()->addSpacing(12);
    body()->addWidget(m_note);
    body()->addWidget(m_problem);
    body()->addStretch(1);
    addButton("&Next", true);
    connect(m_place, &QComboBox::activated, this, &SizePage::choose);
    // the slider moves the other system's edge: to the left, Lin09 gets more
    connect(m_slider, &QSlider::valueChanged, this, [this](int v) { m_size->setValue(m_slider->maximum() + m_slider->minimum() - v); });
    connect(m_size, &QSpinBox::valueChanged, this, [this](int v) {
        const QSignalBlocker quiet(m_slider);
        m_slider->setValue(m_slider->maximum() + m_slider->minimum() - v);
        update();
    });
}

void SizePage::setPlaces(const QJsonObject &nextTo, const QJsonArray &drives)
{
    m_nextTo = nextTo;
    m_places = nextTo["places"].toArray();
    m_drives = drives;
    m_rooms.fill({}, m_places.size());
    m_place->clear();
    for (const QJsonValue &v : std::as_const(m_places)) {
        const QJsonObject o = v.toObject();
        const bool isFree = o["kind"].toString() == "free";
        const QString name = placeName(drives, o[isFree ? "drive" : "partition"].toString());
        const QString system = o["system"].toString();
        m_place->addItem(isFree ? QString("%1: unallocated space, %2").arg(name, gigabytes(o["size"].toDouble()))
                                : QString("%1: make %2 smaller").arg(name, system.isEmpty() ? "this partition" : system));
    }
    m_place->setVisible(m_places.size() > 1);
}

void SizePage::shown()
{
    choose(qMax(0, m_place->currentIndex()));
}

void SizePage::choose(int i)
{
    const QJsonObject place = m_places[i].toObject();
    const bool isFree = place["kind"].toString() == "free";
    m_sizes->setVisible(!isFree);
    m_note->setVisible(!isFree);
    m_problem->clear();
    nextButton()->setEnabled(isFree);
    if (isFree) {
        QStringList names;
        for (const QJsonValue &v : m_nextTo["names"].toArray())
            names << v.toString();
        m_explain->setText(QString("Lin09 uses the unallocated space on %1. The partitions of %2 are not changed.").arg(placeName(m_drives, place["drive"].toString()), several(names)));
        m_picture->set({}, 0, place["size"].toDouble());
        return;
    }
    const QString path = place["partition"].toString();
    if (m_rooms[i].isEmpty()) {
        m_explain->setText("Setup is looking how small the partition can become. On a large drive this can take a few minutes...");
        m_picture->setVisible(false);
        m_sizes->setEnabled(false);
        m_note->clear();
        m_engine->ask("room", {{"partition", path}}, [this, i](const QJsonObject &o) {
            if (i >= m_rooms.size())
                return;
            m_rooms[i] = o;
            if (m_place->currentIndex() == i)
                choose(i);
        });
        return;
    }
    const QJsonObject room = m_rooms[i];
    if (room["event"].toString() != "done") {
        m_explain->setText(room["text"].toString());
        m_picture->setVisible(false);
        m_rooms[i] = {}; // the next try asks again
        return;
    }
    m_picture->setVisible(true);
    m_sizes->setEnabled(true);
    const double size = room["size"].toDouble(), smallest = room["smallest"].toDouble();
    const int least = 20, most = qMax(least, int((size - smallest) / GB));
    m_size->setRange(least, most);
    m_slider->setRange(least, most);
    m_slider->setPageStep(qMax(1, (most - least) / 10));
    m_size->setValue(qBound(least, int((size - smallest) / GB / 2), most));
    m_explain->setText("Move the slider to share the drive. Files, settings and programs of the other system stay as they are.");
    m_note->setText("This can take from a few minutes to an hour. Keep the computer plugged in, and don't turn it off while the drive is changed. "
                    + (place["system"].toString().startsWith("Windows") ? QString("Windows checks its drive once at its next start. That is normal.") : QString()));
    nextButton()->setEnabled(true);
    update();
}

void SizePage::update()
{
    const QJsonObject place = m_places[qMax(0, m_place->currentIndex())].toObject();
    if (place["kind"].toString() == "free")
        return;
    const double all = place["size"].toDouble(), own = m_size->value() * GB;
    const QString system = place["system"].toString();
    m_picture->set(system.isEmpty() ? placeName(m_drives, place["partition"].toString()) : system, all - own, own);
}

bool SizePage::confirm()
{
    const QJsonObject place = m_places[qMax(0, m_place->currentIndex())].toObject();
    QJsonObject target{{"kind", place["kind"]}, {"drive", place["drive"]}};
    if (place["kind"].toString() == "free") {
        target["start"] = place["start"];
        target["size"] = place["size"];
    } else {
        const double keep = place["size"].toDouble() - m_size->value() * GB;
        const QString system = place["system"].toString(), name = placeName(m_drives, place["partition"].toString());
        const int answer = ask(this, "Install Lin09", QString("Make the partition of %1 smaller now?").arg(system.isEmpty() ? "the other system" : system),
                               QString("%1 changes from %2 to %3. Lin09 gets the other %4.\n\nNothing is deleted. Even so, make a copy of your important files on another drive first: "
                                       "a power failure during this step can damage them.")
                                   .arg(name, gigabytes(place["size"].toDouble()), gigabytes(keep), gigabytes(m_size->value() * GB)),
                               {"Make room and install", "Cancel"}, 1, icon("dialog-warning"));
        if (answer != 0)
            return false;
        target["partition"] = place["partition"];
        target["keep"] = keep;
    }
    m_plan->target = target;
    return true;
}
}
