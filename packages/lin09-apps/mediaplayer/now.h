// SPDX-License-Identifier: GPL-2.0-or-later
// The buttons for playing, and the dark view with the picture, the video or moving lights
#pragma once
#include "player.h"
#include "widgets.h"
#include <QMouseEvent>

class QAudioBuffer;
class QGraphicsOpacityEffect;
class QQuickWidget;
class QTimer;

class VolumeBar : public QWidget
{
    Q_OBJECT
public:
    VolumeBar(bool dark, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override { set(e->position().x()); }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (e->buttons() & Qt::LeftButton)
            set(e->position().x());
    }
    void wheelEvent(QWheelEvent *e) override;

private:
    void set(qreal x);
    bool m_dark;
    Lin09::Hover *m_hover;
};

/// Shuffle, repeat, stop, back, play, forward, volume
class Transport : public QWidget
{
    Q_OBJECT
public:
    explicit Transport(bool dark, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    void state();
    bool m_dark;
    Lin09::SignButton *m_shuffle, *m_repeat, *m_stop, *m_back, *m_next, *m_mute;
    Lin09::RoundButton *m_play;
    VolumeBar *m_volume;
};

/// Pictures that move with the music
class Visual : public QWidget
{
    Q_OBJECT
public:
    explicit Visual(QWidget *parent = nullptr);
    static const QList<QPair<QString, QString>> &kinds(); ///< id and name
    QString kind() const { return m_kind; }
    void setKind(const QString &id);

protected:
    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *) override { run(); }
    void hideEvent(QHideEvent *) override { run(); }

private:
    void run();
    void take(const QAudioBuffer &b);
    void step();
    void flow();
    QString m_kind;
    QTimer *m_timer;
    QList<float> m_wave;
    QList<qreal> m_bars, m_peaks;
    QImage m_flow;
    qreal m_time = 0, m_loud = 0;
};

class NowPlaying : public QWidget
{
    Q_OBJECT
public:
    explicit NowPlaying(QWidget *parent = nullptr);
    Visual *visual() const { return m_visual; }
    QSize videoSize() const; ///< of the film itself
    void setFill(bool on);   ///< without black bars; the edges are cut off

Q_SIGNALS:
    void library();
    void fullScreen();
    void menu(const QPoint &where);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override { wake(); }
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void leaveEvent(QEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void showEvent(QShowEvent *) override;

private:
    void wake();
    void fade(bool on);
    void state();
    QQuickWidget *m_video;
    Visual *m_visual;
    QWidget *m_top, *m_bottom;
    QGraphicsOpacityEffect *m_effects[2];
    QLabel *m_title, *m_time;
    Lin09::SeekBar *m_seek;
    Lin09::SignButton *m_full;
    QTimer *m_sleep, *m_click;
    QVariantAnimation *m_fade;
    QPoint m_press;
    bool m_shown = true, m_moved = false;
};
