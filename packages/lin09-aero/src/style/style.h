// SPDX-License-Identifier: GPL-2.0-or-later
// The widget style "Lin09": buttons, menus, lists and bars in the manner of Aero.
// What isn't drawn here comes from Qt's own Fusion style.
#pragma once
#include <QProxyStyle>

class Fader;
class PopupShadows;

class AeroStyle : public QProxyStyle
{
    Q_OBJECT
public:
    AeroStyle();

    void polish(QWidget *w) override;
    void unpolish(QWidget *w) override;
    void polish(QApplication *app) override;
    void unpolish(QApplication *app) override;
    using QProxyStyle::polish;

    int pixelMetric(PixelMetric m, const QStyleOption *o, const QWidget *w) const override;
    int styleHint(StyleHint h, const QStyleOption *o, const QWidget *w, QStyleHintReturn *r) const override;
    QSize sizeFromContents(ContentsType t, const QStyleOption *o, const QSize &s, const QWidget *w) const override;
    QRect subElementRect(SubElement e, const QStyleOption *o, const QWidget *w) const override;
    QRect subControlRect(ComplexControl c, const QStyleOptionComplex *o, SubControl s, const QWidget *w) const override;

    void drawPrimitive(PrimitiveElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override;
    void drawControl(ControlElement e, const QStyleOption *o, QPainter *p, const QWidget *w) const override;
    void drawComplexControl(ComplexControl c, const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const override;

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void drawPushButton(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawMenuItem(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawMenuBarItem(const QStyleOption *o, QPainter *p, const QWidget *w, bool empty) const;
    void drawTab(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawHeader(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawProgress(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawItem(const QStyleOption *o, QPainter *p, const QWidget *w) const;
    void drawToolButton(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;
    void drawComboBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;
    void drawSpinBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;
    void drawSlider(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;
    void drawScrollBar(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;
    void drawGroupBox(const QStyleOptionComplex *o, QPainter *p, const QWidget *w) const;

    Fader *m_fader;
    PopupShadows *m_shadows;
    bool m_underline = false; // the letters for the keyboard show while Alt is down
};
