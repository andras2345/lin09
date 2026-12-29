// SPDX-License-Identifier: GPL-2.0-or-later
// Ease of Access Center. "kaccess" and KWin do what is chosen here.
#include "pages.h"
#include "propertysheet.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QSpinBox>

using namespace Lin09;

namespace
{
/// The settings on one page. They count when the user presses "Save changes".
class Form : public Sheet
{
public:
    Form(Panel *panel, const QString &title, const QString &text = {}) : Sheet(panel, title, text)
    {
        pane = false;
        body()->setContentsMargins(60, 22, 60, 14);
        const auto [save, cancel] = saveAndCancel(this);
        m_save = save;
        connect(save, &QPushButton::clicked, this, [this, panel] {
            for (const auto &f : std::as_const(m_saves))
                f();
            KSharedConfig::openConfig("kdeglobals")->sync();
            Bus{"org.kde.KWin", "/KWin", true}.call("org.kde.KWin", "reconfigure");
            run("kaccess"); // it reads its settings again, and ends when nothing is turned on
            panel->go("access");
        });
        connect(cancel, &QPushButton::clicked, this, [panel] { panel->go("access"); });
    }
    /// A box with an explanation under it. @p changed gets the new value after it was saved.
    QCheckBox *choice(const QString &text, const QString &why, const QStringList &key, bool usual, std::function<void(bool)> changed = {}, int indent = 0)
    {
        auto *c = new QCheckBox(text);
        const bool was = group(key).readEntry(key.last(), usual);
        c->setChecked(was);
        add(c, 12 + indent);
        if (!why.isEmpty()) {
            auto *l = label(why, 1, "#5a5a5a");
            l->setContentsMargins(20, 0, 0, 4);
            add(l, 12 + indent);
        }
        connect(c, &QCheckBox::toggled, m_save, [this] { m_save->setEnabled(true); });
        m_saves << [c, key, was, changed] {
            if (c->isChecked() == was)
                return;
            write(key, c->isChecked());
            if (changed)
                changed(c->isChecked());
        };
        return c;
    }
    /// An effect of KWin
    QCheckBox *effect(const QString &text, const QString &why, const QString &name, bool usual = false)
    {
        return choice(text, why, {"kwinrc", "Plugins", name + "Enabled"}, usual, [name](bool on) { Bus{"org.kde.KWin", "/Effects", true}.call("org.kde.kwin.Effects", on ? "loadEffect" : "unloadEffect", {name}); });
    }
    /// "Name: [ 5 ] seconds" for a time that is kept in thousandths of a second
    QSpinBox *time(const QString &name, const QStringList &key, int usual, QWidget *with, int indent = 20)
    {
        auto *b = new QSpinBox;
        b->setRange(1, 200);
        b->setSuffix(" tenths of a second");
        const int was = group(key).readEntry(key.last(), usual);
        b->setValue(qRound(was / 100.0));
        row(name, b, with, indent);
        connect(b, &QSpinBox::valueChanged, m_save, [this] { m_save->setEnabled(true); });
        m_saves << [b, key, was] {
            if (b->value() != qRound(was / 100.0))
                write(key, b->value() * 100);
        };
        return b;
    }
    QComboBox *list(const QString &name, const QStringList &texts, int now, QWidget *with, std::function<void(int)> save, int indent = 20)
    {
        auto *b = new QComboBox;
        b->addItems(texts);
        b->setCurrentIndex(now);
        row(name, b, with, indent);
        connect(b, &QComboBox::activated, m_save, [this] { m_save->setEnabled(true); });
        m_saves << [b, now, save] {
            if (b->currentIndex() != now)
                save(b->currentIndex());
        };
        return b;
    }
    void more(const QString &text, const QString &target)
    {
        auto *l = new Lin09::Link(text, nullptr, [this, target] { m_panel->go(target); });
        add(l, 12, Qt::AlignLeft);
        gap(4);
    }
    static KConfigGroup group(const QStringList &key)
    {
        const auto c = KSharedConfig::openConfig(key[0]);
        c->reparseConfiguration();
        return c->group(key[1]);
    }
    static void write(const QStringList &key, const QVariant &value)
    {
        auto g = group(key);
        g.writeEntry(key.last(), value, KConfig::Notify);
        g.config()->syncNow();
    }

    // these are on more than one page
    void narrator()
    {
        choice("Turn on Narrator", "Narrator reads aloud any text on the screen. You will need speakers. It also starts when you sign in.", {"kaccessrc", "ScreenReader", "Enabled"}, false);
    }
    void stickyKeys()
    {
        auto *c = choice("Turn on Sticky Keys", "Press keyboard shortcuts (such as Ctrl+Alt+Del) one key at a time.", {"kaccessrc", "Keyboard", "StickyKeys"}, false);
        for (auto *sub : {choice("Lock a key when it is pressed twice in a row", {}, {"kaccessrc", "Keyboard", "StickyKeysLatch"}, true, {}, 20), choice("Turn off Sticky Keys when two keys are pressed at once", {}, {"kaccessrc", "Keyboard", "StickyKeysAutoOff"}, false, {}, 20),
                          choice("Make a sound when Shift, Ctrl, Alt or the Windows key is locked", {}, {"kaccessrc", "Keyboard", "StickyKeysBeep"}, false, {}, 20)})
            bind(c, sub);
        gap(4);
    }
    void toggleKeys() { choice("Turn on Toggle Keys", "Hear a tone when you press Caps Lock, Num Lock or Scroll Lock.", {"kaccessrc", "Keyboard", "ToggleKeysBeep"}, false); }
    void filterKeys()
    {
        auto *c = choice("Ignore repeated keystrokes", "For hands that shake: a key that is pressed again at once does not count.", {"kaccessrc", "Keyboard", "BounceKeys"}, false);
        time("Time in which a second keystroke is ignored:", {"kaccessrc", "Keyboard", "BounceKeysDelay"}, 500, c);
        c = choice("Ignore brief keystrokes", "A key counts only after it has been held down for a moment.", {"kaccessrc", "Keyboard", "SlowKeys"}, false);
        time("How long to hold a key:", {"kaccessrc", "Keyboard", "SlowKeysDelay"}, 500, c);
        gap(4);
    }
    void mouseKeys()
    {
        auto *c = choice("Turn on Mouse Keys", "Use the numeric keypad to move the mouse around the screen. The key 5 clicks.", {"kaccessrc", "Mouse", "MouseKeys"}, false);
        const auto speed = QStringList{"kaccessrc", "Mouse", "MKMaxSpeed"};
        static const QList<int> steps{10, 20, 30, 60, 100};
        const int now = group(speed).readEntry(speed.last(), 30);
        int at = 0;
        for (int i = 0; i < steps.size(); ++i)
            if (qAbs(steps[i] - now) < qAbs(steps[at] - now))
                at = i;
        list("Speed of the pointer:", {"Very slow", "Slow", "Normal", "Fast", "Very fast"}, at, c, [speed](int i) { write(speed, steps[i]); });
        gap(4);
    }
    void noAnimations()
    {
        const QStringList key{"kdeglobals", "KDE", "AnimationDurationFactor"};
        const bool was = group(key).readEntry(key.last(), 1.0) <= 0;
        auto *c = new QCheckBox("Turn off all unnecessary animations (when possible)");
        c->setChecked(was);
        add(c, 12);
        connect(c, &QCheckBox::toggled, m_save, [this] { m_save->setEnabled(true); });
        m_saves << [c, was, key] {
            if (c->isChecked() == was)
                return;
            write(key, c->isChecked() ? 0.0 : 1.0);
            auto windows = group({"kwinrc", "KDE"}); // the Performance Options can set them apart
            windows.deleteEntry("AnimationDurationFactor", KConfig::Notify);
            windows.config()->syncNow();
        };
    }

private:
    static void bind(QCheckBox *c, QWidget *sub)
    {
        sub->setEnabled(c->isChecked());
        connect(c, &QCheckBox::toggled, sub, &QWidget::setEnabled);
    }
    void row(const QString &name, QWidget *field, QWidget *with, int indent)
    {
        auto *w = new QWidget;
        auto *h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 4);
        h->setSpacing(8);
        auto *l = label(name, 1, {}, false);
        l->setBuddy(field);
        field->setAccessibleName(name);
        h->addWidget(l), h->addWidget(field), h->addStretch(1);
        add(w, 12 + indent);
        if (auto *c = qobject_cast<QCheckBox *>(with))
            bind(c, w);
    }
    QPushButton *m_save;
    QList<std::function<void()>> m_saves;
};
}

PageView *accessPage(Panel *panel, const QString &)
{
    auto *s = new Sheet(panel, "Make your computer easier to use");
    s->tabs = false;
    s->section("Quick access to common tools");
    auto *g = new QGridLayout;
    g->setContentsMargins(8, 2, 0, 2);
    g->setHorizontalSpacing(24);
    g->setVerticalSpacing(10);
    int n = 0;
    const auto tool = [&](const QString &name, const QString &pic, std::function<void()> f) {
        auto *l = new Link(name, nullptr, std::move(f));
        l->wrap = false;
        l->setIcon(icon(pic, "lin09-cat-access"));
        l->setIconSize({32, 32});
        g->addWidget(l, n / 2, n % 2, Qt::AlignLeft);
        ++n;
    };
    tool("Start Magnifier", "org.lin09.magnifier", [] { run("lin09-magnifier"); });
    tool("Start Narrator", "lin09-narrator", [] { run("orca"); });
    tool("Start On-Screen Keyboard", "lin09-screenkeyboard", [] {
        const Bus k{"org.kde.KWin", "/VirtualKeyboard", true};
        k.set("org.kde.kwin.VirtualKeyboard", "enabled", true);
        k.call("org.kde.kwin.VirtualKeyboard", "forceActivate");
    });
    tool("Set up High Contrast", "preferences-desktop-color", [panel] { panel->go("personalization"); });
    s->add(g);
    s->section("Explore all settings");
    s->text("When you select these settings, they will automatically start each time you sign in.");
    s->bigLink("Make the computer easier to see", "Optimize visual display", "video-display", "access/1");
    s->bigLink("Use the computer without a display", "Optimize for blindness", "lin09-narrator", "access/2");
    s->bigLink("Make the mouse easier to use", "Adjust the mouse or other pointing devices", "input-mouse", "access/3");
    s->bigLink("Make the keyboard easier to use", "Adjust the keyboard", "input-keyboard", "access/4");
    s->bigLink("Use text or visual alternatives for sounds", "Set up alternatives for sounds", "audio-speakers", "access/5");
    s->bigLink("Make it easier to focus on tasks", "Adjust settings for reading, typing and animations", "org.lin09.notepad", "access/6");
    s->stretch();
    return s;
}

PageView *accessSeeingPage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Make the computer easier to see", "When you select these tools, they will automatically start each time you sign in.");
    s->section("High Contrast");
    s->more("Choose a High Contrast theme", "personalization");
    s->section("Hear text and descriptions read aloud");
    s->narrator();
    s->section("Make things on the screen larger");
    s->more("Change the size of text and icons", "display");
    s->effect("Zoom with the Windows key and + or -", "The whole screen gets larger where the pointer is. Windows key and 0 shows it as it was.", "zoom", true);
    s->effect("Show the pointer larger when you shake the mouse", {}, "shakecursor", true);
    s->section("Make things on the screen easier to see");
    s->more("Adjust the color and transparency of the window borders", "windowcolor");
    s->more("Fine tune display effects", "effects");
    s->effect("Turn all colors into their opposites", "White becomes black, and black becomes white.", "invert");
    auto *c = s->effect("Change colors that are hard to tell apart", {}, "colorblindnesscorrection");
    const QStringList mode{"kwinrc", "Effect-colorblindnesscorrection", "Mode"};
    s->list("For people who see:", {"Red weakly (protanopia)", "Green weakly (deuteranopia)", "Blue weakly (tritanopia)", "No colors (shades of grey)"}, qBound(0, Form::group(mode).readEntry(mode.last(), 0), 3), c, [mode](int i) {
        Form::write(mode, i);
        Bus{"org.kde.KWin", "/Effects", true}.call("org.kde.kwin.Effects", "reconfigureEffect", {"colorblindnesscorrection"});
    });
    s->noAnimations();
    s->stretch();
    return s;
}

PageView *accessBlindPage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Use the computer without a display", "When you select these tools, they will automatically start each time you sign in.");
    s->section("Hear text read aloud");
    s->narrator();
    auto *l = new Lin09::Link("Set up Text to Speech", nullptr, [] { run("orca", {"--setup"}); });
    s->add(l, 12, Qt::AlignLeft);
    s->section("Adjust time limits and flashing visuals");
    s->noAnimations();
    s->more("How long should messages near the clock stay open?", "notifications");
    s->stretch();
    return s;
}

PageView *accessMousePage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Make the mouse easier to use", "When you select these tools, they will automatically start each time you sign in.");
    s->section("Mouse pointers");
    s->more("Change the color and size of mouse pointers", "mouse/1");
    s->section("Control the mouse with the keyboard");
    s->mouseKeys();
    s->section("Click without pressing a button");
    auto *c = s->effect("Click when the pointer stays in one place", "Hold the pointer still over something to click it.", "dwellclicker");
    s->time("How long to hold still:", {"kwinrc", "Effect-dwellclicker", "DwellTime"}, 500, c);
    s->section("Make it easier to manage windows");
    const QStringList focus{"kwinrc", "Windows", "FocusPolicy"};
    const bool hover = Form::group(focus).readEntry(focus.last(), QString("ClickToFocus")).startsWith("Focus");
    s->list("Activate a window:", {"By clicking it", "By hovering over it with the mouse"}, hover, nullptr, [focus](int i) { Form::write(focus, QString(i ? "FocusFollowsMouse" : "ClickToFocus")); }, 0);
    s->choice("Maximize windows when they are dragged to the top of the screen", {}, {"kwinrc", "Windows", "ElectricBorderMaximize"}, true);
    s->choice("Arrange windows side by side when they are dragged to the edge of the screen", {}, {"kwinrc", "Windows", "ElectricBorderTiling"}, true);
    s->gap(8);
    s->more("Mouse settings", "mouse");
    s->stretch();
    return s;
}

PageView *accessKeyboardPage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Make the keyboard easier to use", "When you select these tools, they will automatically start each time you sign in.");
    s->section("Control the mouse with the keyboard");
    s->mouseKeys();
    s->section("Make it easier to type");
    s->stickyKeys();
    s->toggleKeys();
    s->choice("Show a message when Shift, Ctrl, Alt or a lock key is turned on or off", {}, {"kaccessrc", "Keyboard", "kNotifyModifiers"}, false);
    s->section("Filter Keys");
    s->filterKeys();
    s->more("Keyboard settings", "keyboard");
    s->stretch();
    return s;
}

PageView *accessSoundsPage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Use text or visual alternatives for sounds", "When you select these tools, they will automatically start each time you sign in.");
    s->section("Use visual cues instead of sounds");
    auto *c = s->choice("Turn on visual notifications for sounds (Sound Sentry)", "The screen flashes when a program makes its warning sound.", {"kaccessrc", "Bell", "VisibleBell"}, false);
    const QStringList how{"kaccessrc", "Bell", "VisibleBellInvert"};
    s->list("Choose visual warning:", {"Flash the screen in red", "Flash the colors of the screen"}, Form::group(how).readEntry(how.last(), false), c, [how](int i) { Form::write(how, i == 1); });
    s->time("How long it lasts:", {"kaccessrc", "Bell", "VisibleBellPause"}, 500, c);
    s->section("Sounds of warnings");
    s->choice("Play a sound when a program gives a warning", {}, {"kaccessrc", "Bell", "SystemBell"}, true);
    s->more("Change system sounds", "sound/2");
    s->stretch();
    return s;
}

PageView *accessFocusPage(Panel *panel, const QString &)
{
    auto *s = new Form(panel, "Make it easier to focus on tasks", "When you select these tools, they will automatically start each time you sign in.");
    s->section("Reading");
    s->narrator();
    s->section("Typing");
    s->stickyKeys();
    s->toggleKeys();
    s->filterKeys();
    s->section("Adjust time limits and flashing visuals");
    s->noAnimations();
    s->more("Do not show messages near the clock while you work", "notifications");
    s->stretch();
    return s;
}
