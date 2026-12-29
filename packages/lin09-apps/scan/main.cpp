// SPDX-License-Identifier: GPL-2.0-or-later
// Scan: the window "New Scan", and what happens to the pages afterwards
#include "dialogs.h"
#include "preview.h"
#include "window.h"
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCommandLineParser>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QImageWriter>
#include <QListWidget>
#include <QPainter>
#include <QPdfWriter>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <ksanecore/interface.h>
#include <ksanecore/option.h>

using namespace Lin09;
using KSaneCore::Interface;
using KSaneCore::Option;

struct Scanner {
    QString device, name;
};

struct FileType {
    const char *name, *ending;
};
static constexpr FileType types[] = {{"JPG (JPEG image)", "jpg"}, {"PNG (PNG image)", "png"}, {"TIF (TIFF image)", "tif"}, {"BMP (Bitmap image)", "bmp"}, {"PDF (document)", "pdf"}};

/// The names of the drivers in words that everybody knows
static QString plain(const QString &value)
{
    static const QList<std::pair<QString, QString>> names{{"flatbed", "Flatbed"}, {"(adf|feeder).*(duplex|both)|duplex", "Feeder (both sides)"}, {"adf.*back", "Feeder (back side)"}, {"adf|feeder|automatic", "Feeder"},
                                                          {"transparen|tpu|film|slide|negative", "Film"}, {"colou?r", "Color"}, {"gr[ae]y", "Grayscale"}, {"line ?art|black|binary|bw|1 ?bit", "Black and white"}, {"halftone", "Black and white (dots)"}};
    for (const auto &[key, name] : names)
        if (QRegularExpression(key, QRegularExpression::CaseInsensitiveOption).match(value).hasMatch())
            return name;
    return value;
}

/// Pages, their name and their place: the last step of a scan
class SaveWindow : public Dialog
{
    Q_OBJECT
public:
    SaveWindow(QWidget *parent, const QList<QImage> &pages, const QString &ending)
        : Dialog(parent, "Save Scan"), m_pages(new QListWidget), m_name(new QLineEdit), m_place(new QLabel), m_open(new QCheckBox("Open it when it is saved")), m_ending(ending)
    {
        m_folder = App::config().readEntry("Folder", QStandardPaths::writableLocation(ending == "pdf" ? QStandardPaths::DocumentsLocation : QStandardPaths::PicturesLocation));
        if (!QDir(m_folder).exists())
            m_folder = QDir::homePath();
        setInstruction(pages.size() == 1 ? "The scan is finished" : QStringLiteral("%1 pages are scanned").arg(pages.size()));
        m_pages->setViewMode(QListView::IconMode);
        m_pages->setIconSize({110, 140});
        m_pages->setResizeMode(QListView::Adjust);
        m_pages->setMovement(QListView::Static);
        m_pages->setSpacing(6);
        m_pages->setMinimumSize(440, 190);
        for (const auto &p : pages) {
            QPixmap box(110, 140);
            box.fill(Qt::transparent);
            QPainter q(&box);
            const auto small = p.scaled(106, 136, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            const QPoint at((110 - small.width()) / 2, (140 - small.height()) / 2);
            q.drawImage(at, small);
            q.setPen(QColor(150, 160, 172));
            q.drawRect(QRect(at, small.size()).adjusted(-1, -1, 0, 0));
            q.end();
            m_pages->addItem(new QListWidgetItem(QIcon(box), QString::number(m_pages->count() + 1)));
        }
        body()->addWidget(m_pages);
        auto *form = new QFormLayout;
        form->setHorizontalSpacing(14);
        m_name->setText(free("Scan " + QDate::currentDate().toString("yyyy-MM-dd")));
        m_name->selectAll();
        form->addRow("Name:", m_name);
        auto *row = new QHBoxLayout;
        auto *browse = new QPushButton("Browse...");
        browse->setAutoDefault(false);
        row->addWidget(m_place, 1);
        row->addWidget(browse);
        form->addRow("Save in:", row);
        m_open->setChecked(App::config().readEntry("Open", true));
        form->addRow("", m_open);
        body()->addLayout(form);
        showPlace();
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto f = QFileDialog::getExistingDirectory(this, "Browse For Folder", m_folder);
            if (!f.isEmpty())
                m_folder = f, showPlace();
        });
        addButton("Save", true);
        addButton("Scan another page");
        addButton("Cancel");
        m_name->setFocus();
    }
    QString file(int page = 0) const
    {
        auto n = m_name->text().trimmed();
        n.replace('/', '-');
        return m_folder + '/' + (n.isEmpty() ? QString("Scan") : n) + (page ? QStringLiteral(" (%1)").arg(page + 1) : QString()) + '.' + m_ending;
    }
    bool openIt() const { return m_open->isChecked(); }
    QString name() const { return m_name->text(); }
    void setName(const QString &n) { m_name->setText(n); }
    void remember() const
    {
        auto c = App::config();
        c.writeEntry("Folder", m_folder);
        c.writeEntry("Open", openIt());
        c.syncNow();
    }

private:
    QString free(const QString &name) const
    {
        QString n = name;
        for (int i = 2; QFile::exists(m_folder + '/' + n + '.' + m_ending); ++i)
            n = QStringLiteral("%1 (%2)").arg(name).arg(i);
        return n;
    }
    void showPlace()
    {
        m_place->setText(QFontMetrics(m_place->font()).elidedText(QDir::toNativeSeparators(m_folder), Qt::ElideMiddle, 280));
        m_place->setToolTip(m_folder);
    }
    QListWidget *m_pages;
    QLineEdit *m_name;
    QLabel *m_place;
    QCheckBox *m_open;
    QString m_folder, m_ending;
};

class Scan : public Window
{
    Q_OBJECT
public:
    Scan(const QString &device, const QString &target, bool any)
        : m_target(target), m_wanted(device), m_any(any)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("New Scan");
        setCloseOnly();
        auto *w = new QWidget;
        auto *all = new QVBoxLayout(w);
        all->setContentsMargins(11, 11, 11, 11);
        all->setSpacing(10);
        auto *top = new QHBoxLayout;
        top->setSpacing(12);
        all->addLayout(top, 1);
        auto *left = new QVBoxLayout;
        left->setSpacing(8);
        top->addLayout(left);
        const auto line = [left] {
            auto *f = new QFrame;
            f->setFrameShape(QFrame::HLine);
            f->setFrameShadow(QFrame::Sunken);
            left->addSpacing(3);
            left->addWidget(f);
            left->addSpacing(3);
        };
        const auto row = [this, left](const QString &name, QWidget *field, QWidget *second = nullptr) {
            auto *l = new QHBoxLayout;
            auto *t = new QLabel(name);
            t->setFixedWidth(104);
            t->setBuddy(field);
            l->addWidget(t);
            l->addWidget(field, 1);
            if (second)
                l->addWidget(second);
            left->addLayout(l);
            return t;
        };
        auto *change = new QPushButton("Change...");
        change->setAutoDefault(false);
        m_name->setFixedWidth(170);
        row("Scanner:", m_name, change)->setFixedWidth(58);
        line();
        m_profile->addItem("Photo (Default)", "photo");
        m_profile->addItem("Documents", "document");
        row("Profile:", m_profile);
        row("Source:", m_source);
        m_paperName = row("Paper size:", m_paper);
        line();
        row("Color format:", m_color);
        for (const auto &t : types)
            m_type->addItem(t.name, t.ending);
        row("File type:", m_type);
        m_dpi->setRange(50, 1200);
        m_dpi->setFixedWidth(76);
        auto *space = new QWidget;
        space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row("Resolution (DPI):", m_dpi, space);
        line();
        for (auto &[name, slider, box] : {std::tuple("Brightness:", m_brightness, m_brightnessBox), std::tuple("Contrast:", m_contrast, m_contrastBox)}) {
            slider->setRange(-100, 100);
            box->setRange(-100, 100);
            box->setButtonSymbols(QAbstractSpinBox::NoButtons);
            box->setFixedWidth(42);
            connect(slider, &QSlider::valueChanged, box, &QSpinBox::setValue);
            connect(box, &QSpinBox::valueChanged, slider, &QSlider::setValue);
            connect(slider, &QSlider::valueChanged, this, [this] { m_preview->setLook(m_brightness->value(), m_contrast->value()); });
            row(name, slider, box);
        }
        left->addStretch(1);
        top->addWidget(m_preview, 1);

        auto *foot = new QHBoxLayout;
        all->addLayout(foot);
        m_bar->setFixedWidth(150);
        m_bar->setTextVisible(false);
        foot->addWidget(m_bar);
        foot->addWidget(m_state, 1);
        b_preview = new QPushButton("Preview"), b_scan = new QPushButton("Scan"), b_cancel = new QPushButton("Cancel");
        for (auto *b : {b_preview, b_scan, b_cancel}) {
            b->setMinimumWidth(76);
            foot->addWidget(b);
        }
        b_scan->setDefault(true);
        setCentralWidget(w);

        connect(change, &QPushButton::clicked, this, [this] { search(true); });
        connect(b_preview, &QPushButton::clicked, this, [this] { begin(true); });
        connect(b_scan, &QPushButton::clicked, this, [this] { begin(false); });
        connect(b_cancel, &QPushButton::clicked, this, &Scan::cancel);
        connect(m_profile, &QComboBox::activated, this, [this] { loadProfile(); });
        connect(m_source, &QComboBox::activated, this, [this] {
            set(Interface::SourceOption, m_source->currentData());
            sourceChanged();
        });
        connect(&m_sane, &Interface::availableDevices, this, &Scan::found);
        connect(&m_sane, &Interface::previewImageReady, this, [this](const QImage &i) { m_preview->setPicture(i); });
        connect(&m_sane, &Interface::scannedImageReady, this, [this](const QImage &i) {
            auto p = adjusted(i, m_brightness->value(), m_contrast->value());
            p.setDotsPerMeterX(qRound(m_dpi->value() / .0254)), p.setDotsPerMeterY(qRound(m_dpi->value() / .0254));
            m_pages << p;
            if (feeder())
                m_state->setText(QStringLiteral("Scanning page %1...").arg(m_pages.size() + 1));
        });
        for (auto s : {&Interface::scanProgress, &Interface::previewProgress})
            connect(&m_sane, s, this, [this](int n) { m_bar->setRange(0, 100), m_bar->setValue(n); });
        connect(&m_sane, &Interface::previewScanFinished, this, [this](Interface::ScanStatus s, const QString &t) { finished(true, s, t); });
        connect(&m_sane, &Interface::scanFinished, this, [this](Interface::ScanStatus s, const QString &t) { finished(false, s, t); });
        connect(&m_sane, &Interface::userMessage, this, [this](Interface::ScanStatus s, const QString &t) {
            if (s == Interface::ErrorGeneral && !m_busy)
                error(this, "Scan", "The scanner reports a problem", t);
        });
        setStartSize({600, 520});
        busy({}, false);
        QTimer::singleShot(0, this, [this] { search(false); });
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        if (m_busy)
            m_sane.stopScan();
        saveProfile();
        Window::closeEvent(e);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape)
            cancel();
        else if (e->key() == Qt::Key_F1)
            help("scan");
        else
            Window::keyPressEvent(e);
    }

private:
    // --- the scanners ---
    void search(bool choose)
    {
        m_choose = choose;
        m_searching = true;
        m_sane.reloadDevicesList(m_any ? Interface::AllDevices : Interface::NoCameraAndVirtualDevices);
        busy("Looking for scanners...", true);
    }
    void found(const QList<KSaneCore::DeviceInformation *> &devices)
    {
        if (!m_searching)
            return;
        m_searching = false;
        busy({}, false);
        m_scanners.clear();
        for (const auto *d : devices)
            m_scanners << Scanner{d->name(), d->model().startsWith(d->vendor()) ? d->model() : d->vendor() + ' ' + d->model()};
        if (m_scanners.isEmpty()) {
            const int b = ask(this, "Scan", "No scanners were detected", "If a scanner is connected, check that it is switched on and that its cable or network works. Then try again. Many printers with a scanner are found through the network by themselves.", {"Try again", "Cancel"}, 0, icon("dialog-warning"));
            if (b == 0)
                search(m_choose);
            else if (m_sane.deviceName().isEmpty() && !m_choose)
                close();
            return;
        }
        const auto last = m_wanted.isEmpty() ? App::config().readEntry("Scanner") : m_wanted;
        int n = 0;
        for (int i = 0; i < m_scanners.size(); ++i)
            if (m_scanners[i].device == last)
                n = i;
        if (m_choose || (m_scanners.size() > 1 && m_scanners[n].device != last)) {
            Dialog d(this, "Select Device");
            d.setInstruction("Which scanner do you want to use?");
            auto *l = new QListWidget;
            l->setIconSize({32, 32});
            for (const auto &s : std::as_const(m_scanners))
                l->addItem(new QListWidgetItem(icon("scanner"), s.name));
            l->setCurrentRow(n);
            l->setMinimumSize(360, 150);
            d.body()->addWidget(l);
            auto *ok = d.addButton("OK", true);
            d.addButton("Cancel");
            connect(l, &QListWidget::itemActivated, ok, &QPushButton::click);
            if (d.choose() != 0) {
                if (m_sane.deviceName().isEmpty() && !m_choose)
                    close();
                return;
            }
            n = qMax(0, l->currentRow());
        }
        open(m_scanners[n]);
    }
    void open(const Scanner &s)
    {
        if (!m_sane.deviceName().isEmpty())
            m_sane.closeDevice();
        busy("Opening the scanner...", true);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        auto r = m_sane.openDevice(s.device);
        if (r == Interface::OpeningDenied) {
            Dialog d(this, "Scan");
            d.setInstruction("The scanner wants a user name and a password");
            auto *form = new QFormLayout;
            auto *name = new QLineEdit, *word = new QLineEdit;
            word->setEchoMode(QLineEdit::Password);
            form->addRow("User name:", name);
            form->addRow("Password:", word);
            d.body()->addLayout(form);
            d.addButton("OK", true);
            d.addButton("Cancel");
            if (d.choose() == 0)
                r = m_sane.openRestrictedDevice(s.device, name->text(), word->text());
        }
        busy({}, false);
        if (r != Interface::OpeningSucceeded) {
            m_name->setText("None");
            enable();
            return error(this, "Scan", s.name + " can't be opened", "Another program may be using it, or it is switched off.");
        }
        m_name->setText(QFontMetrics(m_name->font()).elidedText(s.name, Qt::ElideRight, m_name->width()));
        m_name->setToolTip(s.name);
        auto c = App::config();
        c.writeEntry("Scanner", s.device);
        c.syncNow();
        m_preview->setPicture({});
        m_preview->setPart({0, 0, 1, 1});
        fill(m_source, Interface::SourceOption, "Flatbed");
        fill(m_color, Interface::ScanModeOption, "Color");
        fill(m_paper, Interface::PageSizeOption, {});
        loadProfile();
        sourceChanged();
        enable();
    }

    // --- its options ---
    Option *option(Interface::OptionName n)
    {
        auto *o = m_sane.getOption(n);
        return o && o->state() == Option::StateActive ? o : nullptr;
    }
    void set(Interface::OptionName n, const QVariant &v)
    {
        if (auto *o = option(n); o && v.isValid() && o->value() != v)
            o->setValue(v);
    }
    void fill(QComboBox *box, Interface::OptionName n, const QString &only)
    {
        box->clear();
        auto *o = option(n);
        if (o)
            for (const auto &v : o->valueList()) {
                const auto name = plain(v.toString());
                box->addItem(box->findText(name) < 0 ? name : v.toString(), v);
            }
        if (!box->count() && !only.isEmpty())
            box->addItem(only);
        box->setCurrentIndex(o ? qMax(0, box->findData(o->value())) : 0);
        box->setEnabled(box->count() > 1);
    }
    bool feeder() const { return m_source->currentText().startsWith("Feeder"); }
    void sourceChanged()
    {
        m_paper->setEnabled(feeder() && m_paper->count() > 1);
        m_paperName->setEnabled(m_paper->isEnabled());
        b_preview->setEnabled(!m_busy && !m_sane.deviceName().isEmpty() && !feeder());
        if (feeder())
            m_preview->setPicture({}), m_preview->setPart({0, 0, 1, 1});
        m_preview->setHint(m_sane.deviceName().isEmpty() ? QString() : feeder() ? "The scanner takes the sheets out of the feeder, one after the other." : "Click Preview to see what lies on the scanner.");
        if (auto *o = option(Interface::ResolutionOption)) {
            const auto list = o->valueList();
            m_dpi->setRange(list.isEmpty() ? qMax(50, o->minimumValue().toInt()) : list.first().toInt(), list.isEmpty() ? qMax(75, o->maximumValue().toInt()) : list.last().toInt());
        }
        const auto w = glass(Interface::BottomRightXOption), h = glass(Interface::BottomRightYOption);
        m_preview->setPaper({w, h});
    }
    double glass(Interface::OptionName n)
    {
        auto *o = option(n);
        return o ? o->maximumValue().toDouble() : 0;
    }

    // --- profiles: what was used last for photos, and for documents ---
    void loadProfile()
    {
        const auto kind = m_profile->currentData().toString();
        const bool photo = kind == "photo";
        const auto c = App::config("Profile " + kind);
        const auto pick = [](QComboBox *b, const QString &text) {
            if (const int n = b->findText(text); n >= 0)
                b->setCurrentIndex(n);
        };
        pick(m_color, c.readEntry("Color", photo ? "Color" : "Grayscale"));
        m_type->setCurrentIndex(qMax(0, m_type->findData(c.readEntry("Type", photo ? "jpg" : "pdf"))));
        m_dpi->setValue(c.readEntry("Resolution", 300));
        m_brightness->setValue(c.readEntry("Brightness", 0));
        m_contrast->setValue(c.readEntry("Contrast", 0));
        m_loaded = kind;
    }
    void saveProfile()
    {
        if (m_loaded.isEmpty())
            return;
        auto c = App::config("Profile " + m_loaded);
        c.writeEntry("Color", m_color->currentText());
        c.writeEntry("Type", m_type->currentData().toString());
        c.writeEntry("Resolution", m_dpi->value());
        c.writeEntry("Brightness", m_brightness->value());
        c.writeEntry("Contrast", m_contrast->value());
        c.syncNow();
    }

    // --- at work ---
    void busy(const QString &what, bool on)
    {
        m_busy = on;
        m_state->setText(what);
        m_bar->setVisible(on);
        m_bar->setRange(0, 0);
        enable();
    }
    void enable()
    {
        const bool can = !m_busy && !m_sane.deviceName().isEmpty();
        b_scan->setEnabled(can);
        b_preview->setEnabled(can && !feeder());
    }
    void begin(bool preview)
    {
        saveProfile();
        set(Interface::ScanModeOption, m_color->currentData());
        set(Interface::BitDepthOption, 8);
        if (auto *o = option(Interface::ResolutionOption)) { // the next one that the scanner can do
            const auto list = o->valueList();
            int best = m_dpi->value();
            for (int n = 0; n < list.size(); ++n)
                if (!n || std::abs(list[n].toInt() - m_dpi->value()) < std::abs(best - m_dpi->value()))
                    best = list[n].toInt();
            m_dpi->setValue(best);
            o->setValue(best);
        }
        if (preview) {
            m_sane.setPreviewResolution(75);
            busy("Scanning a preview...", true);
            return m_sane.startPreviewScan();
        }
        if (feeder())
            set(Interface::PageSizeOption, m_paper->currentData());
        else {
            const auto part = m_preview->part();
            const double w = glass(Interface::BottomRightXOption), h = glass(Interface::BottomRightYOption);
            // the far corner first: a driver refuses a frame that is turned inside out
            for (const auto &[n, v] : {std::pair(Interface::TopLeftXOption, 0.), std::pair(Interface::TopLeftYOption, 0.), std::pair(Interface::BottomRightXOption, part.right() * w), std::pair(Interface::BottomRightYOption, part.bottom() * h),
                                       std::pair(Interface::TopLeftXOption, part.left() * w), std::pair(Interface::TopLeftYOption, part.top() * h)})
                set(n, v);
        }
        busy(feeder() ? "Scanning page 1..." : "Scanning...", true);
        m_before = m_pages.size();
        m_sane.startScan();
    }
    void cancel()
    {
        if (m_searching || !m_busy)
            close();
        else {
            m_stopped = true;
            m_state->setText("Stopping...");
            m_sane.stopScan();
        }
    }
    void finished(bool preview, Interface::ScanStatus status, const QString &text)
    {
        busy({}, false);
        const bool stopped = std::exchange(m_stopped, false);
        if (preview || stopped) {
            if (status == Interface::ErrorGeneral && !stopped)
                error(this, "Scan", "The preview did not work", text);
            if (stopped)
                m_pages = m_pages.mid(0, m_before);
            if (m_pages.isEmpty() || preview)
                return;
        }
        // an empty feeder at the end is no problem when there are pages
        if (m_pages.size() == m_before && !stopped) {
            error(this, "Scan", feeder() ? "The scanner found no paper" : "The scan did not work", text);
            if (m_pages.isEmpty())
                return;
        }
        save();
    }

    // --- the finished pages ---
    void save()
    {
        if (!m_target.isEmpty()) { // another program asked for one picture
            const bool ok = m_pages.first().save(m_target);
            m_pages.clear();
            if (!ok)
                return error(this, "Scan", "The picture can't be handed over");
            QCoreApplication::exit(0);
            return;
        }
        const auto ending = m_type->currentData().toString();
        SaveWindow d(this, m_pages, ending);
        if (!m_name_.isEmpty())
            d.setName(m_name_);
        while (true) {
            const int b = d.choose();
            m_name_ = b == 1 ? d.name() : QString();
            if (b == 1)
                return m_state->setText(QStringLiteral("Put the next page on the scanner. Page %1 is next.").arg(m_pages.size() + 1));
            if (b != 0) {
                if (m_pages.size() > 1 && ask(&d, "Scan", QStringLiteral("Do you want to throw away %1 pages?").arg(m_pages.size()), {}, {"Throw away", "Cancel"}, 1) != 0)
                    continue;
                m_pages.clear();
                return;
            }
            const bool pdf = ending == "pdf";
            QStringList files;
            for (int n = 0; n < (pdf ? 1 : m_pages.size()); ++n)
                files << d.file(n);
            QStringList there;
            for (const auto &f : std::as_const(files))
                if (QFile::exists(f))
                    there << QFileInfo(f).fileName();
            if (!there.isEmpty() && ask(&d, "Confirm Save As", there.first() + " already exists", "Do you want to replace it?", {"Yes", "No"}, 1, icon("dialog-warning")) != 0)
                continue;
            QString problem;
            if (pdf)
                problem = writePdf(files.first());
            else
                for (int n = 0; n < m_pages.size() && problem.isEmpty(); ++n) {
                    QImageWriter w(files[n]);
                    w.setQuality(ending == "jpg" ? 92 : -1);
                    if (!w.write(m_pages[n]))
                        problem = w.errorString();
                }
            if (!problem.isEmpty()) {
                error(&d, "Save Scan", QFileInfo(files.first()).fileName() + " can't be saved", problem);
                continue;
            }
            d.remember();
            m_pages.clear();
            m_state->setText(files.size() == 1 ? QFileInfo(files.first()).fileName() + " is saved" : QStringLiteral("%1 pictures are saved").arg(files.size()));
            if (d.openIt())
                files.size() == 1 ? run("xdg-open", files) : run("lin09-explorer", {"--select", files.first()});
            return;
        }
    }
    QString writePdf(const QString &file)
    {
        QSaveFile f(file);
        if (!f.open(QIODevice::WriteOnly))
            return f.errorString();
        {
            QPdfWriter w(&f);
            w.setTitle(QFileInfo(file).completeBaseName());
            w.setCreator("Lin09 Scan");
            QPainter p;
            for (int n = 0; n < m_pages.size(); ++n) {
                const auto &i = m_pages[n];
                const double dpi = i.dotsPerMeterX() * .0254;
                w.setPageLayout(QPageLayout(QPageSize(QSizeF(i.width() / dpi, i.height() / dpi), QPageSize::Inch, {}, QPageSize::ExactMatch), QPageLayout::Portrait, {}));
                w.setResolution(qRound(dpi));
                if (n == 0 ? !p.begin(&w) : !w.newPage())
                    return "The pages can't be written.";
                p.drawImage(QRect(QPoint(), i.size()), i);
            }
        }
        return f.commit() ? QString() : f.errorString();
    }

    Interface m_sane;
    QLabel *m_name = new QLabel("None"), *m_state = new QLabel, *m_paperName;
    QComboBox *m_profile = new QComboBox, *m_source = new QComboBox, *m_paper = new QComboBox, *m_color = new QComboBox, *m_type = new QComboBox;
    QSpinBox *m_dpi = new QSpinBox, *m_brightnessBox = new QSpinBox, *m_contrastBox = new QSpinBox;
    QSlider *m_brightness = new QSlider(Qt::Horizontal), *m_contrast = new QSlider(Qt::Horizontal);
    Preview *m_preview = new Preview;
    QProgressBar *m_bar = new QProgressBar;
    QPushButton *b_preview, *b_scan, *b_cancel;
    QList<Scanner> m_scanners;
    QList<QImage> m_pages;
    QString m_target, m_wanted;
    bool m_any;
    QString m_loaded, m_name_;
    int m_before = 0;
    bool m_busy = false, m_searching = false, m_choose = false, m_stopped = false;
};

int main(int argc, char **argv)
{
    App app(argc, argv, {"scan", "Scan", "Brings paper and pictures into the computer."});
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"device", "The scanner to use", "name"});
    p.addOption({"to", "Writes one page to this file and ends", "file"});
    p.addOption({"all", "Offers cameras and pretended scanners too"});
    p.process(app);
    (new Scan(p.value("device"), p.value("to"), p.isSet("all")))->show();
    const int r = app.exec();
    return p.isSet("to") && !QFile::exists(p.value("to")) ? 1 : r;
}
#include "main.moc"
