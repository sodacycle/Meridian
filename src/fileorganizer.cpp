#include "fileorganizer.h"
#include "workers.h"
#include "fitsparser.h"
#include "fitsscanner.h"
#include "pathrules.h"
#include "photointake.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDateTime>
#include <QtConcurrent>

static const QSet<QString> PROCESS_SKIP_DIRS = {
    "stacked", "process", "darks", "flats", "bias", "biases", "lights", "rejected"
};

static bool alreadySorted(const QString &folder)
{
    return PROCESS_SKIP_DIRS.contains(QDir(QDir::cleanPath(folder)).dirName().toLower());
}

static bool isStack(const QHash<QString, QVariant> &header, const QString &name)
{
    return FitsScanner::metadataIndicatesStacking(header)
        || name.startsWith(QLatin1String("Stacked_")) || name.startsWith(QLatin1String("DSO_Stacked_"));
}

static bool setMark(const QString &photo, bool rejected)
{
    const QString mark = photo + QStringLiteral(".mrj");
    if (!rejected) return !QFileInfo::exists(mark) || PathRules::patiently([&] { return QFile::remove(mark); });
    if (!QFileInfo::exists(photo)) return false;
    static const QByteArray text = "{\"rejected\":true}";
    const bool earlier = QFileInfo::exists(mark);
    QFile file(mark);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return earlier;
    const bool written = file.write(text) == text.size() && file.flush();
    file.close();
    if (!written && !earlier) QFile::remove(mark);
    return written || earlier;
}

static void moveMark(const QString &from, const QString &to)
{
    QFile::remove(to + ".mrj");
    QFile::rename(from + ".mrj", to + ".mrj");
}

FileOrganizer::FileOrganizer(QObject *parent) : QObject(parent) {}

FileOrganizer::~FileOrganizer()
{
    m_canceled.storeRelaxed(1);
    for (QFutureWatcherBase *watcher : findChildren<QFutureWatcherBase *>()) {
        watcher->cancel();
        watcher->waitForFinished();
    }
}

bool FileOrganizer::isRunning() const { return m_running; }
int FileOrganizer::progressCurrent() const { return m_progressCurrent; }
int FileOrganizer::progressTotal() const { return m_progressTotal; }
QString FileOrganizer::statusText() const { return m_statusText; }

QStringList FileOrganizer::changeable(const QStringList &folders)
{
    QStringList mine;
    for (int i = 0; i < folders.size(); ++i) {
        const QString &folder = folders[i];
        if (PathRules::inside(folder, m_telescope) || PathRules::inside(m_telescope, folder)) continue;
        bool covered = false;
        for (int k = 0; k < folders.size() && !covered; ++k)
            covered = k != i && PathRules::inside(folder, folders[k]) && (k < i || !PathRules::inside(folders[k], folder));
        if (!covered) mine << folder;
    }
    if (mine.isEmpty() && !folders.isEmpty())
        emit operationError(tr("Meridian does not change anything on the telescope. Copy your photos to this computer first."));
    return mine;
}

void FileOrganizer::cancel()
{
    m_canceled.storeRelaxed(1);
}

void FileOrganizer::findStackedFiles(const QString &dir, QStringList &list)
{
    if (stopped()) return;
    QDirIterator it(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    while (it.hasNext()) {
        if (stopped()) return;
        QString entryPath = it.next();
        QFileInfo info = it.fileInfo();

        if (info.isDir()) {
            if (!PROCESS_SKIP_DIRS.contains(info.fileName().toLower()))
                findStackedFiles(info.absoluteFilePath(), list);
            continue;
        }

        if (!info.fileName().contains(QRegularExpression("\\.(fit|fits)$", QRegularExpression::CaseInsensitiveOption)))
            continue;

        auto header = FitsParser::parseHeader(info.absoluteFilePath());
        auto [frameType, method] = FitsScanner::detectFrameType(header, info.fileName());

        if (frameType == "LIGHT" && isStack(header, info.fileName())) list.append(info.absoluteFilePath());
    }
}

void FileOrganizer::findJpgFiles(const QString &dir, QStringList &list)
{
    QDirIterator it(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    while (!stopped() && it.hasNext()) {
        it.next();
        QFileInfo info = it.fileInfo();
        if (info.isDir()) {
            findJpgFiles(info.absoluteFilePath(), list);
        } else if (info.fileName().contains(QRegularExpression("\\.(jpg|jpeg)$", QRegularExpression::CaseInsensitiveOption))) {
            list.append(info.absoluteFilePath());
        }
    }
}

void FileOrganizer::findFitsFiles(const QString &dir, QStringList &list)
{
    QDirIterator it(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    while (!stopped() && it.hasNext()) {
        it.next();
        QFileInfo info = it.fileInfo();
        if (info.isDir()) {
            if (!PROCESS_SKIP_DIRS.contains(info.fileName().toLower()))
                findFitsFiles(info.absoluteFilePath(), list);
        } else if (info.fileName().contains(QRegularExpression("\\.(fit|fits)$", QRegularExpression::CaseInsensitiveOption))) {
            list.append(info.absoluteFilePath());
        }
    }
}

bool FileOrganizer::deleteFile(const QString &filePath)
{
    if (onTelescope(filePath)) {
        emit operationError(tr("Meridian does not change anything on the telescope. Copy your photos to this computer first."));
        return false;
    }
    if (!PathRules::patiently([&] { return QFile::moveToTrash(filePath); })) return false;
    QFile::remove(filePath + ".mrj");
    return true;
}

QString FileOrganizer::withFailures(const QString &message, int failed)
{
    if (failed == 0) return message;
    return message + ' ' + (failed == 1 ? tr("%1 file could not be moved.") : tr("%1 files could not be moved.")).arg(failed);
}

QString FileOrganizer::rejectFile(const QString &filePath)
{
    if (onTelescope(filePath)) {
        emit operationError(tr("Meridian does not change anything on the telescope. Copy your photos to this computer first."));
        return {};
    }
    return moveToRejected(filePath, nullptr);
}

QString FileOrganizer::moveToRejected(const QString &filePath, const QAtomicInt *cancelled)
{
    const QFileInfo info(filePath);
    if (!info.exists()) return {};

    if (info.dir().dirName().compare("Rejected", Qt::CaseInsensitive) == 0)
        return filePath;

    QDir parentDir = info.dir();
    if (alreadySorted(parentDir.path())) parentDir.cdUp();
    const QString rejectedDir = parentDir.absoluteFilePath("rejected");
    if (!QDir().mkpath(rejectedDir)) return {};

    QString destPath = rejectedDir + "/" + info.fileName();

    if (QFile::exists(destPath)) {
        const QString base   = info.completeBaseName();
        const QString suffix = info.suffix();
        int n = 1;
        do {
            destPath = QString("%1/%2_%3.%4").arg(rejectedDir, base, QString::number(n), suffix);
            ++n;
        } while (QFile::exists(destPath) && n < 1000);
    }

    if (!PhotoIntake::moveFile(filePath, destPath, cancelled)) return {};
    QFile::remove(filePath + ".mrj");
    return destPath;
}

bool FileOrganizer::writeSidecar(const QString &fitsPath, bool rejected)
{
    return !onTelescope(fitsPath) && setMark(fitsPath, rejected);
}

void FileOrganizer::launch(const std::function<QVariantMap()> &work, const std::function<void(const QVariantMap &)> &tell)
{
    m_running = true;
    m_canceled.storeRelaxed(0);
    m_progressCurrent = m_progressTotal = 0;
    m_statusText = tr("Looking through the files…");
    emit runningChanged();
    emit progressChanged();

    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, tell] {
        watcher->deleteLater();
        m_running = false;
        tell(watcher->result());
        emit runningChanged();
    });
    watcher->setFuture(QtConcurrent::run(&Workers::jobs(), work));
}

void FileOrganizer::launchTool(const QStringList &folders, const std::function<QVariantMap(const QStringList &)> &work)
{
    if (m_running) return;
    const QStringList dirPaths = changeable(folders);
    if (dirPaths.isEmpty() && !folders.isEmpty()) return;
    launch([work, dirPaths] { return work(dirPaths); }, [this](const QVariantMap &result) { emit operationCompleted(result); });
}

void FileOrganizer::report(int current, int total, const QString &text)
{
    QMetaObject::invokeMethod(this, [this, current, total, text] {
        m_progressCurrent = current;
        m_progressTotal = total;
        m_statusText = text;
        emit progressChanged();
    }, Qt::QueuedConnection);
}

void FileOrganizer::markPhotos(const QStringList &reject, const QStringList &unreject)
{
    if (m_running) {
        emit operationError(tr("Meridian is still busy with another job. Try again when it has finished."));
        emit photosMarked({}, {}, false);
        return;
    }
    launch([this, reject, unreject, telescope = m_telescope]() -> QVariantMap {
        const int total = int(reject.size() + unreject.size());
        QStringList marked, unmarked;
        int seen = 0, away = 0, failed = 0;
        for (const bool rejected : { true, false }) {
            for (const QString &path : rejected ? reject : unreject) {
                if (stopped()) break;
                if (seen % 10 == 0) report(seen, total, tr("Marking photos (%1/%2)...").arg(seen).arg(total));
                ++seen;
                if (PathRules::inside(path, telescope)) ++away;
                else if (!setMark(path, rejected)) ++failed;
                else (rejected ? marked : unmarked) << path;
            }
        }
        return { { "marked", marked }, { "unmarked", unmarked }, { "away", away }, { "failed", failed }, { "canceled", seen < total } };
    }, [this](const QVariantMap &result) {
        const int failed = result["failed"].toInt();
        if (result["away"].toInt() > 0)
            emit operationError(tr("Meridian does not change anything on the telescope. Copy your photos to this computer first."));
        if (failed > 0)
            emit operationError((failed == 1 ? tr("%1 photo could not be marked. Check that the drive is connected and not full.")
                                             : tr("%1 photos could not be marked. Check that the drive is connected and not full.")).arg(failed));
        emit photosMarked(result["marked"].toStringList(), result["unmarked"].toStringList(), result["canceled"].toBool());
    });
}

void FileOrganizer::moveRejected(const QStringList &paths)
{
    if (m_running) {
        emit operationError(tr("Meridian is still busy with another job. Try again when it has finished."));
        emit rejectedMoved({}, paths, false);
        return;
    }
    launch([this, paths, telescope = m_telescope]() -> QVariantMap {
        const int total = int(paths.size());
        QStringList moved, left;
        int away = 0, failed = 0;
        bool cut = false;
        for (int i = 0; i < total; ++i) {
            const QString &path = paths[i];
            if (stopped()) {
                cut = true;
                left << paths.mid(i);
                break;
            }
            if (i % 10 == 0) report(i, total, tr("Moving rejected photos (%1/%2)...").arg(i).arg(total));
            const bool there = PathRules::inside(path, telescope);
            const QString place = there ? QString() : moveToRejected(path, &m_canceled);
            if (!place.isEmpty()) {
                moved << path;
                if (place != path) emit fileProcessed(path + " → " + place);
                continue;
            }
            left << path;
            if (there) ++away;
            else if (stopped()) cut = true;
            else ++failed;
        }
        return { { "moved", moved }, { "left", left }, { "away", away }, { "failed", failed }, { "canceled", cut } };
    }, [this](const QVariantMap &result) {
        const int failed = result["failed"].toInt();
        if (result["away"].toInt() > 0)
            emit operationError(tr("Meridian does not change anything on the telescope. Copy your photos to this computer first."));
        if (failed > 0) emit operationError(withFailures({}, failed).trimmed());
        emit rejectedMoved(result["moved"].toStringList(), result["left"].toStringList(), result["canceled"].toBool());
    });
}

void FileOrganizer::removeEmptyRecursive(const QString &folder, const QString &rootPath, int &deletedCount)
{
    if (stopped()) return;

    QStringList inside;
    bool used = false;
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        if (stopped()) return;
        it.next();
        const QFileInfo info = it.fileInfo();
        if (info.isDir() && !info.isSymLink()) inside << info.filePath();
        else used = true;
    }
    for (const QString &path : std::as_const(inside)) {
        if (stopped()) return;
        removeEmptyRecursive(path, rootPath, deletedCount);
    }

    if (!used && !stopped() && folder != rootPath && QDir().rmdir(folder)) {
        deletedCount++;
        emit fileProcessed(tr("Removed folder: %1").arg(folder));
        report(0, 0, tr("Removed %1 empty folders...").arg(deletedCount));
    }
}

void FileOrganizer::organizeStacked(const QStringList &folders)
{
    launchTool(folders, [this](const QStringList &dirPaths) -> QVariantMap {
        QStringList stackedFiles;
        for (const QString &dir : dirPaths)
            if (!alreadySorted(dir)) findStackedFiles(dir, stackedFiles);
        const int total = int(stackedFiles.size());

        int movedCount = 0, failed = 0;
        const auto told = [&] { return withFailures(tr("Moved %1 stacked files into Stacked folders.").arg(movedCount), failed); };

        const auto cut = [&]() -> QVariantMap {
            return {{"canceled", true}, {"movedCount", movedCount}, {"failed", failed},
                    {"message", tr("Operation canceled.") + ' ' + told()}};
        };
        if (stopped()) return cut();

        for (int i = 0; i < total; i++) {
            if (stopped()) return cut();

            QString filePath = stackedFiles[i];
            QFileInfo info(filePath);

            if (info.dir().dirName().toLower() == "stacked") continue;

            QString stackedDir = info.dir().absoluteFilePath("Stacked");
            QDir().mkpath(stackedDir);

            QString destPath = stackedDir + "/" + info.fileName();

            if (PhotoIntake::moveFile(filePath, destPath, &m_canceled)) {
                moveMark(filePath, destPath);
                movedCount++;
                emit fileProcessed(filePath + " → " + destPath);
            } else if (stopped()) {
                return cut();
            } else {
                failed++;
            }

            if (i % 10 == 0) report(i, total, tr("Moving files (%1/%2)...").arg(i).arg(total));
        }

        report(total, total, tr("Stacked file organization complete!"));

        return {
            {"success", true},
            {"movedCount", movedCount},
            {"failed", failed},
            {"message", told()}
        };
    });
}

void FileOrganizer::scanJpg(const QStringList &folders)
{
    launchTool(folders, [this](const QStringList &dirPaths) -> QVariantMap {
        QStringList jpgFiles;
        for (const QString &dir : dirPaths)
            findJpgFiles(dir, jpgFiles);
        report(int(jpgFiles.size()), int(jpgFiles.size()), tr("Found %1 JPG file(s).").arg(jpgFiles.size()));

        QVariantList rows;
        for (const QString &path : jpgFiles) {
            if (stopped()) break;
            QFileInfo info(path);
            QVariantMap row;
            row["Frame Type"]            = QString("JPG");
            row["File"]                  = info.fileName();
            row["Path"]                  = path;
            row["Target"]                = QString("");
            row["Start Time UTC"]        = info.lastModified().toString("yyyy-MM-dd HH:mm:ss");
            row["End Time UTC"]          = QString("");
            row["Exposure Time s"]       = QString("");
            row["Number of Subs"]        = QString("");
            row["Total Exposure Time s"] = QString("");
            row["Telescope"]             = QString("");
            row["Camera Model"]          = QString("");
            row["Sensor Temperature C"]  = QString("");
            row["RA"]                    = QString("");
            row["DEC"]                   = QString("");
            row["Latitude"]              = QString("");
            row["Longitude"]             = QString("");
            row["Binning"]               = QString("");
            row["Filter Used"]           = QString("");
            row["Gain"]                  = QString("");
            row["Focal Length mm"]       = QString("");
            row["Aperture mm"]           = QString("");
            row["Focus Position"]        = QString("");
            row["Image Type"]            = QString("");
            row["Stacking Software"]     = QString("");
            rows.append(row);
        }
        if (stopped()) return {{"canceled", true}, {"message", tr("Operation canceled.")}};

        return {
            {"operation", QString("scanJpg")},
            {"jpgFiles",  rows},
            {"count",     jpgFiles.size()},
            {"message",   tr("Found %1 JPG file(s).").arg(jpgFiles.size())}
        };
    });
}

void FileOrganizer::removeJpg(const QStringList &folders)
{
    launchTool(folders, [this](const QStringList &dirPaths) -> QVariantMap {
        QStringList jpgFiles;
        for (const QString &dir : dirPaths)
            findJpgFiles(dir, jpgFiles);
        if (stopped()) return {{"canceled", true}, {"deletedCount", 0}, {"failed", 0}, {"message", tr("Operation canceled.")}};
        const int total = int(jpgFiles.size());

        int deletedCount = 0, failed = 0;
        const auto told = [&] { return withFailures(tr("Moved %1 JPG file(s) to Trash.").arg(deletedCount), failed); };
        for (int i = 0; i < total; i++) {
            if (stopped()) {
                return {{"canceled", true}, {"deletedCount", deletedCount}, {"failed", failed}, {"operation", "removeJpg"},
                        {"left", total - deletedCount}, {"message", tr("Operation canceled.") + ' ' + told()}};
            }

            if (QFile::moveToTrash(jpgFiles[i])) {
                deletedCount++;
                emit fileProcessed(tr("%1 - Moved to Trash").arg(jpgFiles[i]));
            } else {
                failed++;
            }

            if (i % 10 == 0) report(i, total, tr("Moving JPGs to Trash (%1/%2)...").arg(i).arg(total));
        }

        report(total, total, tr("JPG removal complete!"));

        return {{"success", true}, {"deletedCount", deletedCount}, {"failed", failed}, {"operation", "removeJpg"},
                {"left", total - deletedCount}, {"message", told()}};
    });
}

void FileOrganizer::sirilPrep(const QStringList &folders)
{
    launchTool(folders, [this](const QStringList &dirPaths) -> QVariantMap {
        QStringList fitsFiles;
        for (const QString &dir : dirPaths)
            if (!alreadySorted(dir)) findFitsFiles(dir, fitsFiles);
        const int total = int(fitsFiles.size());

        QMap<QString, QString> subfolderName = {
            {"LIGHT", "lights"}, {"DARK", "darks"}, {"FLAT", "flats"}, {"BIAS", "biases"}
        };

        int movedCount = 0, failed = 0, alreadyThere = 0;
        QStringList logLines;
        const auto told = [&] {
            const QString message = withFailures(tr("Organized %1 files into lights/darks/flats/biases subfolders.").arg(movedCount), failed);
            if (alreadyThere == 0) return message;
            return message + ' ' + (alreadyThere == 1 ? tr("%1 file stayed where it was, because one with the same name is already sorted.")
                                                      : tr("%1 files stayed where they were, because ones with the same names are already sorted.")).arg(alreadyThere);
        };
        const auto writeLog = [&] {
            if (logLines.isEmpty()) return;
            QFile logFile(QDir(dirPaths.first()).filePath("sirilprep-log.txt"));
            if (!logFile.open(QIODevice::Append | QIODevice::Text)) return;
            if (logFile.size() > 0)
                logFile.write("\n\n");
            logFile.write(logLines.join("\n").toUtf8());
        };

        const auto cut = [&]() -> QVariantMap {
            writeLog();
            return {{"canceled", true}, {"movedCount", movedCount}, {"failed", failed},
                    {"message", tr("Operation canceled.") + ' ' + told()}};
        };
        if (stopped()) return cut();

        for (int i = 0; i < total; i++) {
            if (stopped()) return cut();

            QString filePath = fitsFiles[i];
            QFileInfo info(filePath);

            auto header = FitsParser::parseHeader(filePath);
            auto [frameType, method] = FitsScanner::detectFrameType(header, info.fileName());

            if (frameType == "LIGHT" && (method == "assumed" || isStack(header, info.fileName()))) continue;

            QString destDir = info.dir().absoluteFilePath(subfolderName.value(frameType, "unknown"));
            QDir().mkpath(destDir);
            QString destPath = destDir + "/" + info.fileName();

            if (QFileInfo::exists(destPath)) {
                alreadyThere++;
            } else if (PhotoIntake::moveFile(filePath, destPath, &m_canceled)) {
                moveMark(filePath, destPath);
                movedCount++;
                emit fileProcessed(QString("[%1] %2 → %3").arg(frameType, filePath, destPath));
                logLines.append(QString("[%1] %2 | %3 | %4")
                    .arg(QDateTime::currentDateTime().toString(Qt::ISODate))
                    .arg(frameType, -5)
                    .arg(method, -8)
                    .arg(info.fileName()));
                logLines.append(QString("    FROM: %1").arg(filePath));
                logLines.append(QString("    TO:   %1").arg(destPath));
                logLines.append("");
            } else if (stopped()) {
                return cut();
            } else {
                failed++;
            }

            if (i % 10 == 0) report(i, total, tr("Organizing files (%1/%2)...").arg(i).arg(total));
        }

        writeLog();

        report(total, total, tr("Siril Prep complete!"));

        return {
            {"success", true},
            {"movedCount", movedCount},
            {"failed", failed},
            {"message", told()}
        };
    });
}

void FileOrganizer::removeEmptyFolders(const QStringList &folders)
{
    launchTool(folders, [this](const QStringList &dirPaths) -> QVariantMap {
        int deletedCount = 0;
        for (const QString &dir : dirPaths) {
            if (stopped()) break;
            removeEmptyRecursive(dir, dir, deletedCount);
        }

        if (stopped()) {
            return {{"canceled", true}, {"deletedCount", deletedCount},
                    {"message", tr("Operation canceled.") + ' ' + tr("Removed %1 empty folder(s).").arg(deletedCount)}};
        }

        report(0, 0, tr("Empty folder removal complete!"));

        return {{"success", true}, {"deletedCount", deletedCount},
                {"message", tr("Removed %1 empty folder(s).").arg(deletedCount)}};
    });
}
