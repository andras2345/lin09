// SPDX-License-Identifier: GPL-2.0-or-later
#include "style.h"
#include "fader.h"
#include "look.h"
#include "passwords.h"
#include "shadow.h"
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSplitterHandle>
#include <QStatusBar>
#include <QTabBar>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>

using namespace Look;

namespace
{
enum Part { Hover, Down, Focus, Default, SubLine, AddLine, Thumb, Widget };

bool on(const QStyleOption *o, QStyle::StateFlag s) { return o->state & s; }

/// Tool bars at the top edge of a window get the light blue gloss
bool topBar(const QWidget *w)
{
    const auto *bar = qobject_cast<const QToolBar *>(w);
    if (!bar)
        return false;
    const auto *win = qobject_cast<const QMainWindow *>(bar->parentWidget());
    return bar->orientation() == Qt::Horizontal && (!win || win->toolBarArea(const_cast<QToolBar *>(bar)) == Qt::TopToolBarArea);
}

QColor glyph(bool enabled) { return enabled ? c(0x3c4652) : c(0xa7abb0); }

constexpr int gutter = 29; // of menus, for icons and check marks

int textWidth(const QFontMetrics &fm, const QString &s) { return fm.size(Qt::TextShowMnemonic | Qt::TextSingleLine, s).width(); }
}

AeroStyle::AeroStyle()
    : QProxyStyle(QStringLiteral("fusion"))
    , m_fader(new Fader(this))
    , m_shadows(new PopupShadows(this))
{
    setObjectName(QStringLiteral("lin09"));
}

// ---- Widgets come and go -------------------------------------------------------------------------------------------

void AeroStyle::polish(QApplication *app)
{
    QProxyStyle::polish(app);
    app->installEventFilter(this);
}

void AeroStyle::unpolish(QApplication *app)
{
    app->removeEventFilter(this);
    QProxyStyle::unpolish(app);
}

void AeroStyle::polish(QWidget *w)
{
    QProxyStyle::polish(w);
    if (qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QLineEdit *>(w) || qobject_cast<QScrollBar *>(w) || qobject_cast<QSlider *>(w)
        || qobject_cast<QTabBar *>(w) || qobject_cast<QHeaderView *>(w) || qobject_cast<QGroupBox *>(w) || qobject_cast<QSplitterHandle *>(w) || qobject_cast<QTextEdit *>(w) || w->inherits("QPlainTextEdit"))
        w->setAttribute(Qt::WA_Hover);
    const auto *view = qobject_cast<QAbstractItemView *>(w);
    if ((view && !w->inherits("QComboBoxListView")) || w->inherits("KItemListContainer")) {
        // selected entries are light blue here, so their text stays dark
        QPalette pal;
        const QPalette all = QApplication::palette(w);
        for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            pal.setColor(g, QPalette::HighlightedText, all.color(g, QPalette::Text));
            pal.setColor(g, QPalette::Highlight, all.color(QPalette::Window).lightness() < 110 ? QColor(0x2f, 0x55, 0x80) : QColor(0xcb, 0xe2, 0xfd));
        }
        w->setPalette(pal);
        if (auto *area = qobject_cast<QAbstractScrollArea *>(w))
            area->viewport()->setAttribute(Qt::WA_Hover);
    }
    if (PopupShadows::wants(w))
        m_shadows->add(w);
}

void AeroStyle::unpolish(QWidget *w)
{
    w->removeEventFilter(m_shadows);
    QProxyStyle::unpolish(w);
}

bool AeroStyle::eventFilter(QObject *o, QEvent *e)
{
    const auto show = [this](bool yes) {
        if (m_underline == yes)
            return;
        m_underline = yes;
        if (QWidget *win = QApplication::activeWindow()) {
            const auto list = win->findChildren<QWidget *>();
            for (QWidget *w : list)
                if (w->isVisible() && (qobject_cast<QAbstractButton *>(w) || qobject_cast<QMenuBar *>(w) || qobject_cast<QTabBar *>(w) || qobject_cast<QGroupBox *>(w) || w->inherits("QLabel")))
                    w->update();
        }
    };
    switch (e->type()) {
    case QEvent::KeyPress:
        if (static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt)
            show(true);
        break;
    case QEvent::KeyRelease:
        if (static_cast<QKeyEvent *>(e)->key() == Qt::Key_Alt)
            show(false);
        break;
    case QEvent::ApplicationDeactivate:
        show(false);
        break;
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
        if (auto *b = qobject_cast<QPushButton *>(o)) // the one that Enter presses glows only in the active window
            b->update();
        break;
    case QEvent::Show:
        if (Passwords::here() && o->isWidgetType())
            Passwords::dress(static_cast<QWidget *>(o));
        break;
    default:
        break;
    }
    return QProxyStyle::eventFilter(o, e);
}

// ---- Sizes and habits ----------------------------------------------------------------------------------------------

int AeroStyle::pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const
{
    switch (m) {
    case PM_ButtonMargin: return 6;
    case PM_ButtonDefaultIndicator:
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical: return 0;
    case PM_MenuButtonIndicator: return 15;
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight: return 13;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing: return 6;
    case PM_DefaultFrameWidth: return qobject_cast<const QMenu *>(w) ? 2 : 1;
    case PM_ComboBoxFrameWidth: return 2;
    case PM_SpinBoxFrameWidth: return 2;
    case PM_ScrollBarExtent: return 17;
    case PM_ScrollBarSliderMin: return 28;
    case PM_ScrollView_ScrollBarSpacing: return 0;
    case PM_ScrollView_ScrollBarOverlap: return 0;
    case PM_SliderThickness: return 22;
    case PM_SliderControlThickness: return 21;
    case PM_SliderLength: return 11;
    case PM_SliderTickmarkOffset: return 3;
    case PM_MenuPanelWidth: return 2;
    case PM_MenuHMargin:
    case PM_MenuVMargin: return 1;
    case PM_MenuBarPanelWidth:
    case PM_MenuBarHMargin:
    case PM_MenuBarVMargin: return 0;
    case PM_MenuBarItemSpacing: return 1;
    case PM_SubMenuOverlap: return -3;
    case PM_MenuScrollerHeight: return 18;
    case PM_MenuTearoffHeight: return 9;
    case PM_ToolBarFrameWidth: return 0;
    case PM_ToolBarHandleExtent: return 9;
    case PM_ToolBarItemMargin: return 3;
    case PM_ToolBarItemSpacing: return 2;
    case PM_ToolBarSeparatorExtent: return 8;
    case PM_ToolBarExtensionExtent: return 16;
    case PM_ToolBarIconSize: return 22;
    case PM_SmallIconSize:
    case PM_ButtonIconSize:
    case PM_ListViewIconSize: return 16;
    case PM_TabBarIconSize: return 16;
    case PM_TabBarTabHSpace: return 18;
    case PM_TabBarTabVSpace: return 8;
    case PM_TabBarTabOverlap: return 1;
    case PM_TabBarBaseOverlap: return 2;
    case PM_TabBarBaseHeight: return 2;
    case PM_TabBarTabShiftHorizontal: return 0;
    case PM_TabBarTabShiftVertical: return 0;
    case PM_HeaderMargin: return 5;
    case PM_HeaderGripMargin: return 4;
    case PM_HeaderMarkSize: return 9;
    case PM_TreeViewIndentation: return 18;
    case PM_ToolTipLabelFrameWidth: return 4;
    case PM_SplitterWidth: return 5;
    case PM_DockWidgetSeparatorExtent: return 5;
    case PM_DockWidgetTitleMargin: return 5;
    case PM_FocusFrameHMargin:
    case PM_FocusFrameVMargin: return 2;
    case PM_LayoutLeftMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutTopMargin:
    case PM_LayoutBottomMargin: return 10;
    case PM_LayoutHorizontalSpacing: return 7;
    case PM_LayoutVerticalSpacing: return 7;
    case PM_ProgressBarChunkWidth: return 1;
    default: return QProxyStyle::pixelMetric(m, o, w);
    }
}

int AeroStyle::styleHint(StyleHint h, const QStyleOption *o, const QWidget *w, QStyleHintReturn *r) const
{
    switch (h) {
    case SH_UnderlineShortcut: return m_underline || qApp->property("lin09Underline").toBool(); // the setup always shows them
    case SH_EtchDisabledText:
    case SH_DitherDisabledText: return 0;
    case SH_Menu_MouseTracking:
    case SH_MenuBar_MouseTracking:
    case SH_ComboBox_ListMouseTracking: return 1;
    case SH_ComboBox_Popup: return 0;
    case SH_ComboBox_PopupFrameStyle: return QFrame::Box | QFrame::Plain;
    case SH_Menu_SubMenuPopupDelay: return 160;
    case SH_Menu_SloppySubMenus:
    case SH_Menu_SupportsSections: return 1;
    case SH_Menu_FlashTriggeredItem: return 0;
    case SH_ItemView_ShowDecorationSelected: return 1;
    case SH_ItemView_ArrowKeysNavigateIntoChildren: return 1;
    case SH_TabBar_Alignment: return Qt::AlignLeft;
    case SH_DialogButtonLayout: return QDialogButtonBox::WinLayout;
    case SH_DialogButtonBox_ButtonsHaveIcons: return 0;
    case SH_FormLayoutLabelAlignment: return Qt::AlignLeft | Qt::AlignVCenter;
    case SH_FormLayoutFormAlignment: return Qt::AlignLeft | Qt::AlignTop;
    case SH_FormLayoutFieldGrowthPolicy: return QFormLayout::AllNonFixedFieldsGrow;
    case SH_GroupBox_TextLabelVerticalAlignment: return Qt::AlignVCenter;
    case SH_ScrollView_FrameOnlyAroundContents: return 0;
    case SH_ScrollBar_Transient: return 0;
    case SH_ToolTipLabel_Opacity: return 255;
    case SH_ToolBar_Movable: return 0;
    case SH_ToolButton_PopupDelay: return 500;
    case SH_Slider_SnapToValue: return 1;
    case SH_RichText_FullWidthSelection: return 0;
    case SH_ProgressDialog_CenterCancelButton: return 0;
    case SH_MessageBox_CenterButtons: return 0;
    case SH_LineEdit_PasswordCharacter: return 0x25cf;
    case SH_TitleBar_NoBorder: return 1;
    default: return QProxyStyle::styleHint(h, o, w, r);
    }
}

QSize AeroStyle::sizeFromContents(ContentsType t, const QStyleOption *o, const QSize &s, const QWidget *w) const
{
    switch (t) {
    case CT_PushButton: {
        QSize z = s + QSize(20, 10);
        if (const auto *b = qstyleoption_cast<const QStyleOptionButton *>(o)) {
            if (b->features & QStyleOptionButton::HasMenu)
                z.rwidth() += 8;
            if (!b->text.isEmpty())
                z.setWidth(qMax(z.width(), 76));
            else
                z.setWidth(qMax(s.width() + 10, 26));
        }
        z.setHeight(qMax(z.height(), 26));
        return z;
    }
    case CT_ToolButton: {
        const auto *b = qstyleoption_cast<const QStyleOptionToolButton *>(o);
        QSize z = s + QSize(10, 8);
        if (b && (b->features & QStyleOptionToolButton::HasMenu) && !(b->features & QStyleOptionToolButton::MenuButtonPopup))
            z.rwidth() += b->toolButtonStyle == Qt::ToolButtonIconOnly ? 9 : 11;
        return z; // the arrow of a split button was added by the widget
    }
    case CT_ComboBox: {
        const auto *b = qstyleoption_cast<const QStyleOptionComboBox *>(o);
        return QSize(s.width() + 8 + 20 + (b && b->editable ? 0 : 6), qMax(s.height() + 8, 25));
    }
    case CT_LineEdit: return QSize(s.width() + 4, qMax(s.height() + 6, 25));
    case CT_SpinBox: return QSize(s.width() + 6 + 18, qMax(s.height() + 6, 25));
    case CT_CheckBox:
    case CT_RadioButton: return QSize(s.width() + 13 + 8, qMax(s.height() + 2, 20));
    case CT_GroupBox: return QProxyStyle::sizeFromContents(t, o, s, w);
    case CT_ItemViewItem: {
        QSize z = QProxyStyle::sizeFromContents(t, o, s, w);
        return QSize(z.width() + 2, qMax(z.height() + 3, 22));
    }
    case CT_HeaderSection: {
        QSize z = QProxyStyle::sizeFromContents(t, o, s, w);
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o);
        if (h && h->orientation == Qt::Horizontal)
            z = QSize(z.width() + 6, qMax(z.height() + 2, 25));
        return z;
    }
    case CT_MenuBarItem: return s + QSize(14, 6);
    case CT_MenuItem: {
        const auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
        if (!m)
            break;
        if (m->menuItemType == QStyleOptionMenuItem::Separator) {
            if (m->text.isEmpty())
                return QSize(10, 7);
            QFont f = m->font;
            f.setBold(true);
            return QSize(textWidth(QFontMetrics(f), m->text) + 24, QFontMetrics(f).height() + 9);
        }
        const QFontMetrics fm(m->font);
        const qsizetype tab = m->text.indexOf(QLatin1Char('\t'));
        int width = gutter + 6 + textWidth(fm, tab >= 0 ? m->text.left(tab) : m->text) + 24;
        if (tab >= 0 || m->reservedShortcutWidth > 0)
            width += qMax(m->reservedShortcutWidth, tab >= 0 ? textWidth(fm, m->text.mid(tab + 1)) : 0) + 14;
        return QSize(qMax(width, 110), qMax(23, fm.height() + 7));
    }
    case CT_TabBarTab: return QSize(s.width(), qMax(s.height(), 25));
    case CT_ProgressBar: return on(o, State_Horizontal) ? QSize(qMax(s.width(), 60), 20) : QSize(20, qMax(s.height(), 60));
    case CT_Slider: return s;
    default: break;
    }
    return QProxyStyle::sizeFromContents(t, o, s, w);
}

QRect AeroStyle::subElementRect(SubElement e, const QStyleOption *o, const QWidget *w) const
{
    const QRect r = o->rect;
    switch (e) {
    case SE_PushButtonContents: return r.adjusted(4, 3, -4, -3);
    case SE_PushButtonFocusRect: return r.adjusted(3, 3, -3, -3);
    case SE_LineEditContents: return r.adjusted(4, 1, -4, -1);
    case SE_HeaderArrow: return visualRect(o->direction, r, QRect(r.center().x() - 4, r.y() + 1, 9, 6));
    case SE_HeaderLabel: return r.adjusted(5, 2, -4, 0);
    case SE_CheckBoxFocusRect:
    case SE_RadioButtonFocusRect: return QProxyStyle::subElementRect(e == SE_CheckBoxFocusRect ? SE_CheckBoxContents : SE_RadioButtonContents, o, w).adjusted(-2, 0, 2, 0) & r;
    case SE_ProgressBarGroove:
    case SE_ProgressBarContents:
    case SE_ProgressBarLabel: return r;
    default: return QProxyStyle::subElementRect(e, o, w);
    }
}

QRect AeroStyle::subControlRect(ComplexControl cc, const QStyleOptionComplex *o, SubControl s, const QWidget *w) const
{
    const QRect r = o->rect;
    switch (cc) {
    case CC_ComboBox: {
        const auto *b = qstyleoption_cast<const QStyleOptionComboBox *>(o);
        if (!b)
            break;
        switch (s) {
        case SC_ComboBoxFrame: return r;
        case SC_ComboBoxArrow: return visualRect(o->direction, r, QRect(r.right() - 17, r.y(), 18, r.height()));
        case SC_ComboBoxEditField: return visualRect(o->direction, r, b->editable ? r.adjusted(b->frame ? 2 : 0, 2, -18, -2) : r.adjusted(5, 2, -19, -2));
        case SC_ComboBoxListBoxPopup: return r;
        default: break;
        }
        break;
    }
    case CC_SpinBox: {
        const auto *b = qstyleoption_cast<const QStyleOptionSpinBox *>(o);
        if (!b)
            break;
        const bool buttons = b->buttonSymbols != QAbstractSpinBox::NoButtons;
        const int f = b->frame ? 1 : 0, half = (r.height() - 2 * f) / 2, bw = 17;
        switch (s) {
        case SC_SpinBoxFrame: return r;
        case SC_SpinBoxUp: return buttons ? visualRect(o->direction, r, QRect(r.right() - f - bw + 1, r.y() + f, bw, half)) : QRect();
        case SC_SpinBoxDown: return buttons ? visualRect(o->direction, r, QRect(r.right() - f - bw + 1, r.y() + f + half, bw, r.height() - 2 * f - half)) : QRect();
        case SC_SpinBoxEditField: return visualRect(o->direction, r, r.adjusted(f + 2, f, buttons ? -f - bw - 1 : -f - 2, -f));
        default: break;
        }
        break;
    }
    case CC_Slider: {
        const auto *b = qstyleoption_cast<const QStyleOptionSlider *>(o);
        if (!b)
            break;
        const bool flat = b->orientation == Qt::Horizontal;
        const int len = 11, thick = 21, across = flat ? r.height() : r.width();
        int off = (across - thick) / 2;
        if (b->tickPosition == QSlider::TicksAbove)
            off = across - thick;
        else if (b->tickPosition == QSlider::TicksBelow)
            off = 0;
        off = qMax(0, off);
        if (s == SC_SliderGroove)
            return flat ? QRect(r.x(), r.y() + off, r.width(), thick) : QRect(r.x() + off, r.y(), thick, r.height());
        if (s == SC_SliderHandle) {
            const int pos = sliderPositionFromValue(b->minimum, b->maximum, b->sliderPosition, (flat ? r.width() : r.height()) - len, b->upsideDown);
            return flat ? visualRect(Qt::LeftToRight, r, QRect(r.x() + pos, r.y() + off, len, thick)) : QRect(r.x() + off, r.y() + pos, thick, len);
        }
        break;
    }
    case CC_GroupBox: {
        const auto *b = qstyleoption_cast<const QStyleOptionGroupBox *>(o);
        if (!b)
            break;
        const bool label = !b->text.isEmpty() || (b->subControls & SC_GroupBoxCheckBox), box = b->subControls & SC_GroupBoxCheckBox;
        const int th = label ? qMax(b->fontMetrics.height(), box ? 15 : 0) : 0;
        const int x = r.x() + 9, tw = b->text.isEmpty() ? 0 : textWidth(b->fontMetrics, b->text) + 4;
        switch (s) {
        case SC_GroupBoxFrame: return r.adjusted(0, th / 2, 0, 0);
        case SC_GroupBoxContents: return b->features & QStyleOptionFrame::Flat ? r.adjusted(0, th, 0, 0) : r.adjusted(2, qMax(3, th), -2, -2);
        case SC_GroupBoxCheckBox: return visualRect(o->direction, r, QRect(x, r.y() + (th - 13) / 2, 13, 13));
        case SC_GroupBoxLabel: return visualRect(o->direction, r, QRect(x + (box ? 17 : 0), r.y(), qMin(tw, r.width() - 20), th));
        default: break;
        }
        break;
    }
    case CC_ToolButton: {
        const auto *b = qstyleoption_cast<const QStyleOptionToolButton *>(o);
        if (b && (b->features & QStyleOptionToolButton::MenuButtonPopup)) {
            const int a = pixelMetric(PM_MenuButtonIndicator, o, w);
            if (s == SC_ToolButton)
                return visualRect(o->direction, r, r.adjusted(0, 0, -a, 0));
            if (s == SC_ToolButtonMenu)
                return visualRect(o->direction, r, QRect(r.right() - a + 1, r.y(), a, r.height()));
        }
        return r;
    }
    default: break;
    }
    return QProxyStyle::subControlRect(cc, o, s, w);
}

// ---- Simple parts --------------------------------------------------------------------------------------------------

void AeroStyle::drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    take(o);
    const QRect r = o->rect;
    const bool enabled = on(o, State_Enabled), hover = enabled && on(o, State_MouseOver), sunken = enabled && on(o, State_Sunken);
    switch (e) {
    case PE_FrameFocusRect: {
        const auto *f = qstyleoption_cast<const QStyleOptionFocusRect *>(o);
        if (!on(o, State_KeyboardFocusChange) && f)
            return; // as in Windows: only when the keyboard is used
        p->save();
        p->setRenderHint(QPainter::Antialiasing, false);
        QPen pen(c(0x5b6470), 1, Qt::CustomDashLine);
        pen.setDashPattern({1, 1});
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {
        const int side = qMin(13, qMin(r.width(), r.height()));
        const QRectF b(r.x() + (r.width() - side) / 2, r.y() + (r.height() - side) / 2, side, side);
        const qreal h = m_fader->value(w && e == PE_IndicatorCheckBox ? w : nullptr, Hover, hover ? 1 : 0), d = m_fader->value(w && e == PE_IndicatorCheckBox ? w : nullptr, Down, sunken ? 1 : 0, 60, 200);
        const auto pick = [&](QRgb n, QRgb hh, QRgb dd) { return enabled ? mix(mix(c(n), c(hh), h), c(dd), d) : c(0xe6e6e6); };
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(enabled ? mix(mix(c(0x8e8f8f), c(0x3c7fb1), h), c(0x2c628b), d) : c(0xb1b1b1));
        p->setBrush(enabled ? mix(mix(c(0xf4f4f4), c(0xdef9fa), h), c(0xc2e4f6), d) : c(0xf4f4f4));
        p->drawRect(b.adjusted(.5, .5, -.5, -.5));
        const QRectF i = b.adjusted(2.5, 2.5, -2.5, -2.5);
        QLinearGradient line(i.topLeft(), i.bottomRight()), fill(i.topLeft(), i.bottomRight());
        line.setColorAt(0, pick(0xaeb3b9, 0x79c6f9, 0x54a6d5));
        line.setColorAt(1, pick(0xe9e9ea, 0xc6e9fc, 0x5eb5e4));
        fill.setColorAt(0, pick(0xcbcfd5, 0xb1dffd, 0x7fbadc));
        fill.setColorAt(1, pick(0xf6f6f6, 0xe9f7fe, 0xd6edfa));
        p->setPen(QPen(QBrush(line), 1));
        p->setBrush(fill);
        p->drawRect(i);
        if (on(o, State_NoChange)) {
            QLinearGradient g(i.topLeft(), i.bottomRight());
            g.setColorAt(0, enabled ? c(0x7bc3ea) : c(0xc8ccd0));
            g.setColorAt(1, enabled ? c(0x1a6fae) : c(0xa7abb0));
            p->setPen(enabled ? c(0x1d5f92) : c(0xa7abb0));
            p->setBrush(g);
            p->drawRect(i.adjusted(1, 1, -1, -1));
        } else if (on(o, State_On)) {
            check(p, b, enabled ? c(0x2f3f8a) : c(0xa7abb0));
        }
        p->restore();
        return;
    }
    case PE_IndicatorRadioButton: {
        const qreal side = qMin(13, qMin(r.width(), r.height()));
        const QRectF b(r.x() + (r.width() - side) / 2, r.y() + (r.height() - side) / 2, side, side);
        const qreal h = m_fader->value(w, Hover, hover ? 1 : 0), d = m_fader->value(w, Down, sunken ? 1 : 0, 60, 200);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(enabled ? mix(mix(c(0x8e8f8f), c(0x3c7fb1), h), c(0x2c628b), d) : c(0xb1b1b1));
        p->setBrush(enabled ? mix(mix(c(0xf4f4f4), c(0xdef9fa), h), c(0xc2e4f6), d) : c(0xf4f4f4));
        p->drawEllipse(b.adjusted(.5, .5, -.5, -.5));
        const QRectF i = b.adjusted(2.5, 2.5, -2.5, -2.5);
        QLinearGradient line(i.topLeft(), i.bottomRight()), fill(i.topLeft(), i.bottomRight());
        const auto pick = [&](QRgb n, QRgb hh, QRgb dd) { return enabled ? mix(mix(c(n), c(hh), h), c(dd), d) : c(0xe6e6e6); };
        line.setColorAt(0, pick(0xaeb3b9, 0x79c6f9, 0x54a6d5));
        line.setColorAt(1, pick(0xe9e9ea, 0xc6e9fc, 0x5eb5e4));
        fill.setColorAt(0, pick(0xcbcfd5, 0xb1dffd, 0x7fbadc));
        fill.setColorAt(1, pick(0xf6f6f6, 0xe9f7fe, 0xd6edfa));
        p->setPen(QPen(QBrush(line), 1));
        p->setBrush(fill);
        p->drawEllipse(i);
        if (on(o, State_On)) {
            const QRectF dot = b.adjusted(3, 3, -3, -3);
            QRadialGradient g(dot.center() - QPointF(1, 1.4), dot.width() * .75);
            g.setColorAt(0, enabled ? c(0xe3f7ff) : c(0xd8dadc));
            g.setColorAt(.35, enabled ? c(0x4cb8ec) : c(0xc0c4c8));
            g.setColorAt(1, enabled ? c(0x0b4d7c) : c(0x9ba0a5));
            p->setPen(QPen(enabled ? c(0x0b4166) : c(0xa7abb0), .8));
            p->setBrush(g);
            p->drawEllipse(dot);
        }
        p->restore();
        return;
    }
    case PE_FrameLineEdit:
    case PE_PanelLineEdit: {
        const auto *f = qstyleoption_cast<const QStyleOptionFrame *>(o);
        const QBrush base = o->palette.brush(QPalette::Base);
        if (f && f->lineWidth <= 0) {
            if (e == PE_PanelLineEdit)
                p->fillRect(r, base);
            return;
        }
        const qreal h = m_fader->value(w, Hover, hover && !on(o, State_ReadOnly) ? 1 : 0), fo = m_fader->value(w, Focus, enabled && on(o, State_HasFocus) ? 1 : 0, 160, 260);
        editFrame(p, r, h, fo, enabled, e == PE_PanelLineEdit ? base : QBrush(Qt::NoBrush));
        return;
    }
    case PE_Frame: {
        const auto *f = qstyleoption_cast<const QStyleOptionFrame *>(o);
        if (f && f->lineWidth <= 0)
            return;
        p->save();
        p->setBrush(Qt::NoBrush);
        p->setPen(enabled ? c(0x9aa1ab) : c(0xc3c7cb));
        p->setRenderHint(QPainter::Antialiasing, false);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_FrameGroupBox: {
        const auto *f = qstyleoption_cast<const QStyleOptionFrame *>(o);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (f && (f->features & QStyleOptionFrame::Flat)) {
            QLinearGradient g(r.topLeft(), r.topRight());
            g.setColorAt(0, c(0xc6d2e0));
            g.setColorAt(1, c(0xc6d2e0, 0));
            p->fillRect(QRectF(r.x(), r.y() + .0, r.width(), 1), g);
        } else {
            p->setBrush(Qt::NoBrush);
            p->setPen(light(.9));
            p->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -.5, -.5), 3, 3);
            p->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 2.5, 2.5);
            p->setPen(c(0xc9d3dc));
            p->drawRoundedRect(QRectF(r).adjusted(.5, .5, -1.5, -1.5), 3, 3);
        }
        p->restore();
        return;
    }
    case PE_PanelButtonCommand: {
        auto b = QStyleOptionButton();
        if (const auto *x = qstyleoption_cast<const QStyleOptionButton *>(o))
            b = *x;
        else
            static_cast<QStyleOption &>(b) = *o;
        drawPushButton(&b, p, w);
        return;
    }
    case PE_PanelButtonTool:
    case PE_PanelButtonBevel: {
        const bool flat = on(o, State_AutoRaise), checked = on(o, State_On);
        const qreal h = m_fader->value(w, Hover, hover ? 1 : 0), d = m_fader->value(w, Down, sunken ? 1 : 0, 50, 220), k = checked ? 1 : 0;
        if (flat) {
            const qreal a = qMax(h, qMax(d, k));
            if (a <= 0)
                return;
            p->save();
            p->setOpacity(p->opacity() * a);
            paint(p, r, mix(toolHot(), toolDown(), qMax(d, k * (1 - h * .4))), {}, qMax(d, k));
            p->restore();
        } else {
            paint(p, r, enabled ? mix(mix(normal(), hot(), h), down(), qMax(d, k)) : off(), {}, qMax(d, k));
        }
        return;
    }
    case PE_FrameButtonTool:
    case PE_FrameButtonBevel:
    case PE_FrameDefaultButton: return;
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight:
    case PE_IndicatorSpinDown:
    case PE_IndicatorSpinUp: {
        const Qt::ArrowType t = e == PE_IndicatorArrowUp || e == PE_IndicatorSpinUp ? Qt::UpArrow : e == PE_IndicatorArrowLeft ? Qt::LeftArrow : e == PE_IndicatorArrowRight ? Qt::RightArrow : Qt::DownArrow;
        arrow(p, r, t, enabled ? c(0x2b2f35) : c(0xa7abb0), qMin(7.0, qMin(r.width(), r.height()) * .8));
        return;
    }
    case PE_IndicatorHeaderArrow: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o);
        if (h && h->sortIndicator != QStyleOptionHeader::None)
            arrow(p, r, h->sortIndicator == QStyleOptionHeader::SortUp ? Qt::DownArrow : Qt::UpArrow, c(0x3c6f94), 7);
        return;
    }
    case PE_IndicatorBranch: {
        if (!on(o, State_Children))
            return;
        // closed: outline to the right; open: dark corner, blue when the pointer is over it
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(QRectF(r).center() + QPointF(0, .5));
        if (o->direction == Qt::RightToLeft)
            p->scale(-1, 1);
        if (on(o, State_Open)) {
            p->setPen(QPen(hover ? c(0x1c97c9) : c(0x262626), 1));
            p->setBrush(hover ? c(0x82dffb) : c(0x595959));
            p->drawPolygon(QPolygonF({QPointF(2.5, -3), QPointF(2.5, 2.5), QPointF(-3, 2.5)}));
        } else {
            p->setPen(QPen(hover ? c(0x1cc4f7) : c(0x868686), 1));
            p->setBrush(hover ? c(0xcceefb) : c(0xffffff));
            p->drawPolygon(QPolygonF({QPointF(-2, -4.2), QPointF(2.2, 0), QPointF(-2, 4.2)}));
        }
        p->restore();
        return;
    }
    case PE_PanelItemViewRow: {
        const auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o);
        if (v && (v->features & QStyleOptionViewItem::Alternate))
            p->fillRect(r, v->palette.brush(QPalette::AlternateBase));
        return;
    }
    case PE_PanelItemViewItem: {
        const auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o);
        if (v && v->backgroundBrush.style() != Qt::NoBrush) {
            const QPointF was = p->brushOrigin();
            p->setBrushOrigin(r.topLeft());
            p->fillRect(r, v->backgroundBrush);
            p->setBrushOrigin(was);
        }
        const bool selected = on(o, State_Selected);
        if (!selected && !hover)
            return;
        if (w && w->inherits("QComboBoxListView")) {
            p->fillRect(r, o->palette.brush(QPalette::Highlight));
            return;
        }
        if (!w && selected) { // Qt Quick writes selected text in white, so the background has to be darker
            const bool act = on(o, State_Active) && enabled;
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor(act ? 0x6cb6fb : 0x8fb9e4));
            g.setColorAt(.4999, QColor(act ? 0x479ff6 : 0x7aa9da));
            g.setColorAt(.5, QColor(act ? 0x3090f2 : 0x6c9dd1));
            g.setColorAt(1, QColor(act ? 0x4ba3f8 : 0x7cabdb));
            p->setPen(QColor(act ? 0x1f74cc : 0x6590c0));
            p->setBrush(g);
            p->drawRoundedRect(QRectF(r).adjusted(.5, .5, -.5, -.5), 2.5, 2.5);
            p->setBrush(Qt::NoBrush);
            p->setPen(QColor(255, 255, 255, 90));
            p->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), 1.8, 1.8);
            p->restore();
            return;
        }
        const auto pos = v ? v->viewItemPosition : QStyleOptionViewItem::OnlyOne;
        const auto *view = qobject_cast<const QAbstractItemView *>(w);
        const bool rows = view && view->selectionBehavior() == QAbstractItemView::SelectRows;
        const bool l = rows && (pos == QStyleOptionViewItem::Middle || pos == QStyleOptionViewItem::End), t = rows && (pos == QStyleOptionViewItem::Middle || pos == QStyleOptionViewItem::Beginning);
        row(p, r, selected, hover, on(o, State_Active) && enabled, {}, l, t);
        return;
    }
    case PE_PanelMenu: {
        p->fillRect(r, c(0xf1f1f1));
        const QRect inside = r.adjusted(3, 3, -3, -3);
        const int x = visualRect(o->direction, r, QRect(r.x() + 3 + gutter - 2, r.y(), 1, 1)).x();
        p->fillRect(QRect(x, inside.y(), 1, inside.height()), c(0xe2e3e3));
        p->fillRect(QRect(x + 1, inside.y(), 1, inside.height()), c(0xffffff));
        return;
    }
    case PE_FrameMenu: {
        p->save();
        p->setBrush(Qt::NoBrush);
        p->setPen(c(0x979797));
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->setPen(c(0xf8f8f8));
        p->drawRect(r.adjusted(1, 1, -2, -2));
        p->restore();
        return;
    }
    case PE_PanelMenuBar: return;
    case PE_PanelTipLabel: {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, c(0xffffff));
        g.setColorAt(1, c(0xe4e5f0));
        p->save();
        p->fillRect(r, g);
        p->setPen(c(0x767676));
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_PanelStatusBar: {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, c(0xf6f8fb));
        g.setColorAt(1, c(0xecf0f6));
        p->fillRect(r, g);
        p->fillRect(QRect(r.x(), r.y(), r.width(), 1), c(0xd0d7e2));
        p->fillRect(QRect(r.x(), r.y() + 1, r.width(), 1), light(.8));
        return;
    }
    case PE_FrameStatusBarItem: return;
    case PE_FrameTabWidget: {
        p->save();
        p->setPen(c(0x898c95));
        p->setBrush(c(0xffffff));
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case PE_FrameTabBarBase: {
        const auto *t = qstyleoption_cast<const QStyleOptionTabBarBase *>(o);
        if (!t)
            return;
        p->save();
        p->setPen(c(0x898c95));
        const QRect b = t->tabBarRect.isValid() && !t->documentMode ? r : r;
        switch (t->shape) {
        case QTabBar::RoundedSouth:
        case QTabBar::TriangularSouth: p->drawLine(b.topLeft(), b.topRight()); break;
        case QTabBar::RoundedWest:
        case QTabBar::TriangularWest: p->drawLine(b.topRight(), b.bottomRight()); break;
        case QTabBar::RoundedEast:
        case QTabBar::TriangularEast: p->drawLine(b.topLeft(), b.bottomLeft()); break;
        default: p->drawLine(b.bottomLeft(), b.bottomRight()); break;
        }
        p->restore();
        return;
    }
    case PE_IndicatorTabClose: {
        const QRectF b = QRectF(0, 0, 14, 14).translated(QRectF(r).center() - QPointF(7, 7));
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (hover) {
            QLinearGradient g(b.topLeft(), b.bottomLeft());
            g.setColorAt(0, QColor(0xe9, 0xa0, 0x8f));
            g.setColorAt(.5, QColor(0xc7, 0x50, 0x3a));
            g.setColorAt(1, QColor(0xd8, 0x74, 0x55));
            p->setPen(QColor(0x7a, 0x23, 0x14));
            p->setBrush(g);
            p->drawRoundedRect(b.adjusted(.5, .5, -.5, -.5), 2, 2);
        }
        p->setPen(QPen(hover ? QColor(Qt::white) : on(o, State_Selected) ? c(0x4a5362) : c(0x8a929e), 1.6, Qt::SolidLine, Qt::RoundCap));
        const QPointF m = b.center();
        p->drawLine(m - QPointF(2.6, 2.6), m + QPointF(2.6, 2.6));
        p->drawLine(m - QPointF(2.6, -2.6), m + QPointF(2.6, -2.6));
        p->restore();
        return;
    }
    case PE_IndicatorToolBarSeparator: {
        const bool flat = on(o, State_Horizontal);
        const bool glass = topBar(w);
        const QColor a = glass ? c(0xa9bdd6) : c(0xc3c8cf);
        if (flat) {
            const int x = r.center().x();
            p->fillRect(QRect(x, r.y() + 4, 1, r.height() - 8), a);
            p->fillRect(QRect(x + 1, r.y() + 4, 1, r.height() - 8), light(.8));
        } else {
            const int y = r.center().y();
            p->fillRect(QRect(r.x() + 4, y, r.width() - 8, 1), a);
            p->fillRect(QRect(r.x() + 4, y + 1, r.width() - 8, 1), light(.8));
        }
        return;
    }
    case PE_IndicatorToolBarHandle:
    case PE_IndicatorDockWidgetResizeHandle: {
        if (e == PE_IndicatorDockWidgetResizeHandle)
            return;
        const bool flat = on(o, State_Horizontal);
        const int n = ((flat ? r.height() : r.width()) - 10) / 4;
        for (int i = 0; i < n; ++i) {
            const QPoint q = flat ? QPoint(r.center().x(), r.y() + 5 + i * 4) : QPoint(r.x() + 5 + i * 4, r.center().y());
            p->fillRect(QRect(q + QPoint(1, 1), QSize(2, 2)), light(.9));
            p->fillRect(QRect(q, QSize(2, 2)), c(0x9fb0c6));
        }
        return;
    }
    case PE_IndicatorMenuCheckMark: check(p, r, enabled ? c(0x1e3f86) : c(0xa7abb0)); return;
    case PE_IndicatorProgressChunk: return;
    case PE_FrameDockWidget: {
        p->save();
        p->setPen(c(0xb5bcc6));
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    default: break;
    }
    QProxyStyle::drawPrimitive(e, o, p, w);
}

// ---- Controls ------------------------------------------------------------------------------------------------------

void AeroStyle::drawPushButton(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
    if (!b)
        return;
    const bool enabled = on(o, State_Enabled), over = enabled && on(o, State_MouseOver), sunken = enabled && (on(o, State_Sunken) || on(o, State_On)), flat = b->features & QStyleOptionButton::Flat;
    const bool def = enabled && (b->features & QStyleOptionButton::DefaultButton) && on(o, State_Active);
    const qreal h = m_fader->value(w, Hover, over ? 1 : 0), d = m_fader->value(w, Down, sunken ? 1 : 0, 50, 240), f = m_fader->value(w, Default, def || (enabled && on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) ? 1 : 0);
    if (flat && h <= 0 && d <= 0)
        return;
    Plate l = enabled ? mix(mix(normal(), hot(), h), down(), d) : off();
    QColor inner;
    if (f > 0 && h < 1) { // the button that Enter presses glows slowly in blue
        const qreal t = w ? .5 - .5 * std::cos(m_fader->time() / 1000.0 * M_PI * 2 / 2.4) : .6;
        if (w)
            m_fader->moveOn(w);
        l.border = mix(l.border, c(0x3c7fb1), f);
        const qreal k = f * (1 - h) * (1 - d) * (.25 + .75 * t);
        l = mix(l, plate(0x3c7fb1, 0xdff2fc, 0xc9e8fa, 0xaadcf8, 0x9ad3f4), k * .8);
        inner = mix(light(1), QColor::fromRgbF(.35, .82, 1, 1), k);
    }
    p->save();
    if (flat)
        p->setOpacity(p->opacity() * qMax(h, d));
    paint(p, o->rect, l, {}, d, inner);
    p->restore();
}

void AeroStyle::drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    take(o);
    const QRect r = o->rect;
    const bool enabled = on(o, State_Enabled);
    switch (e) {
    case CE_PushButton: {
        const auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
        if (!b)
            break;
        proxy()->drawControl(CE_PushButtonBevel, b, p, w);
        auto in = *b;
        in.rect = subElementRect(SE_PushButtonContents, b, w);
        proxy()->drawControl(CE_PushButtonLabel, &in, p, w);
        if (on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) {
            QStyleOptionFocusRect f;
            f.QStyleOption::operator=(*o);
            f.rect = subElementRect(SE_PushButtonFocusRect, b, w);
            proxy()->drawPrimitive(PE_FrameFocusRect, &f, p, w);
        }
        return;
    }
    case CE_PushButtonBevel: {
        const auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
        drawPushButton(o, p, w);
        if (b && (b->features & QStyleOptionButton::HasMenu))
            arrow(p, visualRect(o->direction, r, QRect(r.right() - 16, r.y(), 12, r.height())), Qt::DownArrow, glyph(enabled));
        return;
    }
    case CE_PushButtonLabel: {
        const auto *b = qstyleoption_cast<const QStyleOptionButton *>(o);
        if (!b)
            break;
        // icon and text next to each other in the middle; the arrow of a menu keeps its place
        QRect area = r;
        if (b->features & QStyleOptionButton::HasMenu)
            area = visualRect(o->direction, r, r.adjusted(0, 0, -12, 0));
        const int flags = Qt::AlignVCenter | Qt::TextShowMnemonic | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : Qt::TextHideMnemonic);
        const QSize tz = b->fontMetrics.size(Qt::TextShowMnemonic, b->text);
        const QSize iz = b->icon.isNull() ? QSize() : b->iconSize;
        const int gap = !b->icon.isNull() && !b->text.isEmpty() ? 5 : 0, all = iz.width() * !b->icon.isNull() + gap + tz.width() * !b->text.isEmpty();
        int x = area.x() + qMax(0, (area.width() - all) / 2);
        if (!b->icon.isNull()) {
            const QRect ir = visualRect(o->direction, area, QRect(QPoint(x, area.y() + (area.height() - iz.height()) / 2), iz));
            b->icon.paint(p, ir, Qt::AlignCenter, enabled ? on(o, State_MouseOver) ? QIcon::Active : QIcon::Normal : QIcon::Disabled, on(o, State_On) ? QIcon::On : QIcon::Off);
            x += iz.width() + gap;
        }
        if (!b->text.isEmpty())
            drawItemText(p, visualRect(o->direction, area, QRect(x, area.y(), area.right() - x + 1, area.height())), flags | (all <= area.width() ? Qt::AlignLeft : Qt::AlignLeft), b->palette, enabled, b->text, QPalette::ButtonText);
        return;
    }
    case CE_MenuItem: drawMenuItem(o, p, w); return;
    case CE_MenuEmptyArea: return;
    case CE_MenuBarItem: drawMenuBarItem(o, p, w, false); return;
    case CE_MenuBarEmptyArea: drawMenuBarItem(o, p, w, true); return;
    case CE_MenuScroller: {
        p->fillRect(r, c(0xf1f1f1));
        arrow(p, r, on(o, State_DownArrow) ? Qt::DownArrow : Qt::UpArrow, glyph(enabled));
        return;
    }
    case CE_TabBarTabShape: drawTab(o, p, w); return;
    case CE_TabBarTabLabel: { // the text of the chosen tab sits a little higher
        const auto *t = qstyleoption_cast<const QStyleOptionTab *>(o);
        if (!t)
            break;
        auto x = *t;
        x.state &= ~State_HasFocus;
        QProxyStyle::drawControl(e, &x, p, w);
        if (on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) {
            QStyleOptionFocusRect f;
            f.QStyleOption::operator=(*o);
            f.rect = r.adjusted(4, 4, -4, -3);
            proxy()->drawPrimitive(PE_FrameFocusRect, &f, p, w);
        }
        return;
    }
    case CE_HeaderSection:
    case CE_HeaderEmptyArea: drawHeader(o, p, w); return;
    case CE_HeaderLabel: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o);
        if (!h)
            break;
        auto x = *h;
        x.state &= ~State_On; // no bold text for the column of the selected cell
        x.palette.setColor(QPalette::ButtonText, c(0x4c607a));
        x.palette.setColor(QPalette::WindowText, c(0x4c607a));
        QProxyStyle::drawControl(e, &x, p, w);
        return;
    }
    case CE_Header: {
        const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o);
        if (!h)
            break;
        p->save();
        p->setClipRect(r, Qt::IntersectClip);
        drawHeader(o, p, w);
        QStyleOptionHeaderV2 x;
        if (const auto *h2 = qstyleoption_cast<const QStyleOptionHeaderV2 *>(o))
            x = *h2;
        else
            static_cast<QStyleOptionHeader &>(x) = *h;
        x.rect = subElementRect(SE_HeaderLabel, h, w);
        drawControl(CE_HeaderLabel, &x, p, w);
        if (h->sortIndicator != QStyleOptionHeader::None) { // in the middle of the upper edge
            x.rect = subElementRect(SE_HeaderArrow, h, w);
            drawPrimitive(PE_IndicatorHeaderArrow, &x, p, w);
        }
        p->restore();
        return;
    }
    case CE_ProgressBarGroove: return;
    case CE_ProgressBarLabel: {
        const auto *b = qstyleoption_cast<const QStyleOptionProgressBar *>(o);
        if (b && b->textVisible && !b->text.isEmpty() && on(o, State_Horizontal))
            drawItemText(p, r, Qt::AlignCenter | Qt::TextSingleLine, b->palette, enabled, b->text, QPalette::WindowText);
        return;
    }
    case CE_ProgressBarContents: drawProgress(o, p, w); return;
    case CE_ItemViewItem: drawItem(o, p, w); return;
    case CE_ComboBoxLabel: {
        const auto *b = qstyleoption_cast<const QStyleOptionComboBox *>(o);
        if (!b)
            break;
        QRect f = subControlRect(CC_ComboBox, b, SC_ComboBoxEditField, w);
        p->save();
        p->setClipRect(f, Qt::IntersectClip);
        if (!b->currentIcon.isNull()) {
            const QRect ir = visualRect(o->direction, f, QRect(QPoint(f.x() + (b->editable ? 1 : 0), f.y() + (f.height() - b->iconSize.height()) / 2), b->iconSize));
            if (b->editable)
                p->fillRect(ir.adjusted(-1, -1, 2, 1), b->palette.brush(QPalette::Base));
            b->currentIcon.paint(p, ir, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
            f = visualRect(o->direction, r, visualRect(o->direction, r, f).adjusted(b->iconSize.width() + 5, 0, 0, 0));
        }
        if (!b->editable && !b->currentText.isEmpty())
            drawItemText(p, f, int(visualAlignment(o->direction, b->textAlignment)) | Qt::AlignVCenter, b->palette, enabled, b->fontMetrics.elidedText(b->currentText, Qt::ElideRight, f.width()), QPalette::ButtonText);
        p->restore();
        return;
    }
    case CE_ToolBar: {
        if (!topBar(w))
            return;
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, c(0xfafcfe));
        g.setColorAt(.4999, c(0xe8f0f9));
        g.setColorAt(.5, c(0xdce7f4));
        g.setColorAt(1, c(0xdfe9f6));
        p->fillRect(r, g);
        p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), c(0xa0afc3));
        p->fillRect(QRect(r.x(), r.y(), r.width(), 1), light(.9));
        return;
    }
    case CE_ToolButtonLabel: {
        const auto *b = qstyleoption_cast<const QStyleOptionToolButton *>(o);
        if (!b)
            break;
        auto x = *b;
        if (w && topBar(w->parentWidget()))
            x.palette.setColor(QPalette::Active, QPalette::ButtonText, c(0x1e395b));
        QProxyStyle::drawControl(e, &x, p, w);
        return;
    }
    case CE_DockWidgetTitle: {
        const auto *t = qstyleoption_cast<const QStyleOptionDockWidget *>(o);
        if (!t)
            break;
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, c(0xf7f9fc));
        g.setColorAt(1, c(0xe3eaf4));
        p->fillRect(r, g);
        p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), c(0xc3cedd));
        if (!t->title.isEmpty())
            drawItemText(p, r.adjusted(7, 0, -40, 0), Qt::AlignLeft | Qt::AlignVCenter, t->palette, enabled, t->fontMetrics.elidedText(t->title, Qt::ElideRight, r.width() - 47), QPalette::WindowText);
        return;
    }
    case CE_Splitter: {
        if (on(o, State_MouseOver) && on(o, State_Enabled)) {
            const bool tall = on(o, State_Horizontal);
            p->fillRect(tall ? QRect(r.center().x(), r.y(), 1, r.height()) : QRect(r.x(), r.center().y(), r.width(), 1), c(0xb9c8da));
        }
        return;
    }
    case CE_SizeGrip: {
        const QPoint q = r.bottomRight() - QPoint(3, 3);
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3 - y; ++x) {
                p->fillRect(QRect(q - QPoint(x * 4 - 1, y * 4 - 1), QSize(2, 2)), light(.9));
                p->fillRect(QRect(q - QPoint(x * 4, y * 4), QSize(2, 2)), c(0xa9b4c2));
            }
        return;
    }
    case CE_RubberBand: {
        p->save();
        p->setPen(QColor(0x33, 0x99, 0xff));
        p->setBrush(QColor(0x33, 0x99, 0xff, 80));
        p->drawRect(r.adjusted(0, 0, -1, -1));
        p->restore();
        return;
    }
    case CE_ScrollBarAddPage:
    case CE_ScrollBarSubPage:
    default: break;
    }
    QProxyStyle::drawControl(e, o, p, w);
}

void AeroStyle::drawMenuItem(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    const auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
    if (!m)
        return;
    const QRect r = o->rect;
    const bool enabled = on(o, State_Enabled), rtl = o->direction == Qt::RightToLeft;
    const auto place = [&](const QRect &x) { return visualRect(o->direction, r, x); };
    if (m->menuItemType == QStyleOptionMenuItem::Separator) {
        if (!m->text.isEmpty()) {
            QFont f = m->font;
            f.setBold(true);
            p->save();
            p->fillRect(QRect(r.x(), r.y(), r.width(), r.height() - 1), c(0xe6ecf5));
            p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), c(0xc9d4e3));
            p->setFont(f);
            drawItemText(p, r.adjusted(8, 0, -8, -1), Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft), m->palette, true, m->text, QPalette::WindowText);
            p->restore();
            return;
        }
        const QRect line = place(QRect(r.x() + gutter + 1, r.center().y(), r.width() - gutter - 2, 1));
        p->fillRect(line, c(0xd7d7d7));
        p->fillRect(line.translated(0, 1), c(0xffffff));
        return;
    }
    const bool selected = on(o, State_Selected), hot = selected && enabled;
    if (selected) {
        const QRectF b = QRectF(r).adjusted(1.5, .5, -1.5, -.5);
        QLinearGradient g(b.topLeft(), b.bottomLeft());
        g.setColorAt(0, hot ? c(0xf4f9fe) : c(0xf2f2f2));
        g.setColorAt(1, hot ? c(0xdeebfb) : c(0xe6e6e6));
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(hot ? c(0xa9cbf3) : c(0xd1d1d1));
        p->setBrush(g);
        p->drawRoundedRect(b, 2.5, 2.5);
        p->setBrush(Qt::NoBrush);
        p->setPen(light(.6));
        p->drawRoundedRect(b.adjusted(1, 1, -1, -1), 1.8, 1.8);
        p->restore();
    }
    const QRect box = place(QRect(r.x() + 3, r.y() + (r.height() - 21) / 2, 22, 21));
    const bool checked = m->checkType != QStyleOptionMenuItem::NotCheckable && m->checked;
    if (checked) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(enabled ? c(0xb0cdee) : c(0xd0d0d0));
        p->setBrush(enabled ? c(0xdfecfb) : c(0xeeeeee));
        p->drawRoundedRect(QRectF(box).adjusted(.5, .5, -.5, -.5), 2.5, 2.5);
        p->restore();
    }
    if (!m->icon.isNull()) {
        const int s = qMin(m->maxIconWidth > 0 ? 16 : 16, box.width());
        const QRect ir(box.x() + (box.width() - s) / 2, box.y() + (box.height() - s) / 2, s, s);
        m->icon.paint(p, ir, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled, m->checked ? QIcon::On : QIcon::Off);
    } else if (checked) {
        if (m->checkType == QStyleOptionMenuItem::Exclusive) {
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(enabled ? c(0x1e3f86) : c(0xa7abb0));
            p->drawEllipse(QRectF(box).center(), 3, 3);
            p->restore();
        } else {
            check(p, box, enabled ? c(0x1e3f86) : c(0xa7abb0), .8);
        }
    }
    QString text = m->text, keys;
    if (const qsizetype tab = text.indexOf(QLatin1Char('\t')); tab >= 0) {
        keys = text.mid(tab + 1);
        text.truncate(tab);
    }
    QPalette pal = m->palette;
    pal.setColor(QPalette::Disabled, QPalette::WindowText, c(0x6d6d6d));
    const int flags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip | Qt::TextShowMnemonic | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : Qt::TextHideMnemonic);
    p->save();
    QFont f = m->font;
    if (m->menuItemType == QStyleOptionMenuItem::DefaultItem)
        f.setBold(true);
    p->setFont(f);
    const QRect t = place(r.adjusted(gutter + 6, 0, -20, 0));
    drawItemText(p, t, flags | (rtl ? Qt::AlignRight : Qt::AlignLeft), pal, enabled, text, QPalette::WindowText);
    if (!keys.isEmpty()) {
        const QRect k = place(QRect(r.right() - 20 - m->reservedShortcutWidth, r.y(), m->reservedShortcutWidth + 2, r.height()));
        drawItemText(p, k, Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip | (rtl ? Qt::AlignRight : Qt::AlignLeft), pal, enabled, keys, QPalette::WindowText);
    }
    p->restore();
    if (m->menuItemType == QStyleOptionMenuItem::SubMenu)
        arrow(p, place(QRect(r.right() - 14, r.y(), 8, r.height())), rtl ? Qt::LeftArrow : Qt::RightArrow, enabled ? c(0x262626) : c(0xa7abb0), 7);
}

void AeroStyle::drawMenuBarItem(const QStyleOption *o, QPainter *p, const QWidget *w, bool empty) const
{
    const QRect r = o->rect;
    // the gloss belongs to the whole bar, every part shows its own piece
    const QRect all = w ? QRect(0, 0, w->width(), w->height()) : r;
    QLinearGradient g(all.topLeft(), all.bottomLeft());
    g.setColorAt(0, c(0xffffff));
    g.setColorAt(.35, c(0xf5f6fb));
    g.setColorAt(.36, c(0xe4e8f3));
    g.setColorAt(1, c(0xe2e7f4));
    p->fillRect(r, g);
    if (w && r.bottom() >= all.bottom() - 1)
        p->fillRect(QRect(r.x(), all.bottom(), r.width(), 1), c(0xb6bccc));
    const auto *m = qstyleoption_cast<const QStyleOptionMenuItem *>(o);
    if (empty || !m)
        return;
    const bool enabled = on(o, State_Enabled), hot = enabled && on(o, State_Selected), sunken = hot && on(o, State_Sunken);
    if (hot) {
        const Plate l = sunken ? plate(0x99b1d6, 0xd5e2f5, 0xc5d6f0, 0xb8cdec, 0xc7d8f1) : plate(0xaecff7, 0xf7fafe, 0xe9f2fd, 0xdbe9fb, 0xe3eefc);
        paint(p, QRectF(r).adjusted(0, 1, 0, -2), l, {}, sunken ? 1 : 0);
    }
    const int flags = Qt::AlignCenter | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : Qt::TextHideMnemonic);
    if (!m->icon.isNull() && m->text.isEmpty())
        m->icon.paint(p, r, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    else
        drawItemText(p, r.adjusted(0, 0, 0, -1), flags, m->palette, enabled, m->text, QPalette::WindowText);
}

void AeroStyle::drawTab(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    const auto *t = qstyleoption_cast<const QStyleOptionTab *>(o);
    if (!t)
        return;
    const bool enabled = on(o, State_Enabled), selected = on(o, State_Selected), hover = enabled && on(o, State_MouseOver) && !selected;
    int side = 0; // 0 top, 1 right, 2 bottom, 3 left
    switch (t->shape) {
    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth: side = 2; break;
    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest: side = 3; break;
    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast: side = 1; break;
    default: break;
    }
    Q_UNUSED(w)
    const QRectF r = o->rect;
    const bool rtl = o->direction == Qt::RightToLeft;
    const bool first = t->position == QStyleOptionTab::OnlyOneTab || t->position == (rtl ? QStyleOptionTab::End : QStyleOptionTab::Beginning);
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setClipRect(r.adjusted(-2, -2, 2, 2));
    const qreal far = selected ? 0 : 2, near = selected ? 3 : -1; // the chosen tab is higher and covers the line of the page
    QRectF b;
    Corners k;
    switch (side) {
    case 2: b = r.adjusted(selected && !first ? -1 : 0, -near, selected ? 1 : 0, -far), k = {0, 0, 3, 3}; break;
    case 3: b = r.adjusted(far, selected && !first ? -1 : 0, near, selected ? 1 : 0), k = {3, 0, 0, 3}; break;
    case 1: b = r.adjusted(-near, selected && !first ? -1 : 0, -far, selected ? 1 : 0), k = {0, 3, 3, 0}; break;
    default: b = r.adjusted(selected && !first ? -1 : 0, far, selected ? 1 : 0, near), k = {3, 3, 0, 0}; break;
    }
    if (selected) {
        // the clip hides the edge that touches the page
        p->setClipRect(side == 0 ? r.adjusted(-2, -2, 2, 0) : side == 2 ? r.adjusted(-2, 0, 2, 2) : side == 3 ? r.adjusted(-2, -2, 0, 2) : r.adjusted(0, -2, 2, 2));
        p->setPen(c(0x898c95));
        p->setBrush(c(0xffffff));
        p->drawPath(rounded(b.adjusted(.5, .5, -.5, -.5), k.tl, k.tr, k.br, k.bl));
    } else {
        Plate l = enabled ? mix(plate(0x898c95, 0xf3f3f3, 0xebebeb, 0xdddddd, 0xcdcdcd), plate(0x3c7fb1, 0xeaf6fd, 0xd9f0fc, 0xbee6fd, 0xa7d9f5), m_fader->value(nullptr, Hover, hover ? 1 : 0)) : off();
        if (side == 2)
            std::swap(l.a, l.d), std::swap(l.b, l.c);
        paint(p, b, l, k, 0, {}, side == 1 || side == 3);
    }
    p->restore();
}

void AeroStyle::drawHeader(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    Q_UNUSED(w)
    const auto *h = qstyleoption_cast<const QStyleOptionHeader *>(o);
    const QRect r = o->rect;
    const bool enabled = on(o, State_Enabled), hover = enabled && on(o, State_MouseOver) && h, sunken = enabled && on(o, State_Sunken) && h, sorted = h && h->sortIndicator != QStyleOptionHeader::None;
    if (h && h->orientation == Qt::Vertical) {
        p->fillRect(r, c(hover ? 0xe6f3fd : 0xf4f6f9));
        p->fillRect(QRect(r.right(), r.y(), 1, r.height()), c(0xd5dbe3));
        p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), c(0xe1e5ec));
        return;
    }
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    if (sunken || hover || sorted) {
        const bool strong = sunken || hover;
        g.setColorAt(0, c(sunken ? 0xc7e9f7 : strong ? 0xe3f7ff : 0xf2f9fc));
        g.setColorAt(.4499, c(sunken ? 0xb0def3 : strong ? 0xe3f7ff : 0xf2f9fc));
        g.setColorAt(.45, c(sunken ? 0x9bd3ed : strong ? 0xbde9ff : 0xe1f1f9));
        g.setColorAt(1, c(sunken ? 0x8ccbe8 : strong ? 0xb7e7fb : 0xd8ecf6));
    } else {
        g.setColorAt(0, c(0xffffff));
        g.setColorAt(.4499, c(0xffffff));
        g.setColorAt(.45, c(0xf7f8fa));
        g.setColorAt(1, c(0xf1f2f4));
    }
    p->fillRect(r, g);
    const QColor line = c(sunken || hover ? 0x88cbeb : sorted ? 0x96d9f9 : 0xdee5ec);
    if (h) {
        const QRect edge = visualRect(o->direction, r, QRect(r.right(), r.y(), 1, r.height()));
        QLinearGradient v(r.topLeft(), r.bottomLeft());
        v.setColorAt(0, c(sunken || hover || sorted ? 0x96d9f9 : 0xf2f2f2));
        v.setColorAt(.5, line);
        v.setColorAt(1, line);
        p->fillRect(edge, v);
    }
    p->fillRect(QRect(r.x(), r.bottom(), r.width(), 1), c(sunken || hover || sorted ? 0x96c6d9 : 0xd5d5d5));
}

void AeroStyle::drawProgress(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionProgressBar *>(o);
    if (!b)
        return;
    const QRectF r = o->rect;
    const bool enabled = on(o, State_Enabled), flat = on(o, State_Horizontal), busy = b->minimum == 0 && b->maximum == 0;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    QLinearGradient bed(r.topLeft(), flat ? r.bottomLeft() : r.topRight());
    bed.setColorAt(0, c(0xf3f3f3));
    bed.setColorAt(.25, c(0xfcfcfc));
    bed.setColorAt(.4999, c(0xeeeeee));
    bed.setColorAt(.5, c(0xd2d2d2));
    bed.setColorAt(.85, c(0xd8d8d8));
    bed.setColorAt(1, c(0xe6e6e6));
    p->setPen(c(0xb2b2b2));
    p->setBrush(bed);
    p->drawRoundedRect(r.adjusted(.5, .5, -.5, -.5), 2.5, 2.5);
    const QRectF in = r.adjusted(1, 1, -1, -1);
    const qreal part = busy ? 1 : b->maximum > b->minimum ? qBound(0.0, (qreal(b->progress) - b->minimum) / (qreal(b->maximum) - b->minimum), 1.0) : 0;
    const bool turned = b->invertedAppearance != (flat && o->direction == Qt::RightToLeft);
    QRectF f = in;
    if (flat)
        f.setWidth(in.width() * part), turned ? f.moveRight(in.right()) : (void)0;
    else
        f.setHeight(in.height() * part), turned ? (void)0 : f.moveBottom(in.bottom());
    if (part > 0 && enabled) {
        QPainterPath clip;
        clip.addRoundedRect(in, 1.8, 1.8);
        p->setClipPath(clip, Qt::IntersectClip);
        p->setClipRect(f, Qt::IntersectClip);
        QLinearGradient g(f.topLeft(), flat ? f.bottomLeft() : f.topRight());
        if (!busy) {
            g.setColorAt(0, QColor(0xc5, 0xf5, 0xc5));
            g.setColorAt(.2, QColor(0xb9, 0xf3, 0xba));
            g.setColorAt(.4999, QColor(0x86, 0xe8, 0x8e));
            g.setColorAt(.5, QColor(0x04, 0xc4, 0x26));
            g.setColorAt(.85, QColor(0x10, 0xd8, 0x36));
            g.setColorAt(1, QColor(0x5c, 0xee, 0x78));
            p->fillRect(f, g);
            // darker towards the ends
            const qreal len = qMin(60.0, (flat ? f.width() : f.height()) / 2);
            QLinearGradient e1(f.topLeft(), flat ? f.topLeft() + QPointF(len, 0) : f.topLeft() + QPointF(0, len));
            e1.setColorAt(0, QColor(0, 90, 10, 70));
            e1.setColorAt(1, QColor(0, 90, 10, 0));
            p->fillRect(f, e1);
            QLinearGradient e2(f.bottomRight(), flat ? f.bottomRight() - QPointF(len, 0) : f.bottomRight() - QPointF(0, len));
            e2.setColorAt(0, QColor(0, 90, 10, 70));
            e2.setColorAt(1, QColor(0, 90, 10, 0));
            p->fillRect(f, e2);
        }
        const qint64 t = w ? m_fader->time() : 0;
        const qreal span = flat ? in.width() : in.height();
        if (busy) { // a green light that runs through
            if (w)
                m_fader->moveOn(w);
            const qreal wide = qMax(90.0, span * .5), at = std::fmod(t / 1000.0 * qMax(150.0, span * .7), span + wide * 1.4) - wide * .7;
            QLinearGradient m(flat ? QPointF(in.x() + at - wide / 2, 0) : QPointF(0, in.y() + at - wide / 2), flat ? QPointF(in.x() + at + wide / 2, 0) : QPointF(0, in.y() + at + wide / 2));
            m.setColorAt(0, QColor(10, 208, 42, 0));
            m.setColorAt(.42, QColor(10, 208, 42, 255));
            m.setColorAt(.58, QColor(10, 208, 42, 255));
            m.setColorAt(1, QColor(10, 208, 42, 0));
            p->fillRect(in, m);
            QLinearGradient gl(in.topLeft(), flat ? in.bottomLeft() : in.topRight());
            gl.setColorAt(0, QColor(255, 255, 255, 170));
            gl.setColorAt(.4999, QColor(255, 255, 255, 110));
            gl.setColorAt(.5, QColor(255, 255, 255, 0));
            p->fillRect(in, gl);
        } else if (w) { // the glow that passes every few seconds
            const qint64 cycle = 3200, since = t % cycle;
            const qreal pos = since / 1600.0;
            m_fader->moveOn(w, pos < 1 ? 40 : cycle - since); // between two of them nothing changes
            if (pos < 1) {
                const qreal wide = 90, at = -wide + pos * (span + 2 * wide);
                QLinearGradient m(flat ? QPointF(in.x() + at - wide / 2, 0) : QPointF(0, in.bottom() - at + wide / 2), flat ? QPointF(in.x() + at + wide / 2, 0) : QPointF(0, in.bottom() - at - wide / 2));
                m.setColorAt(0, QColor(255, 255, 255, 0));
                m.setColorAt(.5, QColor(255, 255, 255, 150));
                m.setColorAt(1, QColor(255, 255, 255, 0));
                p->fillRect(f, m);
            }
        }
    }
    p->restore();
}

void AeroStyle::drawItem(const QStyleOption *o, QPainter *p, const QWidget *w) const
{
    const auto *v = qstyleoption_cast<const QStyleOptionViewItem *>(o);
    if (!v || (w && w->inherits("QComboBoxListView"))) {
        QProxyStyle::drawControl(CE_ItemViewItem, o, p, w);
        return;
    }
    auto x = *v;
    for (auto g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled})
        x.palette.setColor(g, QPalette::HighlightedText, x.palette.color(g, QPalette::Text));
    x.state &= ~State_HasFocus;
    const bool picture = (x.features & QStyleOptionViewItem::HasDecoration) && on(o, State_Selected) && on(o, State_Enabled);
    if (picture)
        x.icon = QIcon(); // keeps its place, but one-coloured icons must not turn white
    QProxyStyle::drawControl(CE_ItemViewItem, &x, p, w);
    if (picture)
        v->icon.paint(p, proxy()->subElementRect(SE_ItemViewItemDecoration, v, w), v->decorationAlignment, QIcon::Normal, on(o, State_Open) ? QIcon::On : QIcon::Off);
    if (on(o, State_HasFocus) && on(o, State_KeyboardFocusChange) && !on(o, State_Selected)) {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(c(0x7da2ce));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(QRectF(o->rect).adjusted(.5, .5, -.5, -.5), 2.5, 2.5);
        p->restore();
    }
}

// ---- Controls with several parts -----------------------------------------------------------------------------------

void AeroStyle::drawComplexControl(ComplexControl cc, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    take(o);
    switch (cc) {
    case CC_ToolButton: drawToolButton(o, p, w); return;
    case CC_ComboBox: drawComboBox(o, p, w); return;
    case CC_SpinBox: drawSpinBox(o, p, w); return;
    case CC_Slider: drawSlider(o, p, w); return;
    case CC_ScrollBar: drawScrollBar(o, p, w); return;
    case CC_GroupBox: drawGroupBox(o, p, w); return;
    default: QProxyStyle::drawComplexControl(cc, o, p, w);
    }
}

void AeroStyle::drawToolButton(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionToolButton *>(o);
    if (!b)
        return;
    const bool enabled = on(o, State_Enabled), flat = on(o, State_AutoRaise), split = b->features & QStyleOptionToolButton::MenuButtonPopup, checked = on(o, State_On);
    const bool over = enabled && on(o, State_MouseOver);
    const bool mainDown = enabled && ((on(o, State_Sunken) && !(split && (b->activeSubControls & SC_ToolButtonMenu)))), menuDown = enabled && split && (b->activeSubControls & SC_ToolButtonMenu) && on(o, State_Sunken);
    const qreal h = m_fader->value(w, Hover, over ? 1 : 0), d = m_fader->value(w, Down, mainDown ? 1 : 0, 50, 220), md = m_fader->value(w, AddLine, menuDown ? 1 : 0, 50, 220);
    const QRect main = subControlRect(CC_ToolButton, b, SC_ToolButton, w), menu = split ? subControlRect(CC_ToolButton, b, SC_ToolButtonMenu, w) : QRect();
    const bool rtl = o->direction == Qt::RightToLeft;
    const qreal a = flat ? qMax(qMax(h, qMax(d, md)), checked ? 1.0 : 0.0) : 1;
    if (a > 0) {
        p->save();
        p->setOpacity(p->opacity() * a);
        const auto look = [&](qreal pressed) { return flat ? mix(toolHot(), toolDown(), pressed) : enabled ? mix(mix(normal(), hot(), h), down(), pressed) : off(); };
        const qreal m = qMax(d, checked ? 1 - h * .35 : 0);
        if (split) {
            const Corners l{3, 0, 0, 3}, t{0, 3, 3, 0};
            paint(p, QRectF(menu).adjusted(rtl ? 0 : -1, 0, rtl ? 1 : 0, 0), look(md), rtl ? l : t, md);
            paint(p, main, look(m), rtl ? t : l, m);
        } else {
            paint(p, main, look(m), {}, m);
        }
        p->restore();
    }
    auto label = *b;
    label.rect = main.adjusted(2, 2, -2, -2);
    const bool dropDown = (b->features & QStyleOptionToolButton::HasMenu) && !split;
    if (dropDown) {
        const QRect t = b->toolButtonStyle == Qt::ToolButtonTextUnderIcon ? QRect() : visualRect(o->direction, main, QRect(main.right() - 12, main.y(), 9, main.height()));
        if (t.isValid()) {
            arrow(p, t, Qt::DownArrow, glyph(enabled), 6);
            label.rect = visualRect(o->direction, main, main.adjusted(2, 2, -11, -2));
        } else {
            arrow(p, QRect(main.right() - 11, main.bottom() - 9, 8, 6), Qt::DownArrow, glyph(enabled), 5);
        }
    }
    label.state &= ~(State_Sunken | State_On); // the picture doesn't jump
    if (checked)
        label.state |= State_On;
    proxy()->drawControl(CE_ToolButtonLabel, &label, p, w);
    if (split)
        arrow(p, menu, Qt::DownArrow, glyph(enabled), 6);
    if (on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) {
        QStyleOptionFocusRect f;
        f.QStyleOption::operator=(*o);
        f.rect = main.adjusted(3, 3, -3, -3);
        proxy()->drawPrimitive(PE_FrameFocusRect, &f, p, w);
    }
}

void AeroStyle::drawComboBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionComboBox *>(o);
    if (!b)
        return;
    const bool enabled = on(o, State_Enabled), over = enabled && on(o, State_MouseOver), open = enabled && (on(o, State_On) || on(o, State_Sunken));
    const QRect r = o->rect, a = subControlRect(CC_ComboBox, b, SC_ComboBoxArrow, w);
    const qreal h = m_fader->value(w, Hover, over ? 1 : 0), d = m_fader->value(w, Down, open ? 1 : 0, 50, 240);
    if (!b->editable) {
        if (b->frame || h > 0 || d > 0) {
            p->save();
            if (!b->frame)
                p->setOpacity(p->opacity() * qMax(h, d));
            paint(p, r, enabled ? mix(mix(normal(), hot(), h), down(), d) : off(), {}, d);
            p->restore();
        }
        arrow(p, a.adjusted(-2, 0, -2, 0), Qt::DownArrow, glyph(enabled));
        if (on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) {
            QStyleOptionFocusRect f;
            f.QStyleOption::operator=(*o);
            f.rect = r.adjusted(3, 3, -19, -3);
            proxy()->drawPrimitive(PE_FrameFocusRect, &f, p, w);
        }
        return;
    }
    const qreal f = m_fader->value(w, Focus, enabled && on(o, State_HasFocus) ? 1 : 0, 160, 260);
    if (b->frame)
        editFrame(p, r, h, f, enabled, o->palette.brush(QPalette::Base));
    else
        p->fillRect(r, o->palette.brush(QPalette::Base));
    const qreal t = qMax(h, d);
    if (t > 0) {
        p->save();
        p->setOpacity(p->opacity() * t);
        const bool rtl = o->direction == Qt::RightToLeft;
        paint(p, a, mix(hot(), down(), d), rtl ? Corners{2, 0, 0, 2} : Corners{0, 2, 2, 0}, d);
        p->restore();
    }
    arrow(p, a, Qt::DownArrow, glyph(enabled));
}

void AeroStyle::drawSpinBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionSpinBox *>(o);
    if (!b)
        return;
    const bool enabled = on(o, State_Enabled), over = enabled && on(o, State_MouseOver);
    const qreal h = m_fader->value(w, Hover, over ? 1 : 0), f = m_fader->value(w, Focus, enabled && on(o, State_HasFocus) ? 1 : 0, 160, 260);
    if (b->frame)
        editFrame(p, o->rect, h, f, enabled, o->palette.brush(QPalette::Base));
    else
        p->fillRect(o->rect, o->palette.brush(QPalette::Base));
    if (b->buttonSymbols == QAbstractSpinBox::NoButtons)
        return;
    for (const auto part : {SC_SpinBoxUp, SC_SpinBoxDown}) {
        const bool up = part == SC_SpinBoxUp, can = enabled && (b->stepEnabled & (up ? QAbstractSpinBox::StepUpEnabled : QAbstractSpinBox::StepDownEnabled));
        const bool mine = can && b->activeSubControls == part, pressed = mine && on(o, State_Sunken);
        const qreal ph = m_fader->value(w, up ? SubLine : AddLine, mine ? 1 : 0), pd = m_fader->value(w, up ? Thumb : Widget, pressed ? 1 : 0, 50, 200);
        const QRect r = subControlRect(CC_SpinBox, b, part, w);
        const Plate l = can ? mix(mix(plate(0xb4b8bf, 0xf6f7f8, 0xeff0f2, 0xe3e5e8, 0xdadcdf), hot(), ph), down(), pd) : plate(0xd0d3d7, 0xf6f6f6, 0xf6f6f6, 0xf4f4f4, 0xf4f4f4);
        paint(p, QRectF(r).adjusted(0, up ? 0 : -1, 0, 0), l, up ? Corners{0, 2, 0, 0} : Corners{0, 0, 2, 0}, pd);
        if (b->buttonSymbols == QAbstractSpinBox::PlusMinus) {
            p->save();
            p->setPen(QPen(glyph(can), 1.4));
            const QPointF m = QRectF(r).center();
            p->drawLine(m - QPointF(3, 0), m + QPointF(3, 0));
            if (up)
                p->drawLine(m - QPointF(0, 3), m + QPointF(0, 3));
            p->restore();
        } else {
            arrow(p, r, up ? Qt::UpArrow : Qt::DownArrow, glyph(can), 6);
        }
    }
}

void AeroStyle::drawSlider(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionSlider *>(o);
    if (!b)
        return;
    const bool enabled = on(o, State_Enabled), flat = b->orientation == Qt::Horizontal;
    const QRect g = subControlRect(CC_Slider, b, SC_SliderGroove, w), t = subControlRect(CC_Slider, b, SC_SliderHandle, w);
    if ((o->subControls & SC_SliderTickmarks) && b->tickPosition != QSlider::NoTicks) {
        const int len = 11, step = b->tickInterval > 0 ? b->tickInterval : qMax(b->singleStep, 1), span = (flat ? o->rect.width() : o->rect.height()) - len;
        p->save();
        p->setPen(c(0xb0b5bb));
        if ((qint64(b->maximum) - b->minimum) / step <= span / 2)
            for (qint64 v = b->minimum; v <= b->maximum; v += step) {
                const int x = sliderPositionFromValue(b->minimum, b->maximum, int(v), span, b->upsideDown) + len / 2;
                if (b->tickPosition & QSlider::TicksBelow)
                    flat ? p->drawLine(o->rect.x() + x, g.bottom() + 1, o->rect.x() + x, g.bottom() + 4) : p->drawLine(g.right() + 1, o->rect.y() + x, g.right() + 4, o->rect.y() + x);
                if (b->tickPosition & QSlider::TicksAbove)
                    flat ? p->drawLine(o->rect.x() + x, g.top() - 5, o->rect.x() + x, g.top() - 2) : p->drawLine(g.left() - 5, o->rect.y() + x, g.left() - 2, o->rect.y() + x);
            }
        p->restore();
    }
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF bed = flat ? QRectF(g.x() + 1, g.y() + g.height() / 2 - 2, g.width() - 2, 4) : QRectF(g.x() + g.width() / 2 - 2, g.y() + 1, 4, g.height() - 2);
    QLinearGradient bg(bed.topLeft(), flat ? bed.bottomLeft() : bed.topRight());
    bg.setColorAt(0, c(0xb9bec4));
    bg.setColorAt(.3, c(0xe7eaea));
    bg.setColorAt(1, c(0xf3f5f5));
    p->setPen(c(0xa5abb2));
    p->setBrush(bg);
    p->drawRoundedRect(bed.adjusted(.5, .5, -.5, -.5), 1.5, 1.5);
    if (!(o->subControls & SC_SliderHandle)) {
        p->restore();
        return;
    }
    const bool mine = enabled && on(o, State_MouseOver) && (o->activeSubControls & SC_SliderHandle), pressed = enabled && on(o, State_Sunken) && (o->activeSubControls & SC_SliderHandle);
    const qreal h = m_fader->value(w, Hover, mine || (enabled && on(o, State_HasFocus) && on(o, State_KeyboardFocusChange)) ? 1 : 0), d = m_fader->value(w, Down, pressed ? 1 : 0, 50, 240);
    const Plate l = enabled ? mix(mix(normal(), hot(), h), down(), d) : off();
    const bool below = b->tickPosition == QSlider::TicksBelow, above = b->tickPosition == QSlider::TicksAbove;
    if (!below && !above) {
        paint(p, QRectF(t).adjusted(flat ? 0 : 1, flat ? 1 : 0, flat ? 0 : -1, flat ? -1 : 0), l, {2, 2, 2, 2}, d, {}, !flat);
    } else { // with a point towards the scale
        const QRectF q = QRectF(t).adjusted(.5, 1.5, -.5, -1.5);
        QPainterPath s;
        if (flat) {
            const qreal tip = 5, y0 = below ? q.top() : q.bottom(), y1 = below ? q.bottom() : q.top(), k = below ? 1 : -1;
            s.moveTo(q.left(), y0 + k), s.lineTo(q.left() + 1, y0), s.lineTo(q.right() - 1, y0), s.lineTo(q.right(), y0 + k), s.lineTo(q.right(), y1 - k * tip), s.lineTo(q.center().x(), y1), s.lineTo(q.left(), y1 - k * tip);
        } else {
            const qreal tip = 5, x0 = below ? q.left() : q.right(), x1 = below ? q.right() : q.left(), k = below ? 1 : -1;
            s.moveTo(x0, q.top()), s.lineTo(x1 - k * tip, q.top()), s.lineTo(x1, q.center().y()), s.lineTo(x1 - k * tip, q.bottom()), s.lineTo(x0, q.bottom());
        }
        s.closeSubpath();
        QLinearGradient f(q.topLeft(), flat ? q.bottomLeft() : q.topRight());
        f.setColorAt(0, l.a), f.setColorAt(.4999, l.b), f.setColorAt(.5, l.c), f.setColorAt(1, l.d);
        p->setPen(l.border);
        p->setBrush(f);
        p->drawPath(s);
    }
    p->restore();
}

void AeroStyle::drawScrollBar(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionSlider *>(o);
    if (!b)
        return;
    const QRect r = o->rect;
    const bool enabled = on(o, State_Enabled) && b->maximum > b->minimum, flat = b->orientation == Qt::Horizontal, over = enabled && on(o, State_MouseOver);
    QLinearGradient bed(r.topLeft(), flat ? r.bottomLeft() : r.topRight());
    bed.setColorAt(0, c(0xe3e3e3));
    bed.setColorAt(.12, c(0xe9e9e9));
    bed.setColorAt(.5, c(0xf3f3f3));
    bed.setColorAt(1, c(0xf6f6f6));
    p->fillRect(r, bed);
    const qreal near = m_fader->value(w, Widget, over ? 1 : 0, 160, 500);
    for (const auto part : {SC_ScrollBarSubLine, SC_ScrollBarAddLine}) {
        const QRect a = subControlRect(CC_ScrollBar, b, part, w);
        if (!a.isValid() || !(o->subControls & part))
            continue;
        const bool mine = over && (b->activeSubControls & part), pressed = mine && on(o, State_Sunken);
        const qreal h = m_fader->value(w, part == SC_ScrollBarSubLine ? SubLine : AddLine, mine ? 1 : 0), d = m_fader->value(w, part == SC_ScrollBarSubLine ? 20 : 21, pressed ? 1 : 0, 40, 220);
        if (near > 0 || h > 0) {
            p->save();
            p->setOpacity(p->opacity() * qMax(near * .95, h));
            paint(p, flat ? QRectF(a).adjusted(0, 1, 0, 0) : QRectF(a).adjusted(1, 0, 0, 0), mix(mix(plate(0xa9adb3, 0xf5f5f5, 0xececee, 0xdedfe2, 0xcfd0d4), hot(), h), down(), d), {2, 2, 2, 2}, d, {}, !flat);
            p->restore();
        }
        const bool first = part == SC_ScrollBarSubLine, left = first != (o->direction == Qt::RightToLeft);
        arrow(p, a, flat ? (left ? Qt::LeftArrow : Qt::RightArrow) : first ? Qt::UpArrow : Qt::DownArrow, !enabled ? c(0xb9bcc0) : mix(c(0x5c6570), c(0x1a3a5c), h), 7);
    }
    const QRect t = subControlRect(CC_ScrollBar, b, SC_ScrollBarSlider, w);
    if (!enabled || !(o->subControls & SC_ScrollBarSlider) || !t.isValid())
        return;
    const bool pressed = on(o, State_Sunken) && (b->activeSubControls & SC_ScrollBarSlider), mine = pressed || (over && (b->activeSubControls & SC_ScrollBarSlider));
    const qreal h = m_fader->value(w, Thumb, mine ? 1 : 0), d = m_fader->value(w, 22, pressed ? 1 : 0, 40, 260);
    const QRectF q = flat ? QRectF(t).adjusted(0, 1, 0, 0) : QRectF(t).adjusted(1, 0, 0, 0);
    paint(p, q, mix(mix(plate(0x989ba0, 0xf6f6f6, 0xe8e9eb, 0xd8d9dc, 0xc2c4c8), plate(0x3c7fb1, 0xe3f4fc, 0xd6eefb, 0xa9dbf5, 0xa4d5ef), h), plate(0x2c628b, 0xcae9f9, 0xafddf4, 0x7fc3e4, 0x72b3d5), d), {2, 2, 2, 2}, 0, {}, !flat);
    if ((flat ? q.width() : q.height()) > 22) { // three small ridges to grip
        p->save();
        const QPointF m = q.center();
        const QColor dark1 = mix(c(0x7f8388), c(0x3b6b8d), h);
        for (int i = -1; i <= 1; ++i) {
            if (flat) {
                const int x = qRound(m.x()) + i * 3;
                p->fillRect(QRectF(x, m.y() - 3.5, 1, 7), dark1);
                p->fillRect(QRectF(x + 1, m.y() - 3.5, 1, 7), light(.8));
            } else {
                const int y = qRound(m.y()) + i * 3;
                p->fillRect(QRectF(m.x() - 3.5, y, 7, 1), dark1);
                p->fillRect(QRectF(m.x() - 3.5, y + 1, 7, 1), light(.8));
            }
        }
        p->restore();
    }
}

void AeroStyle::drawGroupBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const
{
    const auto *b = qstyleoption_cast<const QStyleOptionGroupBox *>(o);
    if (!b)
        return;
    const QRect label = subControlRect(CC_GroupBox, b, SC_GroupBoxLabel, w), box = subControlRect(CC_GroupBox, b, SC_GroupBoxCheckBox, w);
    const bool hasBox = b->subControls & SC_GroupBoxCheckBox;
    if (b->subControls & SC_GroupBoxFrame) {
        QStyleOptionFrame f;
        f.QStyleOption::operator=(*b);
        f.features = b->features;
        f.lineWidth = b->lineWidth;
        f.midLineWidth = b->midLineWidth;
        f.rect = subControlRect(CC_GroupBox, b, SC_GroupBoxFrame, w);
        p->save();
        if (!b->text.isEmpty() || hasBox) {
            QRegion clip(o->rect);
            clip -= ((hasBox ? box | label : label)).adjusted(-3, -2, 2, 2);
            p->setClipRegion(clip, Qt::IntersectClip);
        }
        proxy()->drawPrimitive(PE_FrameGroupBox, &f, p, w);
        p->restore();
    }
    if ((b->subControls & SC_GroupBoxLabel) && !b->text.isEmpty()) {
        const int flags = Qt::AlignVCenter | Qt::AlignHCenter | Qt::TextShowMnemonic | (styleHint(SH_UnderlineShortcut, o, w, nullptr) ? 0 : Qt::TextHideMnemonic);
        drawItemText(p, label, flags, b->palette, on(o, State_Enabled), b->text, QPalette::WindowText);
    }
    if (hasBox) {
        QStyleOptionButton x;
        x.QStyleOption::operator=(*b);
        x.rect = box;
        proxy()->drawPrimitive(PE_IndicatorCheckBox, &x, p, w);
    }
}
