// SPDX-License-Identifier: GPL-2.0-or-later
// The parts around the list: preview, library header, view slider and small windows
#pragma once
#include "dialogs.h"
#include "view.h"
#include <QMediaPlayer>
#include <QPlainTextEdit>
#include <QStackedWidget>

class QVideoWidget;
class QAudioOutput;

/// Small signs for the ways to show files: icons in four sizes, list, details, tiles, content, and the preview pane
QIcon viewSign(int which, qreal dpr); ///< 0 extra large ... 7 content, 8 preview pane

/// The slider behind "Change your view"
class ViewPopup : public QWidget
{
    Q_OBJECT
public:
    ViewPopup(FileView::Mode m, int px, QWidget *parent);
    void showAt(const QPoint &topRight);

Q_SIGNALS:
    void picked(FileView::Mode m, int px);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void set(qreal pos, bool send = true);
    qreal m_pos;
    int m_row, m_hover = -1;
    bool m_drag = false;
};

/// "Documents library", its folders and "Arrange by"
class LibraryHeader : public QWidget
{
    Q_OBJECT
public:
    explicit LibraryHeader(QWidget *parent = nullptr);
    void show(const QString &title, int places, const QString &arranged); ///< @p arranged is the text on the button
    std::function<void(QMenu *)> fillMenu;

Q_SIGNALS:
    void locations();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title;
    Lin09::Link *m_link;
    QToolButton *m_arrange;
    QLabel *m_by, *m_includes;
};

/// "Search again in:" under the results
class AgainBar : public QWidget
{
    Q_OBJECT
public:
    explicit AgainBar(QWidget *parent = nullptr);

Q_SIGNALS:
    void again(int what); ///< 0 libraries, 1 computer, 2 internet, 3 file contents

protected:
    void paintEvent(QPaintEvent *) override;
};

class PreviewPane : public QWidget
{
    Q_OBJECT
public:
    explicit PreviewPane(QWidget *parent = nullptr);
    void show(const Entry *e, int selected);
    void stop();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    void say(const QString &t);
    void picture(const QImage &i);
    void load();
    QStackedWidget *m_stack;
    QLabel *m_text;
    QWidget *m_picture;
    QPlainTextEdit *m_plain;
    QWidget *m_media = nullptr;
    QMediaPlayer *m_player = nullptr;
    QVideoWidget *m_video = nullptr;
    QImage m_image;
    KFileItem m_item;
    QUrl m_url;
    int m_asked = 0;
    QTimer m_later;
};

void editLibrary(const QString &id, QWidget *window, std::function<void()> changed);
void renameLibrary(const QString &id, const QString &name, QWidget *window, std::function<void()> changed);
void deleteLibrary(const QString &id, QWidget *window, std::function<void()> changed); ///< asks first
void driveProperties(const Drive &d, QWidget *window);
bool chooseColumns(QList<int> &columns, QWidget *window);
