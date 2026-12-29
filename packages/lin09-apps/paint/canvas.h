// SPDX-License-Identifier: GPL-2.0-or-later
// The sheet of Paint: tools, shapes, selection, text, undo
#pragma once
#include <QImage>
#include <QPainterPath>
#include <QPointer>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

enum class Tool { Pencil, Fill, Text, Eraser, Picker, Magnifier, Brush, Shape, SelectRect, SelectFree };
enum class BrushKind { Brush, Calligraphy1, Calligraphy2, Airbrush, Oil, Crayon, Marker, Pencil, Watercolor };
struct ShapeInfo {
    const char *name;
    QPainterPath path; ///< in a box from 0,0 to 1,1; empty for line, curve and polygon
};
const QList<ShapeInfo> &shapes();
constexpr int ShapeLine = 0, ShapeCurve = 1, ShapePolygon = 5;

class Canvas : public QWidget
{
    Q_OBJECT
public:
    explicit Canvas(QWidget *parent = nullptr);
    void setImage(const QImage &img);          ///< a new document
    QImage image();                            ///< with everything that still floats put down
    void replace(const QImage &img);           ///< one step that can be undone
    QSize imageSize() const { return m_img.size(); }

    void setTool(Tool t);
    Tool tool() const { return m_tool; }
    void setBrush(BrushKind b) { m_brush = b; setTool(Tool::Brush); }
    void setShape(int i) { setTool(Tool::Shape); m_shape = i; }
    void setWidth(int w) { m_width = w; restyle(); }
    int lineWidth() const { return m_width; }
    void setOutline(int kind) { m_outline = kind; restyle(); } ///< 0 none, 1 solid, 2 crayon, 3 marker, 4 watercolour
    void setFill(int kind) { m_fill = kind; restyle(); }
    QColor color1 = Qt::black, color2 = Qt::white;
    void colorsChanged() { restyle(); }
    void setTransparentSelection(bool on) { m_transparent = on; restyle(); }

    qreal zoom() const { return m_zoom; }
    void setZoom(qreal z, const QPointF &fixed = {-1, -1});
    bool grid = false;

    bool canUndo() const { return !m_undo.isEmpty() || m_floating; }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void undo();
    void redo();

    bool hasSelection() const { return m_floating && m_kind == Tool::SelectRect; }
    void selectAll();
    void invertSelection();
    void removeSelection();
    QImage selected() const;
    void paste(const QImage &img);
    void crop();
    void turn(int degrees);
    void flip(bool horizontal);
    void resizeImage(const QSize &size, qreal skewX, qreal skewY);
    void putDown();                            ///< selection, shape or text becomes part of the picture
    QTextEdit *textEdit() const { return m_text; }
    bool textOpaque = false;
    QSize sizeHint() const override;

Q_SIGNALS:
    void changed();                            ///< undo, redo, selection
    void modified();
    void cursorAt(const QPoint &p);            ///< -1,-1 outside
    void sizing(const QSize &s);               ///< size of the selection or shape, empty for none
    void picked(const QColor &c, bool second);
    void toolDone();                           ///< the picker goes back to the tool before it
    void zoomed(qreal z);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void tabletEvent(QTabletEvent *e) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct Step {
        QRect rect;
        QImage before, after;
        bool whole; ///< size changed: the full pictures
    };
    static constexpr int Margin = 5;
    QPointF toImage(const QPointF &w) const { return (w - QPointF(Margin, Margin)) / m_zoom; }
    QRectF toWidget(const QRectF &i) const { return {i.x() * m_zoom + Margin, i.y() * m_zoom + Margin, i.width() * m_zoom, i.height() * m_zoom}; }
    void press(const QPointF &p, Qt::MouseButton b, Qt::KeyboardModifiers mod, qreal pressure);
    void move(const QPointF &p, Qt::KeyboardModifiers mod, qreal pressure);
    void release(const QPointF &p, Qt::KeyboardModifiers mod);
    void commit(const QRect &r, const QImage &before);
    void push(Step s);
    void beginStroke();
    void stroke(const QPointF &a, const QPointF &b, qreal pressure);
    void endStroke();
    void fill(const QPoint &p, const QColor &c);
    int handleAt(const QPointF &w) const;
    QList<QRectF> handles() const;
    void restyle();
    void floatImage(const QImage &img, const QRectF &r);
    void paintShape(QPainter *p) const;
    void startText(const QRectF &r);
    void updateCursor(const QPointF &w);
    void grow();

    QImage m_img;
    QList<Step> m_undo, m_redo;
    Tool m_tool = Tool::Pencil;
    BrushKind m_brush = BrushKind::Brush;
    int m_shape = 0, m_width = 3, m_outline = 1, m_fill = 0;
    qreal m_zoom = 1;
    bool m_transparent = false;

    // the running stroke
    QImage m_raw, m_shown;
    QRect m_dirty;
    qreal m_opacity = 1;
    bool m_down = false, m_second = false, m_tablet = false;
    QPointF m_last, m_start;
    QList<QPointF> m_bristles;
    QTimer m_spray;

    // what floats above the picture: selection, shape or text
    bool m_floating = false;
    Tool m_kind = Tool::SelectRect;
    QRectF m_rect;
    QImage m_sel;              ///< the selected pixels
    QPainterPath m_selPath;    ///< free-form, in the coordinates of the picture
    bool m_lifted = false;     ///< the pixels have been cut out of the picture
    QImage m_beforeLift;
    bool m_mirrorX = false, m_mirrorY = false;
    QList<QPointF> m_points;   ///< line, curve, polygon
    bool m_closed = false;
    int m_grab = -1;           ///< 0-7 handles, 8 inside, 9 making a new one, 10+ points
    QRectF m_grabRect;
    QPointF m_grabPos;
    int m_paper = -1;          ///< handles of the sheet: 0 right, 1 bottom, 2 corner
    QSize m_paperSize;
    QPointer<QTextEdit> m_text;
    QTimer m_ants;
    int m_antsPhase = 0;
};
