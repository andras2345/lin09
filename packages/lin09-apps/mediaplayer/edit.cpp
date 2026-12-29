// SPDX-License-Identifier: GPL-2.0-or-later
#include "edit.h"
#include "dialogs.h"
#include "look.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QImageReader>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace Lin09;

static QStringList values(QString Track::*field)
{
    QStringList l;
    for (const auto &t : Library::self()->tracks(Track::Music))
        if (const auto v = t.*field; !v.isEmpty() && !v.startsWith("Unknown "))
            l << v;
    l.removeDuplicates();
    l.sort(Qt::CaseInsensitive);
    return l;
}

bool editTracks(QWidget *parent, const QList<Track> &l)
{
    if (l.isEmpty())
        return false;
    Dialog d(parent, "Edit Info");
    const bool one = l.size() == 1;
    d.setInstruction(one ? l.first().title : QString("%1 items").arg(l.size()));
    auto *row = new QHBoxLayout;
    row->setSpacing(18);
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(12);
    // fields with different values stay empty and are only written when something is typed
    struct Field {
        QLineEdit *edit;
        QString was;
        std::function<void(Track &, const QString &)> set;
    };
    QList<Field> fields;
    const auto add = [&](const QString &name, const std::function<QString(const Track &)> &get, const std::function<void(Track &, const QString &)> &set, const QStringList &offers = {}) {
        QString v = get(l.first());
        const bool same = std::all_of(l.begin(), l.end(), [&](const Track &t) { return get(t) == v; });
        if (v.startsWith("Unknown "))
            v.clear();
        QLineEdit *e;
        if (offers.isEmpty())
            form->addRow(name + ":", e = new QLineEdit);
        else {
            auto *c = new QComboBox;
            typeInto(c);
            c->addItems(offers);
            e = c->lineEdit();
            c->setMinimumWidth(270);
            form->addRow(name + ":", c);
        }
        e->setText(same ? v : QString());
        if (!same)
            e->setPlaceholderText("(multiple values)");
        fields << Field{e, e->text(), set};
        return e;
    };
    const auto number = [](int n) { return n ? QString::number(n) : QString(); };
    if (one)
        add("Title", [](const Track &t) { return t.title; }, [](Track &t, const QString &v) { t.title = v; });
    add("Contributing artist", [](const Track &t) { return t.artist; }, [](Track &t, const QString &v) { t.artist = v; }, values(&Track::artist));
    add("Album artist", [](const Track &t) { return t.albumArtist; }, [](Track &t, const QString &v) { t.albumArtist = v; }, values(&Track::albumArtist));
    add("Album", [](const Track &t) { return t.album; }, [](Track &t, const QString &v) { t.album = v; }, values(&Track::album));
    add("Genre", [](const Track &t) { return t.genre; }, [](Track &t, const QString &v) { t.genre = v; }, values(&Track::genre));
    add("Release year", [&](const Track &t) { return number(t.year); }, [](Track &t, const QString &v) { t.year = v.toInt(); })->setValidator(new QIntValidator(0, 9999, &d));
    if (one)
        add("Track number", [&](const Track &t) { return number(t.number); }, [](Track &t, const QString &v) { t.number = v.toInt(); })->setValidator(new QIntValidator(0, 999, &d));
    row->addLayout(form, 1);
    // the cover
    QImage cover;
    auto *side = new QVBoxLayout;
    auto *pic = new QLabel;
    pic->setFixedSize(130, 130);
    pic->setPixmap(Library::self()->cover(l.first(), 130, d.devicePixelRatio()));
    const auto choose = new QPushButton("Choose cover...");
    QObject::connect(choose, &QPushButton::clicked, &d, [&] {
        const auto f = QFileDialog::getOpenFileName(&d, "Choose a cover", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "Pictures (*.jpg *.jpeg *.png *.webp *.bmp)");
        if (f.isEmpty())
            return;
        QImageReader r(f);
        r.setAutoTransform(true);
        const auto image = r.read();
        if (image.isNull())
            return error(&d, "Edit Info", "This picture can't be read", r.errorString());
        // covers are square: the middle of the picture
        const int s = qMin(image.width(), image.height());
        cover = image.copy((image.width() - s) / 2, (image.height() - s) / 2, s, s);
        auto m = QPixmap::fromImage(cover.scaled(pic->size() * d.devicePixelRatio(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        m.setDevicePixelRatio(d.devicePixelRatio());
        pic->setPixmap(m);
    });
    side->addWidget(pic);
    side->addWidget(choose);
    side->addStretch(1);
    row->addLayout(side);
    d.body()->addLayout(row);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return false;
    bool any = !cover.isNull();
    for (const auto &f : fields)
        any |= f.edit->text() != f.was;
    if (!any)
        return false;
    QStringList refused;
    for (Track t : l) {
        for (const auto &f : fields)
            if (f.edit->text() != f.was)
                f.set(t, f.edit->text().trimmed());
        for (auto *s : {&t.artist, &t.album, &t.genre})
            if (s->startsWith("Unknown "))
                s->clear();
        if (!t.local() || !Library::self()->write(t, cover))
            refused << t.title;
    }
    if (!refused.isEmpty())
        error(parent, "Edit Info", refused.size() == 1 ? "\"" + refused.first() + "\" can't be changed" : QString("%1 items can't be changed").arg(refused.size()), "The files are read-only, or their format can't hold this information.");
    return true;
}

bool editRules(QWidget *parent, QString *name, QJsonObject *rules)
{
    Dialog d(parent, name->isEmpty() ? "New Auto Playlist" : "Edit Auto Playlist");
    d.setInstruction("An auto playlist finds its songs by itself");
    auto *l = label("It always shows all songs in your library that match what you choose here. Leave a field empty when it doesn't matter.");
    l->setMinimumWidth(430);
    d.body()->addWidget(l);
    d.body()->addSpacing(8);
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(12);
    auto *title = new QLineEdit(name->isEmpty() ? "Untitled auto playlist" : *name);
    title->selectAll();
    form->addRow("Name:", title);
    const auto combo = [&](const QString &text, const QString &key, const QStringList &offers) {
        auto *c = new QComboBox;
        typeInto(c);
        c->addItems(offers);
        c->setCurrentText((*rules)[key].toString());
        form->addRow(text, c);
        return c;
    };
    auto *genre = combo("Genre contains:", "genre", values(&Track::genre));
    auto *artist = combo("Artist contains:", "artist", values(&Track::artist));
    auto *album = combo("Album contains:", "album", values(&Track::album));
    const auto choice = [&](const QString &text, const QList<QPair<QString, QVariant>> &options, const QVariant &now) {
        auto *c = new QComboBox;
        for (const auto &[a, b] : options)
            c->addItem(a, b);
        c->setCurrentIndex(qMax(0, c->findData(now)));
        form->addRow(text, c);
        return c;
    };
    auto *stars = choice("My rating:", {{"Any", 0}, {"1 star or more", 1}, {"2 stars or more", 2}, {"3 stars or more", 3}, {"4 stars or more", 4}, {"5 stars", 5}}, (*rules)["stars"].toInt());
    auto *days = choice("Added to the library:", {{"Any time", 0}, {"In the last 7 days", 7}, {"In the last 30 days", 30}, {"In the last 6 months", 183}, {"In the last year", 365}}, (*rules)["days"].toInt());
    auto *order = choice("Order:", {{"Artist and album", ""}, {"Most played first", "most"}, {"Newest first", "new"}, {"Random", "random"}}, (*rules)["order"].toString());
    auto *limit = choice("Number of songs:", {{"All", 0}, {"At most 10", 10}, {"At most 25", 25}, {"At most 50", 50}, {"At most 100", 100}}, (*rules)["limit"].toInt());
    d.body()->addLayout(form);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0 || title->text().trimmed().isEmpty())
        return false;
    *name = title->text().trimmed();
    *rules = {{"genre", genre->currentText().trimmed()}, {"artist", artist->currentText().trimmed()}, {"album", album->currentText().trimmed()}, {"stars", stars->currentData().toInt()}, {"days", days->currentData().toInt()}, {"order", order->currentData().toString()}, {"limit", limit->currentData().toInt()}};
    return true;
}

bool showOptions(QWidget *parent, const std::function<void(const QString &)> &manage)
{
    Dialog d(parent, "Options");
    d.setMinimumWidth(460);
    auto g = App::config("Player");
    const auto check = [&](const QString &text, const QString &key, bool on) {
        auto *c = new QCheckBox(text);
        c->setChecked(g.readEntry(key, on));
        d.body()->addWidget(c);
        return QPair(key, c);
    };
    d.body()->addWidget(new Heading("Player"));
    QList<QPair<QString, QCheckBox *>> l;
    l << check("Keep the screen on while a video plays", "Awake", true);
    l << check("Bring back the list of the last time at the start", "KeepList", true);
    l << check("Show Now Playing when a file is opened", "NowOnOpen", true);
    d.body()->addSpacing(8);
    d.body()->addWidget(new Heading("Library"));
    d.body()->addWidget(label("The library shows what is in the folders of your Music, Videos and Pictures libraries."));
    auto *row = new QHBoxLayout;
    for (const QString name : {"Music", "Videos", "Pictures"}) {
        auto *b = new QPushButton(name + "...");
        QObject::connect(b, &QPushButton::clicked, &d, [manage, name] { manage(name); });
        row->addWidget(b);
    }
    row->addStretch(1);
    d.body()->addLayout(row);
    d.body()->addSpacing(8);
    d.body()->addWidget(new Heading("Privacy"));
    l << check("Count how often songs are played", "Count", true);
    auto *clear = new QPushButton("Clear history");
    QObject::connect(clear, &QPushButton::clicked, &d, [clear] {
        Library::self()->clearHistory();
        clear->setEnabled(false);
    });
    auto *row2 = new QHBoxLayout;
    row2->addWidget(clear);
    row2->addStretch(1);
    d.body()->addLayout(row2);
    d.addButton("OK", true);
    d.addButton("Cancel");
    if (d.choose() != 0)
        return false;
    for (const auto &[key, c] : std::as_const(l))
        g.writeEntry(key, c->isChecked());
    g.syncNow();
    return true;
}
