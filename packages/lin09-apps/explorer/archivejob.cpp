// SPDX-License-Identifier: GPL-2.0-or-later
#include "archivejob.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QStringDecoder>
#include <QThread>
#include <QUrl>
#include <archive.h>
#include <archive_entry.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

using Reader = std::unique_ptr<archive, decltype(&archive_read_free)>;
using Writer = std::unique_ptr<archive, decltype(&archive_write_free)>;

/// Texts of libarchive. Names in old zip files are in the character set of DOS
static QString nameOf(const char *raw)
{
    if (!raw)
        return {};
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString name = utf8(raw);
    if (!utf8.hasError())
        return name;
    static const bool east = QList{QLocale::Hungarian, QLocale::Polish, QLocale::Czech, QLocale::Slovak, QLocale::Slovenian, QLocale::Croatian, QLocale::Romanian}.contains(QLocale::system().language());
    QStringDecoder dos(east ? "IBM852" : "IBM850");
    return dos.isValid() ? QString(dos(raw)) : QString::fromLatin1(raw);
}

static QString nameOf(archive_entry *e)
{
    const auto *name = archive_entry_pathname_utf8(e);
    return name ? QString::fromUtf8(name) : nameOf(archive_entry_pathname(e));
}

/// A path that stays inside of the folder; empty for one that points out of it
static QString inside(QString name)
{
    name.replace('\\', '/');
    while (name.startsWith('/'))
        name.remove(0, 1);
    name = QDir::cleanPath(name);
    return name == "." || name == ".." || name.startsWith("../") ? QString() : name;
}

static Reader open(const QString &file, const QString &password, bool single)
{
    Reader in(archive_read_new(), archive_read_free);
    archive_read_support_filter_all(in.get());
    single ? archive_read_support_format_raw(in.get()) : archive_read_support_format_all(in.get());
    if (!password.isEmpty())
        archive_read_add_passphrase(in.get(), password.toUtf8().constData());
    archive_read_open_filename(in.get(), QFile::encodeName(file).constData(), 1 << 18);
    return in;
}

ArchiveJob::ArchiveJob(const QString &archive) : m_archive(archive) { setCapabilities(KJob::Killable); }

ArchiveJob *ArchiveJob::pack(const QStringList &files, const QString &archive)
{
    auto *j = new ArchiveJob(archive);
    j->m_files = files;
    return j;
}

ArchiveJob *ArchiveJob::unpack(const QString &archive, const QString &folder, const QString &password)
{
    auto *j = new ArchiveJob(archive);
    j->m_folder = folder;
    j->m_password = password;
    return j;
}

ArchiveJob::~ArchiveJob()
{
    m_cancel = true;
    if (m_thread)
        m_thread->wait();
}

bool ArchiveJob::doKill()
{
    m_cancel = true;
    if (m_thread)
        m_thread->wait();
    return true;
}

void ArchiveJob::start()
{
    const auto address = [](const QString &path) { return QUrl::fromLocalFile(path).toString(); };
    if (m_files.isEmpty())
        Q_EMIT description(this, "Extracting", {"From", address(m_archive)}, {"To", address(m_folder + "/x")});
    else
        Q_EMIT description(this, "Compressing", {"From", address(m_files[0])}, {"To", address(m_archive)});
    m_thread = QThread::create([this] { m_files.isEmpty() ? unpackAll() : packAll(); });
    m_thread->setParent(this);
    connect(m_thread, &QThread::finished, this, [this] {
        if (isFinished())
            return;
        setError(m_code);
        setErrorText(m_text);
        emitResult();
    });
    m_thread->start();
}

void ArchiveJob::stop(int code, const QString &text)
{
    if (!m_code)
        m_code = code, m_text = text;
}

/// Tells the window how far it is, about eight times a second
void ArchiveJob::tell(qint64 bytes, qint64 items, const QString &file)
{
    m_done = bytes, m_items = items;
    if (m_told.isValid() && m_told.elapsed() < 120)
        return;
    m_told.start();
    const auto speed = m_clock.elapsed() > 500 ? bytes * 1000 / m_clock.elapsed() : 0;
    QMetaObject::invokeMethod(this, [this, bytes, items, speed, file] {
        if (isFinished())
            return;
        setProcessedAmount(KJob::Files, items);
        setProcessedAmount(KJob::Bytes, bytes);
        if (speed)
            emitSpeed(speed);
        if (!file.isEmpty())
            Q_EMIT infoMessage(this, file);
    });
}

// ---------------------------------------------------------------- packing

void ArchiveJob::packAll()
{
    QStringList all;
    qint64 size = 0;
    const auto add = [&](const QFileInfo &f) {
        all << f.filePath();
        if (f.isFile() && !f.isSymLink())
            size += f.size();
    };
    for (const auto &file : std::as_const(m_files)) {
        const QFileInfo f(file);
        add(f);
        if (!f.isDir() || f.isSymLink())
            continue;
        QDirIterator it(file, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext() && !m_cancel)
            add(it.nextFileInfo());
    }
    QMetaObject::invokeMethod(this, [this, n = all.size(), size] {
        setTotalAmount(KJob::Files, n);
        setTotalAmount(KJob::Bytes, size);
        setProgressUnit(size ? KJob::Bytes : KJob::Files);
    });
    m_clock.start();

    const auto part = m_archive + ".part";
    Writer out(archive_write_new(), archive_write_free);
    archive_write_set_format_zip(out.get());
    archive_write_set_options(out.get(), "zip:hdrcharset=UTF-8");
    if (archive_write_open_filename(out.get(), QFile::encodeName(part).constData()) != ARCHIVE_OK)
        return stop(Failed, "The folder can't be written to.");
    const auto base = QFileInfo(m_files[0]).path() + '/';
    for (const auto &file : std::as_const(all)) {
        if (m_cancel || !write(out.get(), file, file.mid(base == "//" ? 1 : base.size())))
            break;
        tell(m_done, m_items + 1, file);
    }
    if (!m_cancel && !m_code && archive_write_close(out.get()) != ARCHIVE_OK)
        stop(Failed, nameOf(archive_error_string(out.get())));
    out.reset();
    if (m_cancel || m_code || !QFile::rename(part, m_archive)) {
        QFile::remove(part);
        stop(Failed, "The folder can't be written to.");
    }
}

bool ArchiveJob::write(archive *out, const QString &file, const QString &name)
{
    const auto path = QFile::encodeName(file);
    struct stat about;
    if (lstat(path.constData(), &about) != 0)
        return true; // it is gone in the meantime
    if (!S_ISREG(about.st_mode) && !S_ISDIR(about.st_mode) && !S_ISLNK(about.st_mode))
        return true;
    QFile f(file);
    if (S_ISREG(about.st_mode) && !f.open(QIODevice::ReadOnly))
        return stop(Failed, "You don't have permission to read \"" + name + "\"."), false;
    const std::unique_ptr<archive_entry, decltype(&archive_entry_free)> e(archive_entry_new(), archive_entry_free);
    archive_entry_copy_stat(e.get(), &about);
    archive_entry_set_pathname_utf8(e.get(), (name + (S_ISDIR(about.st_mode) ? "/" : "")).toUtf8().constData());
    if (S_ISLNK(about.st_mode)) {
        QByteArray to(4096, 0);
        to.truncate(qMax<ssize_t>(0, readlink(path.constData(), to.data(), to.size())));
        archive_entry_set_symlink_utf8(e.get(), to.constData());
        archive_entry_set_size(e.get(), 0);
    }
    const auto failed = [&] { return stop(Failed, nameOf(archive_error_string(out))), false; };
    if (archive_write_header(out, e.get()) < ARCHIVE_WARN)
        return failed();
    QByteArray block(1 << 18, Qt::Uninitialized);
    while (f.isOpen() && !m_cancel) {
        const auto n = f.read(block.data(), block.size());
        if (n < 0)
            return stop(Failed, "\"" + name + "\" can't be read."), false;
        if (n == 0)
            break;
        if (archive_write_data(out, block.constData(), size_t(n)) < 0)
            return failed();
        tell(m_done + n, m_items, file);
    }
    return true;
}

// ---------------------------------------------------------------- unpacking

void ArchiveJob::unpackAll()
{
    const QFileInfo about(m_archive);
    QMetaObject::invokeMethod(this, [this, size = about.size()] { setTotalAmount(KJob::Bytes, size); });
    m_clock.start();
    // a single file that is packed, such as "letter.txt.gz"
    static const QStringList packed{"gz", "bz2", "xz", "zst", "lzma", "lz4", "z"};
    const auto suffix = about.suffix().toLower();
    const bool single = packed.contains(suffix) && !about.completeBaseName().endsWith(".tar", Qt::CaseInsensitive);
    // the list of a zip file is at its end and quick to read
    if (suffix == "zip" || suffix == "7z") {
        auto in = open(m_archive, m_password, false);
        archive_entry *e;
        qint64 n = 0;
        for (int r; !m_cancel && (r = archive_read_next_header(in.get(), &e)) != ARCHIVE_EOF && r >= ARCHIVE_WARN;)
            ++n;
        QMetaObject::invokeMethod(this, [this, n] { setTotalAmount(KJob::Files, n); });
    }

    const auto base = QFileInfo(m_folder).canonicalFilePath() + '/'; // without links, so that a link inside of the archive can't lead out of it
    auto in = open(m_archive, m_password, single);
    Writer out(archive_write_disk_new(), archive_write_free);
    archive_write_disk_set_options(out.get(), ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_UNLINK | ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SECURE_NODOTDOT);
    const auto failed = [this](archive *a) {
        const auto text = nameOf(archive_error_string(a));
        const bool secret = text.contains("passphrase", Qt::CaseInsensitive) || text.contains("encrypt", Qt::CaseInsensitive) || text.contains("password", Qt::CaseInsensitive);
        stop(secret ? NeedsPassword : Failed, text);
    };
    auto all = Answer::Replace; // or what is to be done with every file that is there already
    bool asked = false;
    archive_entry *e;
    for (int r; !m_cancel && !m_code && (r = archive_read_next_header(in.get(), &e)) != ARCHIVE_EOF; tell(archive_filter_bytes(in.get(), -1), m_items + 1)) {
        if (r < ARCHIVE_WARN) {
            failed(in.get());
            break;
        }
        const auto name = inside(single ? about.completeBaseName() : nameOf(e));
        if (name.isEmpty())
            continue;
        if (archive_entry_is_data_encrypted(e) && m_password.isEmpty()) {
            stop(NeedsPassword, name);
            break;
        }
        const auto to = base + name;
        const bool dir = archive_entry_filetype(e) == AE_IFDIR;
        if (const QFileInfo old(to); !dir && (old.exists() || old.isSymLink())) {
            auto answer = all;
            if (!asked && exists)
                QMetaObject::invokeMethod(this, [&] { answer = exists(to); }, Qt::BlockingQueuedConnection);
            if (answer == Answer::Cancel) {
                stop(KJob::KilledJobError, {});
                break;
            }
            if (answer == Answer::ReplaceAll || answer == Answer::SkipAll)
                asked = true, all = answer;
            if (answer == Answer::Skip || answer == Answer::SkipAll)
                continue;
        }
        archive_entry_copy_pathname(e, QFile::encodeName(to).constData());
        if (const auto *link = archive_entry_hardlink(e))
            archive_entry_copy_hardlink(e, QFile::encodeName(base + inside(nameOf(link))).constData());
        if (archive_write_header(out.get(), e) < ARCHIVE_WARN) {
            failed(out.get());
            break;
        }
        const void *data;
        size_t size;
        la_int64_t at;
        while (!m_cancel && !m_code && (r = archive_read_data_block(in.get(), &data, &size, &at)) != ARCHIVE_EOF) {
            if (r < ARCHIVE_WARN)
                failed(in.get());
            else if (archive_write_data_block(out.get(), data, size, at) < ARCHIVE_WARN)
                failed(out.get());
            else
                tell(archive_filter_bytes(in.get(), -1), m_items, to);
        }
        archive_write_finish_entry(out.get());
        if ((m_cancel || m_code) && !dir)
            QFile::remove(to); // half a file helps nobody
    }
}
