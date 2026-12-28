#include "photointake.h"
#include "workers.h"
#include "fitsparser.h"
#include "fitsscanner.h"
#include "pathrules.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <QtConcurrent>
#include <algorithm>
#include <filesystem>
#include <system_error>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

namespace {

const QStringList kSortedFolders = { "lights", "darks", "flats", "biases", "bias", "stacked", "Stacked", "rejected" };
const QSet<QString> kLeaveAlone  = { "lights", "darks", "flats", "biases", "bias", "stacked", "rejected", "process" };
constexpr qint64 kSpareBytes = 200LL * 1024 * 1024;

constexpr int kRestSeconds = 45;
constexpr int kDateSlackSeconds = 2;

bool stopped(const QAtomicInt *cancelled)
{
    return cancelled && cancelled->loadRelaxed();
}

bool onOneDisk(const QString &file, const QString &folder)
{
#ifdef Q_OS_UNIX
    struct stat a, b;
    return ::stat(QFile::encodeName(file).constData(), &a) != 0 || ::stat(QFile::encodeName(folder).constData(), &b) != 0
        || a.st_dev == b.st_dev;
#else
    return QStorageInfo(QFileInfo(file).absolutePath()).rootPath() == QStorageInfo(folder).rootPath();
#endif
}

bool stillBeingWritten(const QFileInfo &info, int restSeconds)
{
    return restSeconds > 0 && qAbs(info.lastModified().secsTo(QDateTime::currentDateTime())) < restSeconds;
}

bool isPhoto(const QString &name)
{
    return name.endsWith(QLatin1String(".fit"), Qt::CaseInsensitive)
        || name.endsWith(QLatin1String(".fits"), Qt::CaseInsensitive);
}

bool isJpeg(const QString &name)
{
    return name.endsWith(QLatin1String(".jpg"), Qt::CaseInsensitive)
        || name.endsWith(QLatin1String(".jpeg"), Qt::CaseInsensitive);
}

bool isMeasurement(const QString &name)
{
    return name.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive);
}

bool inSetAside(const QString &folder, const QString &file)
{
    if (!file.contains(QLatin1String(" Duplicates"))) return false;
    for (QString at = QFileInfo(file).absolutePath(); at.size() > folder.size(); at = QFileInfo(at).absolutePath())
        if (PathRules::holdsCopies(at)) return true;
    return false;
}

QString withoutNumber(const QString &file)
{
    static const QRegularExpression numbered(QStringLiteral("^(.+)_\\d{1,5}(\\.[^./]+)$"));
    const auto match = numbered.match(file);
    return match.hasMatch() ? match.captured(1) + match.captured(2) : QString();
}

QStringList filesUnder(const QString &folder, const QAtomicInt &cancelled)
{
    QStringList files;
    QDirIterator it(folder, QDir::Files | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (!cancelled.loadRelaxed() && it.hasNext()) {
        const QString file = it.next();
        if (!inSetAside(folder, file)) files << file;
    }
    files.sort();
    return files;
}

QStringList allUnder(const QString &folder, const QAtomicInt *cancelled)
{
    QStringList files;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (!stopped(cancelled) && it.hasNext()) files << it.next();
    files.sort();
    return files;
}

void removeEmpty(const QString &folder)
{
    const QStringList inside = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : inside) removeEmpty(folder + '/' + name);
    QDir().rmdir(folder);
}

QString objectOf(const QString &folder)
{
    QDir dir(folder);
    if (kLeaveAlone.contains(dir.dirName().toLower()))
        dir.setPath(QFileInfo(folder).absolutePath());
    QString name = dir.dirName();
    if (name.endsWith(QLatin1String("_sub"), Qt::CaseInsensitive))
        name.chop(4);
    return name;
}

QString telescopeKey(const QString &folder)
{
    QString base = folder;
    if (kLeaveAlone.contains(QDir(base).dirName().toLower()))
        base = QFileInfo(base).absolutePath();
    if (base.endsWith(QLatin1String("_sub"), Qt::CaseInsensitive))
        base.chop(4);
    return base;
}

QSet<QString> telescopeFolders(const QStringList &files)
{
    QSet<QString> keys;
    for (const QString &file : files)
        if (isPhoto(file))
            keys.insert(telescopeKey(QFileInfo(file).absolutePath()));
    return keys;
}

bool isStack(const QHash<QString, QVariant> &header, const QString &name)
{
    return name.startsWith(QLatin1String("Stacked_")) || name.startsWith(QLatin1String("DSO_Stacked_"))
        || FitsScanner::metadataIndicatesStacking(header);
}

QString plainName(const QString &object)
{
    QString name = object.simplified().toLower();
    name.remove(' ');
    if (name.endsWith(QLatin1String("_mosaic"))) name.chop(7);
    return name;
}

QString objectIn(const QHash<QString, QVariant> &header)
{
    const QString name = PathRules::folderName(header.value(QStringLiteral("OBJECT")).toString());
    return name.compare(QLatin1String("unknown"), Qt::CaseInsensitive) == 0 ? QString() : name;
}

struct Frame { QString path; QString type; bool stack; bool unsure; QString object; };

Frame frameAt(const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    const auto header = FitsParser::parseHeader(path);
    const auto kind = FitsScanner::detectFrameType(header, name);
    const bool stack = kind.frameType == QLatin1String("LIGHT") && isStack(header, name);
    return { path, kind.frameType, stack, !stack && kind.method == QLatin1String("assumed"), objectIn(header) };
}

QString sirilFolder(const QString &type)
{
    static const QHash<QString, QString> names = { { "LIGHT", "lights" }, { "DARK", "darks" },
                                                   { "FLAT", "flats" }, { "BIAS", "biases" } };
    return names.value(type);
}

bool isSettled(const QString &relativeFolder)
{
    const QStringList steps = relativeFolder.split('/');
    return std::any_of(steps.begin(), steps.end(),
                       [](const QString &step) { return kLeaveAlone.contains(step.toLower()); });
}

QString pictureKey(const QString &file)
{
    const QFileInfo info(file);
    QString base = info.completeBaseName();
    if (base.endsWith(QLatin1String("_thn"), Qt::CaseInsensitive)) base.chop(4);
    return info.absolutePath() + '/' + base;
}

bool fromTelescope(const QString &jpeg, const QString &object, const QHash<QString, QSet<QString>> &photos)
{
    const auto found = photos.constFind(object);
    if (found == photos.cend()) return false;
    const QString name = QFileInfo(jpeg).completeBaseName();
    static const QStringList starts { "Light_", "Stacked_", "DSO_Stacked_" };
    if (std::any_of(starts.begin(), starts.end(), [&](const QString &start) { return name.startsWith(start); })) return true;
    return found->contains(name.endsWith(QLatin1String("_thn"), Qt::CaseInsensitive) ? name.chopped(4) : name);
}

QString jpegTarget(const QString &photosFolder, const QString &relative)
{
    return QDir(PhotoIntake::jpegFolderFor(photosFolder)).filePath(relative);
}

QString numberedName(const QFileInfo &info, int number)
{
    const QString ending = info.suffix().isEmpty() ? QString() : '.' + info.suffix();
    return info.dir().filePath(QString("%1_%2").arg(info.completeBaseName()).arg(number) + ending);
}

bool hasSortedPhotos(const QString &folder)
{
    static const QStringList names { "lights", "darks", "flats", "biases" };
    return std::any_of(names.begin(), names.end(),
                       [&](const QString &name) { return QFileInfo(folder + '/' + name).isDir(); });
}

void dropOldMark(const QString &photo)
{
    if (isPhoto(photo) && !QFileInfo::exists(photo)) QFile::remove(photo + QStringLiteral(".mrj"));
}

bool isUnfinishedCopy(const QString &copy, const QString &source, const QAtomicInt &cancelled)
{
    QFile a(copy), b(source);
    if (!QFileInfo(copy).isFile() || QFileInfo(copy).isSymLink() || a.size() >= b.size()) return false;
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly)) return false;
    while (!a.atEnd()) {
        if (cancelled.loadRelaxed()) return false;
        const QByteArray left = a.read(1024 * 1024);
        if (left.isEmpty() || left != b.read(left.size())) return false;
    }
    return a.error() == QFileDevice::NoError;
}

bool sameFile(const QString &file, const QString &copy, const QAtomicInt &cancelled)
{
    if (isPhoto(file) || isJpeg(file)) return PhotoIntake::sameStart(file, copy);
    if (!isMeasurement(file)
            && qAbs(QFileInfo(file).lastModified().secsTo(QFileInfo(copy).lastModified())) <= kDateSlackSeconds)
        return PhotoIntake::sameStart(file, copy);
    return PhotoIntake::sameContents(file, copy, &cancelled);
}

void unlock(const QString &copy, const QString &source)
{
    const QFileDevice::Permissions rights = QFile::permissions(source);
    if (rights && !QFile::permissions(copy)) QFile::setPermissions(copy, rights | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

class Library
{
public:
    Library(const QStringList &folders, const QAtomicInt &cancelled, bool unlocks = false) : m_folders(folders), m_cancelled(cancelled), m_unlocks(unlocks) {}

    QString find(const QString &file, const QString &target)
    {
        const QFileInfo wanted(target);
        const QString name = wanted.fileName();
        const qint64 size = QFileInfo(file).size();
        static const QRegularExpression time(QStringLiteral("\\d{8}-\\d{6}"));
        const bool timed = (isPhoto(name) || isJpeg(name)) && time.match(name).hasMatch();
        const QDir folder = wanted.dir();
        QStringList places { target };
        for (const QString &sorted : kSortedFolders)
            places << folder.filePath(sorted + '/' + name);
        places << QDir(QFileInfo(folder.absolutePath()).absolutePath()).filePath("rejected/" + name);
        for (const QString &place : std::as_const(places)) {
            const QFileInfo there(place);
            if (!there.isFile() || there.size() != size) continue;
            if (m_unlocks) unlock(place, file);
            if (timed || sameFile(file, place, m_cancelled)) return place;
        }
        const bool anywhere = isPhoto(name) || isJpeg(name);
        for (const QString &place : named(name)) {
            if (m_cancelled.loadRelaxed()) return {};
            const QFileInfo there(place);
            if ((!anywhere && there.absolutePath() != wanted.absolutePath()) || !there.isFile() || there.size() != size) continue;
            if (m_unlocks) unlock(place, file);
            if (sameFile(file, place, m_cancelled)) return place;
        }
        return {};
    }

    QString shorterCopy(const QString &file, const QString &target)
    {
        const QFileInfo wanted(target);
        if (!isMeasurement(target) || !wanted.exists()) return {};
        const QDir telescope = QFileInfo(file).dir();
        QString longest;
        for (const QString &place : named(wanted.fileName())) {
            const QFileInfo there(place);
            if (there.absolutePath() != wanted.absolutePath() || telescope.exists(there.fileName())
                    || (!longest.isEmpty() && there.size() <= QFileInfo(longest).size())) continue;
            if (isUnfinishedCopy(place, file, m_cancelled)) longest = place;
        }
        return longest;
    }

private:
    QStringList named(const QString &name)
    {
        if (!m_read) {
            m_read = true;
            for (const QString &folder : std::as_const(m_folders)) {
                for (const QString &file : filesUnder(folder, m_cancelled)) {
                    if (m_cancelled.loadRelaxed()) return {};
                    if (file.contains(QLatin1String("/process/"), Qt::CaseInsensitive)) continue;
                    const QString own = file.mid(file.lastIndexOf('/') + 1), plain = withoutNumber(own);
                    m_files[own] << file;
                    if (!plain.isEmpty()) m_files[plain] << file;
                }
            }
        }
        return m_files.value(name);
    }

    QStringList m_folders;
    const QAtomicInt &m_cancelled;
    bool m_unlocks;
    bool m_read = false;
    QHash<QString, QStringList> m_files;
};

void writeLog(const QString &photosFolder, const QStringList &log)
{
    if (log.isEmpty()) return;
    QFile file(QDir(photosFolder).filePath("meridian-sort-log.txt"));
    if (!file.open(QIODevice::Append | QIODevice::Text)) return;
    file.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + '\n');
    file.write(log.join('\n').toUtf8() + "\n\n");
}

bool isMark(const QString &file)
{
    return file.endsWith(QLatin1String(".mrj")) && isPhoto(file.chopped(4)) && QFileInfo::exists(file.chopped(4));
}

bool markIsHere(const QString &photo)
{
    return !photo.isEmpty() && (QFileInfo(photo).dir().dirName().compare(QLatin1String("rejected"), Qt::CaseInsensitive) == 0
                                || QFileInfo::exists(photo + QStringLiteral(".mrj")));
}

}

PhotoIntake::PhotoIntake(QObject *parent) : QObject(parent)
{
    connect(this, &PhotoIntake::reportProgress, this,
            [this](const QString &phase, const QString &file, int done, int total) {
                if (!m_working) return;
                m_phase = phase;
                m_current = file;
                m_done = done;
                m_total = total;
                emit progressChanged();
            }, Qt::QueuedConnection);
}

PhotoIntake::~PhotoIntake()
{
    for (const Job &job : std::as_const(m_jobs)) job.stop->storeRelaxed(1);
    for (Job &job : m_jobs) job.work.waitForFinished();
}

PhotoIntake::Stop PhotoIntake::newStop()
{
    m_jobs.removeIf([](const Job &job) { return job.work.isFinished(); });
    return std::make_shared<QAtomicInt>(0);
}

QString PhotoIntake::photosFolderIn(const QString &location)
{
    if (location.isEmpty()) return {};
    const QDir dir(QDir::cleanPath(location));
    return dir.dirName().compare(QLatin1String("MyWorks"), Qt::CaseInsensitive) == 0
        ? dir.path() : dir.filePath(QStringLiteral("MyWorks"));
}

QString PhotoIntake::jpegFolderFor(const QString &photosFolder)
{
    return photosFolder.isEmpty() ? QString() : QDir::cleanPath(photosFolder) + QStringLiteral(" JPEGs");
}

QUrl PhotoIntake::folderUrl(const QString &path)
{
    return QUrl::fromLocalFile(path);
}

QString PhotoIntake::problemWith(const QString &source, const QString &photosFolder)
{
    if (photosFolder.isEmpty())
        return tr("Choose where the photos should go first.");
    if (QDir::cleanPath(photosFolder) == QDir::rootPath() || QDir(photosFolder).isRoot())
        return tr("That is the top of a whole disk. Choose a folder inside it.");
    if (QFileInfo(photosFolder).canonicalFilePath().compare(QFileInfo(QDir::homePath()).canonicalFilePath(), PathRules::kCase) == 0)
        return tr("That is your whole home folder. Choose a folder inside it.");
    if (source.isEmpty())
        return QFileInfo(photosFolder).isDir() ? QString() : tr("That folder could not be found.");
    if (!QFileInfo(source).isDir())
        return tr("The telescope's photos could not be found. Check that it is still connected.");
    if (PathRules::inside(photosFolder, source) || PathRules::inside(QFileInfo(photosFolder).absolutePath(), source)
            || PathRules::inside(source, photosFolder))
        return tr("Choose a folder on this computer, not on the telescope.");
    return {};
}

bool PhotoIntake::sameStart(const QString &first, const QString &second)
{
    QFile a(first), b(second);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly)) return false;
    constexpr qint64 start = 64 * 1024;
    const QByteArray left = a.read(start);
    return left == b.read(start) && a.error() == QFileDevice::NoError && b.error() == QFileDevice::NoError;
}

bool PhotoIntake::sameContents(const QString &first, const QString &second, const QAtomicInt *cancelled)
{
    QFile a(first), b(second);
    if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly) || a.size() != b.size()) return false;
    constexpr qint64 piece = 1024 * 1024;
    qint64 read = 0;
    while (read < a.size()) {
        if (stopped(cancelled)) return false;
        const QByteArray left = a.read(piece), right = b.read(piece);
        if (left.isEmpty() || left != right) return false;
        read += left.size();
    }
    return a.error() == QFileDevice::NoError && b.error() == QFileDevice::NoError;
}

QString PhotoIntake::twinOf(const QString &file, const QString &wanted, const QAtomicInt *cancelled)
{
    const QFileInfo info(wanted);
    const QFileInfo own(file);
    QString candidate = wanted;
    for (int n = 2; n < 100000 && !stopped(cancelled) && QFileInfo::exists(candidate); ++n) {
        if (QFileInfo(candidate).canonicalFilePath() != own.canonicalFilePath() && sameContents(file, candidate, cancelled)) return candidate;
        candidate = numberedName(info, n);
    }
    return {};
}

QVariantMap PhotoIntake::waitingCopies(const QStringList &photosFolders)
{
    for (const QString &photosFolder : photosFolders) {
        if (photosFolder.isEmpty()) continue;
        const QString folder = PathRules::waitingCopiesFor(photosFolder);
        int count = 0;
        qint64 bytes = 0;
        QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (it.fileName().endsWith(QLatin1String(".mrj"))) continue;
            ++count;
            bytes += it.fileInfo().size();
        }
        if (count > 0)
            return { { "count", count }, { "bytes", bytes }, { "folder", folder }, { "photosFolder", photosFolder } };
    }
    return { { "count", 0 } };
}

bool PhotoIntake::settle(const QString &photosFolder, bool trash, const QAtomicInt *cancelled)
{
    const QString waiting = PathRules::waitingCopiesFor(photosFolder);
    if (stopped(cancelled) || !QFileInfo(waiting).isDir()) return false;
    if (trash) return QFile::moveToTrash(waiting);
    const QString kept = PathRules::keptCopiesFor(photosFolder);
    if (!QFileInfo::exists(kept)) return PathRules::patiently([&] { return QDir().rename(waiting, kept); });
    const QDir root(waiting);
    bool all = true;
    const QStringList files = allUnder(waiting, cancelled);
    if (stopped(cancelled)) return false;
    for (const QString &file : files) {
        if (stopped(cancelled)) return false;
        if (!QFileInfo::exists(file)) continue;
        if (!moveSafely(file, QDir(kept).filePath(root.relativeFilePath(file)), nullptr, cancelled)) all = false;
    }
    if (all) removeEmpty(waiting);
    return all;
}

void PhotoIntake::settleCopies(const QString &photosFolder, bool trash)
{
    if (m_working || m_settling || m_trashing) return;
    m_settling = true;
    m_stopSettle = newStop();
    const Stop stop = m_stopSettle;
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, photosFolder, trash, stop] {
        watcher->deleteLater();
        const bool worked = watcher->result();
        m_settling = false;
        emit stateChanged();
        emit copiesSettled(worked, trash, worked ? PathRules::keptCopiesFor(photosFolder) : PathRules::waitingCopiesFor(photosFolder),
                           !worked && stop->loadRelaxed());
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [photosFolder, trash, stop] { return settle(photosFolder, trash, stop.get()); });
    m_jobs << Job { stop, QFuture<void>(job) };
    watcher->setFuture(job);
    emit stateChanged();
}

QString PhotoIntake::freeName(const QString &target)
{
    if (!QFileInfo::exists(target)) return target;
    const QFileInfo info(target);
    for (int n = 2; n < 100000; ++n) {
        const QString candidate = numberedName(info, n);
        if (!QFileInfo::exists(candidate)) return candidate;
    }
    return {};
}

bool PhotoIntake::copyWhole(const QString &source, const QString &target, const QAtomicInt *cancelled)
{
    const QString partial = target + QStringLiteral(".part");
    QFile::remove(partial);
    std::error_code noDate;
    const auto taken = std::filesystem::last_write_time(PathRules::nativePath(source), noDate);
    const QFileDevice::Permissions rights = QFile::permissions(source);
    QFile from(source), to(partial);
    if (!from.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) return false;
    bool whole = to.open(QIODevice::WriteOnly | QIODevice::Unbuffered);
    QByteArray piece(256 * 1024, Qt::Uninitialized);
    while (whole) {
        if (stopped(cancelled)) { whole = false; break; }
        const qint64 got = from.read(piece.data(), piece.size());
        if (got < 0) whole = false;
        if (got <= 0) break;
        whole = to.write(piece.constData(), got) == got;
    }
    to.close();
    whole = whole && to.error() == QFileDevice::NoError && QFileInfo(partial).size() == QFileInfo(source).size();
    if (whole) {
        if (!noDate) std::filesystem::last_write_time(PathRules::nativePath(partial), taken, noDate);
        if (rights) QFile::setPermissions(partial, rights | QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        whole = PathRules::patiently([&] {
            std::error_code failure;
            std::filesystem::rename(PathRules::nativePath(partial), PathRules::nativePath(target), failure);
            return !failure;
        });
    }
    if (!whole) QFile::remove(partial);
    return whole;
}

bool PhotoIntake::moveFile(const QString &from, const QString &target, const QAtomicInt *cancelled)
{
    if (onOneDisk(from, QFileInfo(target).absolutePath()))
        return PathRules::patiently([&] { return QFile::rename(from, target); });
    if (QFileInfo::exists(target) || !copyWhole(from, target, cancelled)) return false;
    if (PathRules::patiently([&] { return QFile::remove(from); })) return true;
    QFile::remove(target);
    return false;
}

bool PhotoIntake::moveSafely(const QString &from, const QString &wanted, QString *landed, const QAtomicInt *cancelled)
{
    const QString target = freeName(wanted);
    if (target.isEmpty() || !QDir().mkpath(QFileInfo(target).absolutePath())) return false;
    dropOldMark(target);
    if (!moveFile(from, target, cancelled)) return false;
    const QString mark = from + QStringLiteral(".mrj");
    if (QFileInfo::exists(mark))
        QFile::rename(mark, target + QStringLiteral(".mrj"));
    if (landed) *landed = target;
    return true;
}

QVariantMap PhotoIntake::survey(const QString &source, const QString &photosFolder, const QAtomicInt &cancelled,
                                int restSeconds)
{
    const QString problem = problemWith(source, photosFolder);
    if (!problem.isEmpty()) return { { "problem", problem } };

    const QString from = source.isEmpty() ? photosFolder : source;
    const QStringList files = filesUnder(from, cancelled);
    if (cancelled.loadRelaxed()) return { { "cancelled", true } };
    const QSet<QString> telescope = telescopeFolders(files);
    const QDir root(from);
    Library library({ photosFolder }, cancelled), withJpegs({ photosFolder, jpegFolderFor(photosFolder) }, cancelled);

    QSet<QString> objects;
    int photos = 0, jpegs = 0, otherJpegs = 0, fresh = 0, freshApart = 0, freshBeside = 0;
    qint64 freshBytes = 0, jpegBytes = 0, freshApartBytes = 0, freshBesideBytes = 0;
    for (const QString &file : files) {
        if (cancelled.loadRelaxed()) return { { "cancelled", true } };
        const QFileInfo info(file);
        const bool jpeg = isJpeg(file);
        if (isPhoto(file)) {
            ++photos;
            objects.insert(plainName(objectOf(info.absolutePath())));
        } else if (jpeg) {
            if (!source.isEmpty() || telescope.contains(telescopeKey(info.absolutePath()))) {
                ++jpegs;
                jpegBytes += info.size();
            } else {
                ++otherJpegs;
            }
        }
        if (!source.isEmpty() && !stillBeingWritten(info, restSeconds)) {
            const QString relative = root.relativeFilePath(file), target = QDir(photosFolder).filePath(relative);
            if (jpeg) {
                if (withJpegs.find(file, jpegTarget(photosFolder, relative)).isEmpty()) {
                    ++freshApart;
                    freshApartBytes += info.size();
                }
                if (library.find(file, target).isEmpty()) {
                    ++freshBeside;
                    freshBesideBytes += info.size();
                }
                continue;
            }
            const bool here = isMark(file) ? markIsHere(library.find(file.chopped(4), target.chopped(4)))
                                           : !library.find(file, target).isEmpty();
            if (!here) {
                ++fresh;
                freshBytes += info.size();
            }
        }
    }
    if (cancelled.loadRelaxed()) return { { "cancelled", true } };
    return { { "photos", photos }, { "objects", int(objects.size()) }, { "jpegs", jpegs }, { "otherJpegs", otherJpegs },
             { "jpegBytes", jpegBytes }, { "newFiles", fresh }, { "newBytes", freshBytes },
             { "newJpegs", QVariantMap { { "separate", freshApart }, { "keep", freshBeside } } },
             { "newJpegBytes", QVariantMap { { "separate", freshApartBytes }, { "keep", freshBesideBytes } } },
             { "source", source }, { "photosFolder", photosFolder } };
}

QVariantMap PhotoIntake::run(const QString &source, const QString &photosFolder, const QString &jpegs,
                             bool sortForSiril, const QAtomicInt &cancelled, const Progress &progress,
                             bool sortWhileCopying, int restSeconds)
{
    const QString problem = problemWith(source, photosFolder);
    if (!problem.isEmpty()) return { { "problem", problem } };

    int copied = 0, skipped = 0, sorted = 0, unsure = 0, stacks = 0, jpegsMoved = 0, jpegsTrashed = 0, failed = 0, duplicates = 0, waiting = 0, measurements = 0;
    QStringList log;
    QSet<QString> sortedFrom;
    enum class Placed { There, Aside, Not, Stopped };
    const auto setAside = [&](const QString &file) {
        QString landed;
        const QString place = QDir(PathRules::waitingCopiesFor(photosFolder)).filePath(QDir(photosFolder).relativeFilePath(file));
        if (!moveSafely(file, place, &landed, &cancelled)) return false;
        ++duplicates;
        log << file + "  ->  " + landed;
        return true;
    };
    const auto put = [&](const QString &file, const QString &wanted, QString *landed) {
        const bool twin = !twinOf(file, wanted, &cancelled).isEmpty();
        if (cancelled.loadRelaxed() && QFileInfo::exists(wanted)) return Placed::Stopped;
        if (twin && setAside(file)) return Placed::Aside;
        if (twin || !moveSafely(file, wanted, landed, &cancelled)) return cancelled.loadRelaxed() ? Placed::Stopped : Placed::Not;
        log << file + "  ->  " + *landed;
        return Placed::There;
    };
    const auto summary = [&](bool stopped, const QString &trouble) {
        writeLog(photosFolder, log);
        return QVariantMap { { "copied", copied }, { "skipped", skipped }, { "sorted", sorted }, { "unsure", unsure },
                             { "stacks", stacks }, { "jpegsMoved", jpegsMoved }, { "jpegsTrashed", jpegsTrashed },
                             { "duplicates", duplicates }, { "waiting", waiting }, { "measurements", measurements }, { "failed", failed }, { "cancelled", stopped }, { "problem", trouble },
                             { "photosFolder", photosFolder }, { "jpegFolder", jpegFolderFor(photosFolder) } };
    };

    if (!source.isEmpty()) {
        const QDir root(source);
        struct Job { QString from; QString to; };
        QList<Job> jobs;
        qint64 needed = 0;
        Library library(jpegs == QLatin1String("separate") ? QStringList { photosFolder, jpegFolderFor(photosFolder) }
                                                          : QStringList { photosFolder }, cancelled, true);
        QHash<QString, QString> landedAt;
        for (const QString &file : filesUnder(source, cancelled)) {
            if (cancelled.loadRelaxed()) return summary(true, {});
            const QString relative = root.relativeFilePath(file);
            QString target = QDir(photosFolder).filePath(relative);
            if (isJpeg(file)) {
                if (jpegs == QLatin1String("trash") || jpegs == QLatin1String("skip")) continue;
                if (jpegs == QLatin1String("separate")) target = jpegTarget(photosFolder, relative);
            }
            if (stillBeingWritten(QFileInfo(file), restSeconds)) {
                if (isPhoto(file)) ++waiting;
                continue;
            }
            if (isMark(file)) {
                if (markIsHere(landedAt.value(target.chopped(4)))) { ++skipped; continue; }
            } else if (const QString here = library.find(file, target); !here.isEmpty()) {
                if (isPhoto(file)) landedAt.insert(target, here);
                ++skipped;
                continue;
            }
            jobs.append({ file, target });
            needed += QFileInfo(file).size();
        }
        if (cancelled.loadRelaxed()) return summary(true, {});
        if (!QDir().mkpath(photosFolder))
            return summary(false, tr("That folder could not be created. Choose another place."));
        const qint64 available = QStorageInfo(photosFolder).bytesAvailable();
        if (available >= 0 && needed > 0 && needed + kSpareBytes > available)
            return summary(false, tr("Not enough space there: %1 GB needed, %2 GB free. Nothing was copied.")
                                      .arg((needed + kSpareBytes) / 1e9, 0, 'f', 1).arg(available / 1e9, 0, 'f', 1));
        const int total = int(jobs.size());
        const bool sortNow = sortForSiril && sortWhileCopying;
        const QDir photosRoot(photosFolder);
        for (int i = 0; i < total; ++i) {
            if (cancelled.loadRelaxed()) return summary(true, {});
            progress(QStringLiteral("copy"), QFileInfo(jobs[i].from).fileName(), i, total);
            QString target = jobs[i].to;
            if (isMark(jobs[i].from)) {
                if (const QString photo = landedAt.value(target.chopped(4)); !photo.isEmpty())
                    target = photo + QStringLiteral(".mrj");
            } else {
                const QString shorter = isUnfinishedCopy(target, jobs[i].from, cancelled) ? target : library.shorterCopy(jobs[i].from, target);
                if (cancelled.loadRelaxed()) return summary(true, {});
                target = shorter.isEmpty() ? freeName(target) : shorter;
                dropOldMark(target);
            }
            const QString folder = QFileInfo(target).absolutePath();
            QDir().mkpath(folder);
            if (copyWhole(jobs[i].from, target, &cancelled)) {
                ++copied;
                if (isMeasurement(target)) ++measurements;
                if (isPhoto(target)) landedAt.insert(jobs[i].to, target);
                if (sortNow && isPhoto(target) && !isSettled(photosRoot.relativeFilePath(folder))) {
                    const Frame frame = frameAt(target);
                    QString landed;
                    if (!frame.stack && !frame.unsure
                            && put(target, QDir(folder).filePath(sirilFolder(frame.type) + '/' + QFileInfo(target).fileName()), &landed) == Placed::There) {
                        ++sorted;
                        sortedFrom.insert(folder);
                        landedAt.insert(jobs[i].to, landed);
                    }
                }
            } else if (cancelled.loadRelaxed()) {
                return summary(true, {});
            } else {
                ++failed;
            }
            if (failed > 0 && !QFileInfo(source).isDir())
                return summary(false, tr("The telescope was disconnected. Everything copied so far is safe. "
                                                     "Connect it and start again to carry on."));
        }
        progress(QStringLiteral("copy"), {}, total, total);
        if (failed > 0)
            return summary(false, (sorted > 0 ? tr("%1 files could not be copied. The others are safe. "
                                                   "Start again to retry just those.")
                                              : tr("%1 files could not be copied, so nothing was sorted. "
                                                   "Start again to retry just those.")).arg(failed));
    }

    const QStringList files = filesUnder(photosFolder, cancelled);
    if (cancelled.loadRelaxed()) return summary(true, {});
    const QSet<QString> telescope = telescopeFolders(files);
    const QDir root(photosFolder);
    const bool allSettled = kLeaveAlone.contains(root.dirName().toLower());
    QHash<QString, QString> movedTo;

    if (sortForSiril) {
        QHash<QString, QList<Frame>> folders;
        QStringList order;
        int seen = 0;
        for (const QString &file : files) {
            if (cancelled.loadRelaxed()) return summary(true, {});
            progress(QStringLiteral("look"), QFileInfo(file).fileName(), seen++, int(files.size()));
            const QFileInfo info(file);
            if (!isPhoto(file)) continue;
            if (allSettled || isSettled(root.relativeFilePath(info.absolutePath()))) {
                static const QSet<QString> own { "lights", "darks", "flats", "biases", "bias" };
                const QString plain = own.contains(info.dir().dirName().toLower()) ? withoutNumber(file) : QString();
                if (!plain.isEmpty() && QFileInfo::exists(plain) && sameContents(file, plain, &cancelled) && !setAside(file)
                        && !cancelled.loadRelaxed()) ++failed;
                continue;
            }
            const Frame frame = frameAt(file);
            if (frame.unsure) { ++unsure; continue; }
            if (!folders.contains(info.absolutePath())) order << info.absolutePath();
            folders[info.absolutePath()].append(frame);
        }
        int placing = 0, all = 0;
        for (const QList<Frame> &frames : std::as_const(folders)) all += int(frames.size());
        for (const QString &folder : std::as_const(order)) {
            const QList<Frame> frames = folders.value(folder);
            const bool mixed = sortedFrom.contains(folder) || hasSortedPhotos(folder) || std::any_of(frames.begin(), frames.end(), [](const Frame &f) { return !f.stack; });
            QSet<QString> objects;
            for (const Frame &frame : frames)
                if (!frame.stack && frame.type == QLatin1String("LIGHT") && !frame.object.isEmpty())
                    objects.insert(plainName(frame.object));
            const QString own = plainName(objectOf(folder));
            const bool named = objects.contains(own);
            const bool divide = source.isEmpty() && objects.size() > 1;
            const QDir beside(named && QDir::cleanPath(folder) != QDir::cleanPath(photosFolder)
                                  ? QFileInfo(folder).absolutePath() : folder);
            QHash<QString, QString> homes;
            for (const Frame &frame : frames) {
                if (cancelled.loadRelaxed()) return summary(true, {});
                progress(QStringLiteral("sort"), QFileInfo(frame.path).fileName(), placing++, all);
                if (frame.stack && !mixed) continue;
                const QString place = frame.stack ? QStringLiteral("Stacked") : sirilFolder(frame.type);
                QString home = folder;
                const QString object = plainName(frame.object);
                if (divide && !frame.stack && frame.type == QLatin1String("LIGHT") && !object.isEmpty() && object != own) {
                    if (!homes.contains(object)) {
                        const QString sub = beside.filePath(frame.object + QStringLiteral("_sub"));
                        homes.insert(object, QFileInfo(sub).isDir() ? sub : beside.filePath(frame.object));
                    }
                    home = homes.value(object);
                    movedTo.insert(pictureKey(frame.path), home);
                }
                QString landed;
                const Placed placed = put(frame.path, QDir(home).filePath(place + '/' + QFileInfo(frame.path).fileName()), &landed);
                if (placed == Placed::There) frame.stack ? ++stacks : ++sorted;
                else if (placed == Placed::Not) ++failed;
                else if (placed == Placed::Stopped) return summary(true, {});
            }
        }
    }

    if (jpegs == QLatin1String("separate") || jpegs == QLatin1String("trash")) {
        QStringList pictures;
        for (const QString &file : files)
            if (isJpeg(file) && telescope.contains(telescopeKey(QFileInfo(file).absolutePath())))
                pictures << file;
        for (int i = 0; i < pictures.size(); ++i) {
            if (cancelled.loadRelaxed()) return summary(true, {});
            const QString &file = pictures[i];
            progress(QStringLiteral("jpeg"), QFileInfo(file).fileName(), i, int(pictures.size()));
            if (jpegs == QLatin1String("trash")) {
                if (QFile::moveToTrash(file)) { ++jpegsTrashed; log << file + "  ->  Trash"; }
                else ++failed;
                continue;
            }
            QString landed;
            const QString home = movedTo.value(pictureKey(file), QFileInfo(file).absolutePath());
            const QString mirrored = root.relativeFilePath(home + '/' + QFileInfo(file).fileName());
            const Placed placed = put(file, jpegTarget(photosFolder, mirrored), &landed);
            if (placed == Placed::There) ++jpegsMoved;
            else if (placed == Placed::Not) ++failed;
            else if (placed == Placed::Stopped) return summary(true, {});
        }
    }
    QVariantMap all = summary(false, {});
    if (!source.isEmpty() && (jpegs == QLatin1String("trash") || jpegs == QLatin1String("skip"))) {
        const QStringList left = leftJpegs(photosFolder, cancelled);
        qint64 bytes = 0;
        for (const QString &file : left) bytes += QFileInfo(file).size();
        if (!cancelled.loadRelaxed()) all.insert({ { "jpegsLeft", left.size() }, { "jpegsLeftBytes", bytes }, { "leftJpegs", left } });
    }
    return all;
}

QStringList PhotoIntake::leftJpegs(const QString &photosFolder, const QAtomicInt &cancelled)
{
    const QStringList files = filesUnder(photosFolder, cancelled);
    QHash<QString, QSet<QString>> photos;
    for (const QString &file : files)
        if (isPhoto(file)) photos[telescopeKey(QFileInfo(file).absolutePath())].insert(QFileInfo(file).completeBaseName());

    QStringList left;
    for (const QString &file : files)
        if (isJpeg(file) && fromTelescope(file, telescopeKey(QFileInfo(file).absolutePath()), photos)) left << file;
    const QString apart = jpegFolderFor(photosFolder);
    const QDir from(apart), to(photosFolder);
    for (const QString &file : filesUnder(apart, cancelled)) {
        if (!isJpeg(file)) continue;
        const QString beside = QDir::cleanPath(to.filePath(from.relativeFilePath(QFileInfo(file).absolutePath())));
        if (fromTelescope(file, telescopeKey(beside), photos)) left << file;
    }
    return cancelled.loadRelaxed() ? QStringList() : left;
}

QVariantMap PhotoIntake::trash(const QStringList &jpegs, const QString &photosFolder, const QAtomicInt &cancelled)
{
    int moved = 0, failed = 0, left = 0;
    qint64 leftBytes = 0;
    QStringList log, rest;
    const QStringList now = leftJpegs(photosFolder, cancelled);
    const QSet<QString> still(now.begin(), now.end());
    for (const QString &file : jpegs) {
        if (cancelled.loadRelaxed()) {
            if (!QFileInfo::exists(file)) continue;
            rest << file;
            ++left;
            leftBytes += QFileInfo(file).size();
        } else if (still.contains(file)) {
            if (QFile::moveToTrash(file)) { ++moved; log << file + "  ->  Trash"; }
            else ++failed;
        }
    }
    writeLog(photosFolder, log);
    return { { "moved", moved }, { "failed", failed }, { "jpegsLeft", left }, { "jpegsLeftBytes", leftBytes }, { "leftJpegs", rest },
             { "cancelled", cancelled.loadRelaxed() != 0 }, { "photosFolder", photosFolder } };
}

QString PhotoIntake::telescopeProblem(const QString &photosFolder, const QString &telescope)
{
    return PathRules::inside(photosFolder, telescope) ? tr("Choose a folder on this computer, not on the telescope.") : QString();
}

void PhotoIntake::look(const QString &source, const QString &photosFolder)
{
    if (m_working) return;
    if (m_stopLook) m_stopLook->storeRelaxed(1);
    m_stopLook = newStop();
    const Stop stop = m_stopLook;

    const int id = ++m_lookId;
    m_looking = true;
    m_found = {};
    m_result = {};
    emit stateChanged();

    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, id] {
        watcher->deleteLater();
        if (id != m_lookId) return;
        m_looking = false;
        m_found = watcher->result();
        emit stateChanged();
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [source, photosFolder, stop, telescope = m_telescope] {
        const QString problem = telescopeProblem(photosFolder, telescope);
        return problem.isEmpty() ? survey(source, photosFolder, *stop) : QVariantMap { { "problem", problem } };
    });
    m_jobs << Job { stop, QFuture<void>(job) };
    watcher->setFuture(job);
}

void PhotoIntake::start(const QString &source, const QString &photosFolder, const QString &jpegs,
                        bool sortForSiril, bool sortWhileCopying, bool leaveUnfinished)
{
    begin(source, photosFolder, jpegs, sortForSiril, sortWhileCopying, leaveUnfinished ? kRestSeconds : 0);
}

void PhotoIntake::keepUp(const QString &source, const QString &photosFolder, bool sortWhileCopying, const QString &choice)
{
    if (m_working || m_looking || m_checking || m_settling || m_trashing || source.isEmpty() || photosFolder.isEmpty()) return;
    m_checking = true;
    emit checkingChanged();
    m_stopCheck = newStop();
    const Stop stop = m_stopCheck;
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, source, photosFolder, sortWhileCopying, choice, stop] {
        watcher->deleteLater();
        m_checking = false;
        if (!stop->loadRelaxed() && !m_working && !m_looking && !m_settling && !m_trashing && watcher->result().value("newFiles").toInt() > 0)
            begin(source, photosFolder, choice == QLatin1String("trash") ? QStringLiteral("skip") : QStringLiteral("separate"), true, sortWhileCopying, kRestSeconds);
        emit checkingChanged();
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [source, photosFolder, stop] { return survey(source, photosFolder, *stop, kRestSeconds); });
    m_jobs << Job { stop, QFuture<void>(job) };
    watcher->setFuture(job);
}

void PhotoIntake::begin(const QString &source, const QString &photosFolder, const QString &jpegs,
                        bool sortForSiril, bool sortWhileCopying, int restSeconds)
{
    if (m_working || m_settling || m_trashing) return;
    ++m_lookId;
    if (m_stopLook) m_stopLook->storeRelaxed(1);
    if (m_stopCheck) m_stopCheck->storeRelaxed(1);
    m_stopWork = newStop();
    const Stop stop = m_stopWork;
    m_looking = false;
    m_working = true;
    m_phase = source.isEmpty() ? QStringLiteral("sort") : QStringLiteral("copy");
    m_current.clear();
    m_done = m_total = 0;
    m_result = {};
    emit stateChanged();
    emit progressChanged();

    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_working = false;
        m_result = watcher->result();
        m_leftJpegs = m_result.take("leftJpegs").toStringList();
        m_leftIn = m_result.value("photosFolder").toString();
        emit stateChanged();
        emit finished(m_result);
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [this, source, photosFolder, jpegs, sortForSiril, sortWhileCopying, restSeconds, stop, telescope = m_telescope] {
        const QString problem = telescopeProblem(photosFolder, telescope);
        if (!problem.isEmpty()) return QVariantMap { { "problem", problem } };
        return run(source, photosFolder, jpegs, sortForSiril, *stop,
                   [this](const QString &phase, const QString &file, int done, int total) {
                       if (done % 5 == 0 || done == total) emit reportProgress(phase, file, done, total);
                   }, sortWhileCopying, restSeconds);
    });
    m_jobs << Job { stop, QFuture<void>(job) };
    watcher->setFuture(job);
}

void PhotoIntake::trashJpegs(const QString &source)
{
    if (m_working || m_settling || m_trashing || m_leftJpegs.isEmpty()) return;
    if (m_stopCheck) m_stopCheck->storeRelaxed(1);
    m_trashing = true;
    m_stopTrash = newStop();
    const Stop stop = m_stopTrash;
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        QVariantMap result = watcher->result();
        m_leftJpegs = result.take("leftJpegs").toStringList();
        m_trashing = false;
        emit stateChanged();
        emit jpegsTrashed(result);
    });
    const auto job = QtConcurrent::run(&Workers::jobs(), [source, jpegs = m_leftJpegs, photosFolder = m_leftIn, stop, telescope = m_telescope] {
        if (!source.isEmpty() && !QFileInfo(source).isDir()) stop->storeRelaxed(1);
        return telescopeProblem(photosFolder, telescope).isEmpty() ? trash(jpegs, photosFolder, *stop) : QVariantMap { { "photosFolder", photosFolder } };
    });
    m_jobs << Job { stop, QFuture<void>(job) };
    watcher->setFuture(job);
    emit stateChanged();
}

void PhotoIntake::cancel()
{
    for (const Stop &stop : { m_stopLook, m_stopCheck, m_stopWork, m_stopSettle, m_stopTrash })
        if (stop) stop->storeRelaxed(1);
    if (!m_looking) return;
    ++m_lookId;
    m_looking = false;
    m_found = { { "cancelled", true } };
    emit stateChanged();
}

void PhotoIntake::forget()
{
    if (m_working) return;
    ++m_lookId;
    if (m_stopLook) m_stopLook->storeRelaxed(1);
    m_looking = false;
    m_found = {};
    m_result = {};
    emit stateChanged();
}
