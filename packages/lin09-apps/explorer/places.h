// SPDX-License-Identifier: GPL-2.0-or-later
// Addresses, their names, libraries and drives
#pragma once
#include "widgets.h"
#include <KFilePlacesModel>
#include <QElapsedTimer>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <optional>

namespace Places
{
struct Library {
    QString id, name, icon, kind; ///< kind: documents, music, pictures, videos or empty
    QList<QUrl> folders;          ///< new files go to the first one
};
QList<Library> libraries();
Library library(const QString &id);
void save(const Library &l);
void addLibrary(const QString &name);
void removeLibrary(const QString &id);
bool renameLibrary(const QString &id, const QString &name); ///< not if there is one with this name
void restoreLibraries();
QString libraryOf(const QUrl &url); ///< the library that a local folder belongs to

inline QUrl computer() { return QUrl("computer:/"); }
inline QUrl librariesUrl() { return QUrl("libraries:/"); }
inline QUrl games() { return QUrl("games:/"); }
inline QUrl trash() { return QUrl("trash:/"); }
inline QUrl network() { return QUrl("remote:/"); }
inline QUrl recent() { return QUrl("recentlyused:/locations"); }
QUrl libraryUrl(const QString &id);
QUrl home();
QUrl desktop();
QUrl downloads();

bool same(const QUrl &a, const QUrl &b);
QUrl clean(const QUrl &url);                   ///< without a slash at the end, desktop:/ made local
QString userName();
QString name(const QUrl &url);                 ///< "Documents", "Local Disk (/)"
QString iconName(const QUrl &url);
QString archiveFile(const QUrl &url);          ///< the archive on the disk, for addresses inside of one
bool ofDevice(const QUrl &url);                ///< in a phone, a player or a camera
/// What a folder is for ("music"), when the user has said so in its properties. It decides how the Explorer shows it.
QString folderKind(const QUrl &folder);
bool folderKindBelow(const QUrl &folder); ///< the folders in it are for the same
void setFolderKind(const QUrl &folder, const QString &kind, bool below);
bool writable(const QUrl &folder);             ///< false for a CD, for example. These two do not ask the drive, which could take long.
bool removable(const QUrl &file);              ///< it can be moved away and deleted
QList<Lin09::Crumb> crumbs(const QUrl &url, const QString &library = {});
QString toText(const QUrl &url);               ///< for the address bar
QUrl fromText(const QString &text, const QUrl &current);
QUrl search(const QUrl &where, const QString &text, bool contents = false);
}

struct Drive {
    enum Kind { Disk, Removable, Optical, Device, Network };
    QString name, icon, type;
    QString id, disk; ///< the names of the device in Solid, and of the disk or stick that it is a part of
    QUrl url;
    Kind kind = Disk;
    bool mounted = false, ejectable = false;
    bool locked = false; ///< encrypted, and its password was not typed yet
    bool empty = false;  ///< a drive for discs without a disc
    QPersistentModelIndex index;
    struct Space {
        qint64 total = -1, free = -1;
        QString fileSystem, device; ///< "FAT32", "/dev/sda1"
    } space; ///< as far as it is known, see Drives::measure()
};

/// Everything that can be plugged in, from Solid by way of KFilePlacesModel
class Drives : public QObject
{
    Q_OBJECT
public:
    static Drives *self();
    QList<Drive> list();
    Drive forPath(const QString &path);
    Drive of(const QUrl &url); ///< the same for any address; one in the network has no drive
    void measure(); ///< asks for the free space; changed() follows when it is not the same any more
    void measure(const Drive &d, QObject *context, std::function<void(const Drive &)> then); ///< waits for the answer, but not longer than a second
    void open(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then); ///< mounts it first when necessary, and asks for a disc
    void found(const QUrl &asked, const QUrl &real); ///< a phone was opened and has told its real address
    bool expects(const Drive &d) const { return m_expected.contains(d.disk); } ///< a window waits for this disc already
    void eject(const Drive &d, QWidget *window); ///< the whole stick when it has several parts
    void add(const QString &name, const QUrl &folder); ///< a folder in the network
    void remove(const Drive &d);

Q_SIGNALS:
    void changed();
    void measured(const QString &path);

private:
    Drives();
    KFilePlacesModel *m_model;
    QList<Drive> m_list;
    bool m_fresh = false;
    QTimer m_later; ///< until changed(), because changes come in groups
    QHash<QString, Drive::Space> m_space;
    QHash<QString, QElapsedTimer> m_measured;
    QSet<QString> m_measuring;
    struct Wait {
        QPersistentModelIndex index;
        std::function<void(const QUrl &)> then;
        QPointer<QWidget> window;
        bool late = false; ///< D-Bus gave up, the drive did not
    };
    void askForDisc(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then);
    void findCamera(const Drive &d, QWidget *window, std::function<void(const QUrl &)> then);
    QHash<QString, QUrl> m_found; ///< the addresses of phones and cameras by the name of the device
    QStringList m_expected;       ///< drives that a window wants to have a disc in
    Wait drop(int n);
    void ready(int n);
    void giveUp(bool late, const QString &why);
    QList<Wait> m_waits; ///< drives that were opened and are not mounted yet
    struct Ejecting {
        QString disk, name;
        QPointer<QWidget> window;
        bool stick = false; ///< there is a message when a stick can be pulled out
    };
    void ejected();
    void stays(const QString &why);
    QList<Ejecting> m_ejecting; ///< drives that are being closed
    std::optional<Ejecting> m_stays; ///< a drive that could not be closed; KFilePlacesModel says why right after that. Empty for its other parts.
};
