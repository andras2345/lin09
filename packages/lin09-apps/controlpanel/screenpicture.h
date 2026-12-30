// SPDX-License-Identifier: GPL-2.0-or-later
// The whole screen in small, as it looks with another size of text and other items
#pragma once
#include <QHash>
#include <QPixmap>
#include <QWidget>
#include <memory>

class QTimer;
class QVariantAnimation;

/// The user's own background, icons, gadgets and taskbar, and an Explorer window. All of it is painted with the real parts,
/// at the size that the option gives them. Where the pointer is, a lens shows the real size.
class ScreenPicture : public QWidget
{
    Q_OBJECT
public:
    explicit ScreenPicture(QWidget *parent = nullptr);
    ~ScreenPicture() override;
    /// @p main: the display that has the taskbar and the icons
    void setDisplay(const QSize &pixels, bool main);
    void setScale(qreal scale); ///< goes over to it softly
    /// Paints these too as soon as there is time, so that they are ready when they are wanted
    void prepare(const QList<qreal> &scales);
    QSize sizeHint() const override { return fitted(440).size(); }
    QSize minimumSizeHint() const override { return fitted(240).size(); }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return fitted(w).height(); }

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void enterEvent(QEnterEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *) override;
    void changeEvent(QEvent *e) override;

private:
    struct Desk;
    QRect fitted(int width) const; ///< the place of the picture, with the shape of the display
    QImage whole(qreal scale);     ///< every pixel of the display
    QPixmap small(qreal scale);
    void forget();
    void prepareNext();
    void lensAt(const QPointF &p);
    std::unique_ptr<Desk> m_desk;
    QSize m_pixels{1366, 768};
    bool m_main = true;
    qreal m_scale = 0, m_large = 0; ///< shown; the one that m_whole is for
    QImage m_wall, m_soft, m_whole;
    qreal m_wallScale = 0;
    QHash<int, QPixmap> m_small; ///< by percent
    QList<qreal> m_wanted;
    QPixmap m_before;
    QVariantAnimation *m_change, *m_lens;
    QTimer *m_rest; ///< after a finger, the lens goes away by itself
    QPointF m_at;
};
