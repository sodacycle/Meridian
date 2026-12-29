#include "fitsscanner.h"
#include <QDir>
#include "pathrules.h"
#include "phototime.h"
#include "fitsparser.h"
#include "fitspixelreader.h"
#include "sessionstore.h"
#include "workers.h"
#include <cmath>
#include <QDirIterator>
#include <QFileInfo>
#include <QDateTime>
#include <QtConcurrent>
#include <QRegularExpression>
#include <QSet>
#include <QFileDialog>
#include <QElapsedTimer>
#include <QThreadPool>
#include <algorithm>
#include <utility>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

static constexpr int kWorthPreviewing = 200;
static constexpr int kReaders = 6;
static constexpr int kBatch = 60;

static const QStringList STACKING_SOFTWARE = {
    "siril", "deepskystacker", "pixinsight", "astropixelprocessor",
    "autostakkert", "registax", "sequator", "starry landscape stacker"
};

static const QSet<QString> SCAN_SKIP_DIRS = { "stacked", "process", "rejected" };
static const QSet<QString> FILE_LIST_SKIP_DIRS = { "stacked", "process", "darks", "flats", "bias", "biases", "rejected" };
static const QHash<QString, QString> CALIBRATION_DIRS = {
    { "darks", "DARK" }, { "flats", "FLAT" }, { "bias", "BIAS" }, { "biases", "BIAS" }
};

QVariantMap MetadataEntry::toVariantMap() const
{
    return {
        {QStringLiteral("Frame Type"), frameType},
        {QStringLiteral("File"), file},
        {QStringLiteral("Path"), path},
        {QStringLiteral("Target"), target},
        {QStringLiteral("Start Time UTC"), startTimeUtc},
        {QStringLiteral("End Time UTC"), endTimeUtc},
        {QStringLiteral("Exposure Time s"), exposureTimeS},
        {QStringLiteral("Number of Subs"), numberOfSubs},
        {QStringLiteral("Total Exposure Time s"), totalExposureTimeS},
        {QStringLiteral("Telescope"), telescope},
        {QStringLiteral("Camera Model"), cameraModel},
        {QStringLiteral("Sensor Temperature C"), sensorTemperatureC},
        {QStringLiteral("RA"), ra},
        {QStringLiteral("DEC"), dec},
        {QStringLiteral("Latitude"), latitude},
        {QStringLiteral("Longitude"), longitude},
        {QStringLiteral("Binning"), binning},
        {QStringLiteral("Filter Used"), filterUsed},
        {QStringLiteral("Gain"), gain},
        {QStringLiteral("Focal Length mm"), focalLengthMm},
        {QStringLiteral("Aperture mm"), apertureMm},
        {QStringLiteral("Focus Position"), focusPosition},
        {QStringLiteral("Image Type"), imageType},
        {QStringLiteral("Stacking Software"), stackingSoftware},
        {QStringLiteral("Rejected"), rejected},
        {QStringLiteral("File Size"), fileSize}
    };
}

QVariantMap TargetSummaryEntry::toVariantMap() const
{
    return {
        {QStringLiteral("Target"), target},
        {QStringLiteral("FITS Count"), fitsCount},
        {QStringLiteral("Files With Exposure"), filesWithExposure},
        {QStringLiteral("Total Integration Time"),   FitsScanner::formatHMS(totalIntegrationTimeS)},
        {QStringLiteral("Total Integration Time s"), totalIntegrationTimeS}
    };
}

QVariantMap CalibrationSummaryEntry::toVariantMap() const
{
    return {
        {QStringLiteral("Frame Type"), frameType},
        {QStringLiteral("Exposure Time s"), exposureTimeS},
        {QStringLiteral("Gain"), gain},
        {QStringLiteral("Binning"), binning},
        {QStringLiteral("Sensor Temp C"), sensorTempC},
        {QStringLiteral("Count"), count},
        {QStringLiteral("Most Recent"), mostRecent}
    };
}

FitsScanner::FitsScanner(QObject *parent) : QObject(parent)
{
    m_goneTimer.setSingleShot(true);
    connect(&m_goneTimer, &QTimer::timeout, this, &FitsScanner::showWithoutGone);
}

FitsScanner::~FitsScanner()
{
    m_canceled.storeRelaxed(1);
    for (QFutureWatcherBase *watcher : findChildren<QFutureWatcherBase *>()) {
        watcher->cancel();
        watcher->waitForFinished();
    }
}

bool FitsScanner::isRunning() const { return m_running; }
int FitsScanner::filesProcessed() const { return m_filesProcessed; }
int FitsScanner::filesTotal() const { return m_filesTotal; }
QString FitsScanner::statusText() const { return m_statusText; }
QString FitsScanner::currentFile() const { return m_currentFile; }

bool FitsScanner::metadataIndicatesStacking(const QHash<QString, QVariant> &header)
{
    if (header.isEmpty()) return false;

    QStringList stackCountKeys = {"STACKCNT", "NFRAMES", "NSTACK", "FRAMES"};
    for (const auto &key : stackCountKeys) {
        if (header.contains(key)) {
            bool ok;
            int val = header[key].toInt(&ok);
            if (ok && val > 1) return true;
        }
    }

    QStringList stackFlagKeys = {"STACKTYP", "STACKED", "COMBINED"};
    for (const auto &key : stackFlagKeys) {
        if (header.contains(key) && !header[key].isNull())
            return true;
    }

    if (header.contains("CREATOR")) return false;

    QStringList softwareKeys = {"PROGRAM", "SOFTWARE", "HISTORY", "COMMENT"};
    for (const auto &key : softwareKeys) {
        if (!header.contains(key)) continue;
        QString val = header[key].toString().toLower();
        for (const auto &sw : STACKING_SOFTWARE) {
            if (val.contains(sw)) return true;
        }
    }

    return false;
}

QString FitsScanner::anyField(const QHash<QString, QVariant> &header,
                              const QStringList &keys,
                              const QString &fallback)
{
    for (const auto &key : keys) {
        if (header.contains(key)) {
            QVariant val = header[key];
            if (!val.isNull() && val.isValid() && val.toString() != "")
                return val.toString();
        }
    }
    return fallback;
}

QString FitsScanner::formatHMS(double totalSeconds)
{
    const int total = FitsPixelReader::whole(totalSeconds);
    int hours = total / 3600;
    int minutes = (total % 3600) / 60;
    int seconds = total % 60;
    QString result;
    if (hours > 0) result += QString("%1h ").arg(hours);
    if (minutes > 0) result += QString("%1m ").arg(minutes);
    result += QString("%1s").arg(seconds);
    return result.trimmed();
}

FitsScanner::FrameTypeResult FitsScanner::detectFrameType(
    const QHash<QString, QVariant> &header, const QString &filename)
{
    QString imgtyp = anyField(header, {"IMAGETYP", "IMTYPE", "FRAME", "TYPE"}).toUpper();
    if (imgtyp.contains("LIGHT")) return {"LIGHT", "metadata"};
    if (imgtyp.contains("DARK"))  return {"DARK", "metadata"};
    if (imgtyp.contains("FLAT"))  return {"FLAT", "metadata"};
    if (imgtyp.contains("BIAS"))  return {"BIAS", "metadata"};

    QString f = filename.toUpper();
    if (f.startsWith("LIGHT_"))                                return {"LIGHT", "filename-prefix"};
    if (f.startsWith("DARK_")  || f.startsWith("DSO_DARK_"))  return {"DARK", "filename-prefix"};
    if (f.startsWith("FLAT_")  || f.startsWith("DSO_FLAT_"))  return {"FLAT", "filename-prefix"};
    if (f.startsWith("BIAS_"))                                 return {"BIAS", "filename-prefix"};

    QString stem = f;
    static const QRegularExpression ending("\\.(FITS?)$"), others("[^A-Z]+");
    stem.replace(ending, "");
    stem.replace(others, " ");
    stem = stem.trimmed();

    auto hasWord = [&](const QString &w) {
        return stem.split(" ", Qt::SkipEmptyParts).contains(w);
    };

    if (hasWord("LIGHT") || hasWord("LIGHTS"))  return {"LIGHT", "filename-substring"};
    if (hasWord("DARK")  || hasWord("DARKS"))   return {"DARK", "filename-substring"};
    if (hasWord("FLAT")  || hasWord("FLATS"))   return {"FLAT", "filename-substring"};
    if (hasWord("BIAS")  || hasWord("BIASES"))  return {"BIAS", "filename-substring"};

    return {"LIGHT", "assumed"};
}

QString FitsScanner::extractTargetFromFilename(const QString &filename)
{
    static const QRegularExpression re("^Light_(.+?)_\\d+\\.\\d+s_");
    auto match = re.match(filename);
    if (match.hasMatch()) {
        return match.captured(1).replace("_", " ");
    }
    return {};
}

QString FitsScanner::classifyCatalog(const QString &targetName)
{
    QString name = targetName.toUpper().trimmed();
    name.replace("MOSAIC", "").replace("PANEL", "");
    name.replace("-", " ");
    name = name.simplified();

    if (name.startsWith("M ")) return "Messier";
    if (name.startsWith("NGC")) return "NGC";
    if (name.startsWith("IC")) return "IC";
    if (name.startsWith("CALDWELL")) return "Caldwell";
    if (name.startsWith("SH2") || name.startsWith("SH ")) return "Sharpless";
    if (name.startsWith("BARNARD") || name.startsWith("B ")) return "Barnard";
    if (name.startsWith("LDN")) return "LDN";
    if (name.startsWith("LBN")) return "LBN";
    if (name.startsWith("ABELL")) return "Abell";
    if (name.startsWith("PGC")) return "PGC";
    if (name.startsWith("UGC")) return "UGC";
    return "Other";
}

QString FitsScanner::plainTarget(const QString &name)
{
    static const QRegularExpression mosaicTerm(
        R"([\s_\-]*(mosaic|panel|pano|panorama)[\s_\-]*\d*)",
        QRegularExpression::CaseInsensitiveOption);
    QString normalized = name;
    normalized.remove(mosaicTerm);
    normalized = normalized.simplified();
    return normalized.isEmpty() ? name : normalized;
}

bool FitsScanner::leadsRound(const QFileInfo &folder, const QString &dir, QSet<QString> &linked)
{
    if (!folder.isSymLink() && !folder.isJunction()) return false;
    const QString target = folder.canonicalFilePath();
    if (target.isEmpty() || linked.contains(target) || PathRules::isWithin(QFileInfo(dir).canonicalFilePath(), target)) return true;
    linked.insert(target);
    return false;
}

void FitsScanner::listPhotos(const QString &dir, QList<PhotoFile> &files, QSet<QString> &seen, QSet<QString> &linked, QStringList &measurements)
{
    if (m_canceled.loadRelaxed()) return;

    QStringList folders;
    QSet<QString> marks;
    const qsizetype first = files.size();
    QDirIterator it(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        if (m_canceled.loadRelaxed()) return;
        it.next();
        const QFileInfo info = it.fileInfo();
        const QString name = info.fileName();
        if (info.isDir()) {
            if (!SCAN_SKIP_DIRS.contains(name.toLower()) && !PathRules::holdsCopies(info.absoluteFilePath()) && !leadsRound(info, dir, linked))
                folders << info.absoluteFilePath();
        } else if (name.endsWith(QLatin1String(".mrj"))) {
            marks.insert(info.absoluteFilePath().chopped(4));
        } else if (name.endsWith(QLatin1String(".fit"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".fits"), Qt::CaseInsensitive)) {
            PhotoFile file;
            file.path = info.absoluteFilePath();
            if (seen.contains(file.path)) continue;
            seen.insert(file.path);
            file.mtime = info.lastModified().toSecsSinceEpoch();
            file.size  = info.size();
            files.append(file);
        } else if (name.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
            measurements << info.absoluteFilePath();
        }
    }
    for (qsizetype i = first; i < files.size(); ++i)
        files[i].rejected = marks.contains(files.at(i).path);
    for (const QString &folder : std::as_const(folders))
        listPhotos(folder, files, seen, linked, measurements);
}

std::optional<MetadataEntry> FitsScanner::guessFromName(const PhotoFile &file)
{
    static const QRegularExpression pattern(
        QStringLiteral("^Light_(.+?)_(\\d+\\.\\d+)s_([^_]+)_(\\d{8}-\\d{6})(_\\d+)?\\.fits?$"), QRegularExpression::CaseInsensitiveOption);
    const QString name = QFileInfo(file.path).fileName();
    const auto match = pattern.match(name);
    if (!match.hasMatch()) return std::nullopt;

    MetadataEntry entry;
    entry.frameType = QStringLiteral("LIGHT");
    entry.file      = name;
    entry.path      = file.path;
    entry.fileMtime = file.mtime;
    entry.fileSize  = file.size;
    entry.rejected  = file.rejected;
    entry.target    = plainTarget(match.captured(1).replace('_', ' '));
    entry.exposureTimeS = entry.totalExposureTimeS = match.captured(2).toDouble();
    entry.filterUsed = match.captured(3);
    const QString when = match.captured(4);
    const auto digits = [&when](int from, int count) { return QStringView(when).mid(from, count).toInt(); };
    const QDateTime start = PhotoTime::fromLocalClock(QDate(digits(0, 4), digits(4, 2), digits(6, 2)), QTime(digits(9, 2), digits(11, 2), digits(13, 2)));
    if (start.isValid()) {
        entry.startTimeUtc = start.toString("yyyy-MM-dd HH:mm:ss");
        entry.endTimeUtc   = start.addSecs(qint64(entry.exposureTimeS)).toString("yyyy-MM-dd HH:mm:ss");
    }
    entry.binning = QStringLiteral("1x1");
    for (QString *field : { &entry.telescope, &entry.cameraModel, &entry.sensorTemperatureC, &entry.ra, &entry.dec, &entry.latitude,
                            &entry.longitude, &entry.gain, &entry.focalLengthMm, &entry.apertureMm, &entry.focusPosition,
                            &entry.imageType, &entry.stackingSoftware })
        *field = QStringLiteral("Unknown");
    return entry;
}

std::optional<MetadataEntry> FitsScanner::readPhoto(PhotoFile &file)
{
    const QString fileName = QFileInfo(file.path).fileName();
    const auto header = FitsParser::parseHeader(file.path, &file.damaged);
    if (header.isEmpty() && !QFile::exists(file.path)) return std::nullopt;

    auto [frameType, method] = detectFrameType(header, fileName);
    if (method == QLatin1String("assumed"))
        frameType = CALIBRATION_DIRS.value(QFileInfo(file.path).dir().dirName().toLower(), frameType);

    bool isStacked = false;
    if (frameType == "LIGHT") {
        isStacked = metadataIndicatesStacking(header);
        if (!isStacked) {
            isStacked = fileName.startsWith("Stacked_") || fileName.startsWith("DSO_Stacked_");
        }
    }

    if (isStacked) return std::nullopt;

    MetadataEntry entry;
    entry.frameType = frameType;
    entry.file = fileName;
    entry.path = file.path;
    entry.fileMtime = file.mtime;
    entry.fileSize = file.size;

    QString targetFromFilename = extractTargetFromFilename(fileName);
    if (!targetFromFilename.isEmpty()) {
        entry.target = targetFromFilename;
    } else {
        entry.target = anyField(header, {"OBJECT", "TARGET", "TITLE"}, "Unknown");
    }

    entry.target = plainTarget(entry.target);

    entry.exposureTimeS = anyField(header, {"EXPTIME", "EXPOSURE", "EXPOSURE_TIME"}, "0").toDouble();
    entry.numberOfSubs = anyField(header, {"STACKCNT", "NFRAMES", "NSTACK", "FRAMES"}, "1").toInt();

    if (header.contains("TOTALEXP")) {
        entry.totalExposureTimeS = header["TOTALEXP"].toDouble();
    } else {
        entry.totalExposureTimeS = entry.numberOfSubs * entry.exposureTimeS;
    }
    for (double *seconds : { &entry.exposureTimeS, &entry.totalExposureTimeS })
        if (!(*seconds >= 0.0 && *seconds <= 1e9)) *seconds = 0.0;

    QString startTime = anyField(header, {"DATE-OBS", "DATEOBS", "DATE_OBS", "DATE"}, "Unknown");
    entry.startTimeUtc = startTime;
    const QDateTime dt = PhotoTime::fromUtcText(startTime);
    if (dt.isValid()) {
        entry.startTimeUtc = dt.toString("yyyy-MM-dd HH:mm:ss");
        QDateTime endDt = dt.addSecs(static_cast<qint64>(entry.totalExposureTimeS));
        entry.endTimeUtc = endDt.toString("yyyy-MM-dd HH:mm:ss");
    }

    entry.cameraModel = anyField(header, {"CREATOR", "INSTRUME", "CAMERA", "CAM"}, "Unknown");
    entry.telescope = anyField(header, {"TELESCOP", "TELESCOPE"}, "Unknown");
    static const QRegularExpression seestarSerial("^S\\d+[^_]*_[0-9a-f]+$",
                                                  QRegularExpression::CaseInsensitiveOption);
    const bool seestar = entry.cameraModel.contains("Seestar", Qt::CaseInsensitive);
    if (entry.telescope == "Unknown" || (seestar && seestarSerial.match(entry.telescope).hasMatch()))
        entry.telescope = entry.cameraModel;

    entry.sensorTemperatureC = anyField(header, {"CCD-TEMP", "CCD_TEMP"}, "Unknown");
    entry.ra = anyField(header, {"RA"}, "Unknown");
    entry.dec = anyField(header, {"DEC"}, "Unknown");
    entry.latitude = anyField(header, {"SITELAT", "LATITUDE", "OBS-LAT"}, "Unknown");
    entry.longitude = anyField(header, {"SITELONG", "LONGITUDE", "OBS-LONG"}, "Unknown");
    entry.binning = QString("%1x%2")
        .arg(anyField(header, {"XBINNING"}, "1"))
        .arg(anyField(header, {"YBINNING"}, "1"));
    entry.filterUsed = anyField(header, {"FILTER", "FILTER1"}, "Unknown");
    entry.gain = anyField(header, {"GAIN"}, "Unknown");
    entry.focalLengthMm = anyField(header, {"FOCALLEN", "FOCAL_LENGTH"}, "Unknown");
    entry.apertureMm = anyField(header, {"APERTURE"}, "Unknown");
    entry.focusPosition = anyField(header, {"FOCUSPOS", "FOCUS_POSITION"}, "Unknown");
    entry.imageType = anyField(header, {"IMAGETYP", "IMTYPE"}, "Unknown");
    entry.stackingSoftware = anyField(header, {"CREATOR", "SOFTWARE", "STACKING_SOFTWARE"}, "Unknown");

    entry.rejected = file.rejected;
    return entry;
}

void FitsScanner::sortByPlaceOnDisk(QList<PhotoFile *> &files)
{
#ifdef Q_OS_UNIX
    for (PhotoFile *file : files) {
        if (m_canceled.loadRelaxed()) return;
        struct stat info;
        if (::stat(QFile::encodeName(file->path).constData(), &info) == 0)
            file->place = { quint64(info.st_dev), quint64(info.st_ino) };
    }
#endif
    std::stable_sort(files.begin(), files.end(), [](const PhotoFile *a, const PhotoFile *b) { return a->place < b->place; });
}

void FitsScanner::showProgress(int done, int total, const QString &file)
{
    QMetaObject::invokeMethod(this, [this, done, total, file] {
        if (!m_running) return;
        m_filesProcessed = done;
        m_filesTotal     = total;
        m_currentFile    = file;
        m_statusText     = tr("Processing file %1...").arg(done);
        emit progressChanged();
    }, Qt::QueuedConnection);
}

ScanLists FitsScanner::toLists(const ScanResult &result)
{
    ScanLists lists;
    lists.metadata.reserve(result.metadataList.size());
    for (const auto &e : result.metadataList)       lists.metadata.append(e.toVariantMap());
    for (const auto &e : result.targetSummary)      lists.targets.append(e.toVariantMap());
    for (const auto &e : result.calibrationSummary) lists.calibration.append(e.toVariantMap());
    return lists;
}

ScanResult FitsScanner::readFolders(const QStringList &paths)
{
    QList<PhotoFile> files;
    QSet<QString> seen;
    QStringList measurements;
    for (const QString &path : paths) {
        QMetaObject::invokeMethod(this, [this, path] {
            m_currentScanDirectory = path;
            emit currentScanDirectoryChanged();
        }, Qt::QueuedConnection);
        QSet<QString> linked { QFileInfo(path).canonicalFilePath() };
        listPhotos(path, files, seen, linked, measurements);
    }
    if (m_canceled.loadRelaxed())
        for (const MetadataEntry &known : std::as_const(m_known)) {
            if (seen.contains(known.path)
                || std::none_of(paths.cbegin(), paths.cend(), [&](const QString &folder) { return PathRules::isWithin(known.path, QDir::cleanPath(folder)); }))
                continue;
            PhotoFile file;
            file.path = known.path;
            file.mtime = known.fileMtime;
            file.size = known.fileSize;
            file.rejected = known.rejected;
            files.append(file);
        }
    const int total = int(files.size());

    QList<PhotoFile *> unread;
    for (PhotoFile &file : files) {
        const auto known = m_known.constFind(file.path);
        if (known != m_known.cend() && known->fileMtime == file.mtime && known->fileSize == file.size) {
            file.entry = *known;
            file.entry->rejected = file.rejected;
            continue;
        }
        const auto skipped = m_knownSkipped.constFind(file.path);
        if (skipped != m_knownSkipped.cend() && skipped->mtime == file.mtime && skipped->size == file.size)
            file.read = true;
        else
            unread << &file;
    }
    m_knownSkipped.clear();
    int done = total - int(unread.size());
    showProgress(done, total, {});

    const auto collect = [&](bool guesses) {
        QList<MetadataEntry> entries;
        entries.reserve(files.size());
        for (const PhotoFile &file : std::as_const(files)) {
            if (file.entry) { entries << *file.entry; continue; }
            if (!guesses || file.read) continue;
            if (const auto known = m_known.constFind(file.path); known != m_known.cend()) {
                entries << *known;
                entries.last().rejected = file.rejected;
            } else if (const auto guess = guessFromName(file)) {
                entries << *guess;
            }
        }
        return aggregateEntries(entries);
    };

    bool manyUnnamed = false;
    if (unread.size() > kWorthPreviewing && !m_canceled.loadRelaxed()) {
        const auto unnamed = std::count_if(unread.cbegin(), unread.cend(), [](const PhotoFile *file) { return !guessFromName(*file); });
        manyUnnamed = unnamed * 5 > unread.size();
        const ScanLists lists = toLists(collect(true));
        emit partialScanCompleted(lists.metadata, lists.targets, lists.calibration);
        emit photosReady(int(lists.metadata.size()), false);
    }

    sortByPlaceOnDisk(unread);
    QThreadPool pool;
    pool.setMaxThreadCount(kReaders);
    QElapsedTimer clock, sinceShown;
    clock.start();
    sinceShown.start();
    qint64 nextShow = 20000;
    QList<MetadataEntry> fresh;
    QList<SkippedFile> passed;
    for (qsizetype at = 0; at < unread.size() && !m_canceled.loadRelaxed(); at += kBatch) {
        const QList<PhotoFile *> batch = unread.mid(at, kBatch);
        QtConcurrent::blockingMap(&pool, batch, [this](PhotoFile *file) {
            if (m_canceled.loadRelaxed()) return;
            file->entry = readPhoto(*file);
            file->read = true;
        });
        for (const PhotoFile *file : batch) {
            if (!file->read) continue;
            ++done;
            if (file->entry) fresh << *file->entry;
            else passed << SkippedFile{ file->path, file->mtime, file->size };
        }
        showProgress(done, total, batch.last()->path);
        if (clock.elapsed() > 5000) {
            keepProgress(std::exchange(fresh, {}), std::exchange(passed, {}));
            clock.restart();
        }
        if (manyUnnamed && sinceShown.elapsed() > nextShow) {
            const ScanLists lists = toLists(collect(true));
            emit partialScanCompleted(lists.metadata, lists.targets, lists.calibration);
            emit photosReady(int(lists.metadata.size()), false);
            nextShow *= 2;
            sinceShown.restart();
        }
    }

    QMetaObject::invokeMethod(this, [this] {
        m_currentScanDirectory.clear();
        emit currentScanDirectoryChanged();
    }, Qt::QueuedConnection);

    const bool canceled = m_canceled.loadRelaxed();
    keepProgress(fresh, passed);
    ScanResult result = collect(canceled);
    m_known.clear();
    for (const PhotoFile &file : std::as_const(files)) {
        if (file.read && !file.entry) result.skipped << SkippedFile{ file.path, file.mtime, file.size };
        if (file.damaged) result.damaged << file.path;
    }
    result.canceled = canceled;
    result.measurements = measurements;
    result.lists = toLists(result);
    return result;
}

void FitsScanner::keepProgress(const QList<MetadataEntry> &entries, const QList<SkippedFile> &skipped)
{
    if (entries.isEmpty() && skipped.isEmpty()) return;
    QMetaObject::invokeMethod(this, [this, entries, skipped] {
        if (m_store) m_store->addPhotos(entries, skipped);
    }, Qt::QueuedConnection);
}

QStringList FitsScanner::directories() const { return m_directories; }
QStringList FitsScanner::measurementFiles() const { return m_measurements; }

void FitsScanner::keepMeasurements(const ScanResult &result, const QStringList &readFolders)
{
    QStringList files = m_measurements;
    if (m_store) files += m_store->measurementFiles();
    if (!result.canceled)
        files.removeIf([&](const QString &file) {
            return std::any_of(readFolders.cbegin(), readFolders.cend(), [&](const QString &folder) { return PathRules::isWithin(file, QDir::cleanPath(folder)); });
        });
    files += result.measurements;
    files.sort();
    files.removeDuplicates();
    if (m_store) m_store->setMeasurementFiles(files);
    showMeasurements(files, true);
}

void FitsScanner::showMeasurements(const QStringList &files, bool always)
{
    if (!always && files == m_measurements) return;
    m_measurements = files;
    emit measurementFilesChanged();
}

void FitsScanner::collectFitsFiles(const QString &dir, QSet<QString> &linked, QStringList &out) const
{
    static const QRegularExpression fitsRe("\\.(fit|fits)$", QRegularExpression::CaseInsensitiveOption);

    QDirIterator it(dir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        QFileInfo info = it.fileInfo();
        if (info.isDir()) {
            if (!FILE_LIST_SKIP_DIRS.contains(info.fileName().toLower()) && !PathRules::holdsCopies(info.absoluteFilePath()) && !leadsRound(info, dir, linked))
                collectFitsFiles(info.absoluteFilePath(), linked, out);
            continue;
        }
        if (info.fileName().contains(fitsRe))
            out.append(info.absoluteFilePath());
    }
}

QStringList FitsScanner::listFitsFiles() const
{
    QStringList files;
    for (const QString &dir : m_directories) {
        QSet<QString> linked { QFileInfo(dir).canonicalFilePath() };
        collectFitsFiles(dir, linked, files);
    }
    files.sort(Qt::CaseInsensitive);
    files.removeDuplicates();
    return files;
}

QStringList FitsScanner::listFitsInDir(const QString &dir) const
{
    static const QRegularExpression fitsRe("\\.(fit|fits)$", QRegularExpression::CaseInsensitiveOption);

    QStringList files;
    QDirIterator it(dir, QDir::Files | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        if (info.fileName().contains(fitsRe))
            files.append(info.absoluteFilePath());
    }
    files.sort(Qt::CaseInsensitive);
    return files;
}
QString FitsScanner::currentScanDirectory() const { return m_currentScanDirectory; }

QString FitsScanner::selectDirectory()
{
    QString dir = QFileDialog::getExistingDirectory(nullptr,
        tr("Select Directory with FITS Files"));
    if (!dir.isEmpty())
        addDirectory(dir);
    return dir;
}

void FitsScanner::addDirectory(const QString &path)
{
    const QString folder = QDir::cleanPath(path);
    if (path.isEmpty() || m_directories.contains(folder, PathRules::kCase)) return;
    m_directories.append(folder);
    m_statusText = m_directories.size() == 1
        ? tr("1 folder added. Ready to scan.")
        : tr("%1 folders added. Ready to scan.").arg(m_directories.size());
    emit directoriesChanged();
    emit progressChanged();
}

void FitsScanner::removeDirectory(int index)
{
    if (index < 0 || index >= m_directories.size()) return;
    m_directories.removeAt(index);
    emit directoriesChanged();
    if (m_running) m_forgetLater = true;
    else forgetRemoved();
}

void FitsScanner::forgetRemoved()
{
    m_forgetLater = false;
    QStringList files = m_measurements;
    files.removeIf([this](const QString &file) {
        return std::none_of(m_directories.cbegin(), m_directories.cend(), [&](const QString &folder) { return PathRules::isWithin(file, folder); });
    });
    const bool fewer = m_store && m_store->forgetOutside(m_directories);
    showMeasurements(files);
    if (fewer) showSaved();
}

void FitsScanner::forgetPhotos(const QStringList &paths)
{
    if (paths.isEmpty() || !m_store) return;
    m_gone += paths;
    if (!m_goneTimer.isActive()) m_goneTimer.start(300);
}

void FitsScanner::showWithoutGone()
{
    if (m_gone.isEmpty() || !m_store) return;
    if (m_running) {
        m_goneTimer.start(300);
        return;
    }
    m_gone.removeIf([](const QString &path) { return QFileInfo::exists(path); });
    m_store->forgetPhotos(m_gone);
    m_gone.clear();
    const ScanLists lists = toLists(aggregateEntries(m_store->loadAll()));
    emit photosForgotten(lists.metadata, lists.targets, lists.calibration);
}

void FitsScanner::showSaved()
{
    const ScanResult r = aggregateEntries(m_store->loadAll());
    const ScanLists lists = toLists(r);
    m_filesProcessed = r.metadataList.size();
    emit scanCompleted(lists.metadata, lists.targets, lists.calibration);
    emit photosReady(int(lists.metadata.size()), true);
}

void FitsScanner::clearDirectories()
{
    if (m_directories.isEmpty()) return;
    m_directories.clear();
    emit directoriesChanged();
}

ScanResult FitsScanner::aggregateEntries(const QList<MetadataEntry> &metadataList) const
{
    ScanResult result;
    result.metadataList = metadataList;

    QMap<QString, TargetSummaryEntry> targets;
    for (const auto &e : metadataList) {
        if (e.frameType != "LIGHT") continue;
        QString name = e.target.isEmpty() ? "Unknown" : e.target;
        auto &t = targets[name];
        t.target = name;
        t.fitsCount++;
        if (!std::isnan(e.totalExposureTimeS) && e.totalExposureTimeS > 0) {
            t.totalIntegrationTimeS += e.totalExposureTimeS;
            t.filesWithExposure++;
        }
    }
    for (auto &t : targets)
        result.targetSummary.append(t);

    QMap<QString, CalibrationSummaryEntry> calGroups;
    QSet<QString> calTypes = {"DARK", "FLAT", "BIAS"};
    for (const auto &e : metadataList) {
        if (!calTypes.contains(e.frameType)) continue;
        bool measured = false;
        const double degrees = e.sensorTemperatureC.toDouble(&measured);
        const QString temperature = measured ? QString::number(std::round(degrees * 10.0) / 10.0 + 0.0) : e.sensorTemperatureC;
        QString key = QString("%1|%2|%3|%4|%5")
            .arg(e.frameType).arg(e.exposureTimeS)
            .arg(e.gain).arg(e.binning).arg(temperature);
        auto &c = calGroups[key];
        c.frameType     = e.frameType;
        c.exposureTimeS = e.exposureTimeS;
        c.gain          = e.gain;
        c.binning       = e.binning;
        c.sensorTempC   = temperature;
        c.count++;
        if (e.startTimeUtc != "Unknown" && e.startTimeUtc > c.mostRecent)
            c.mostRecent = e.startTimeUtc;
    }
    auto calList = calGroups.values();
    QMap<QString, int> typeOrder = {{"DARK", 0}, {"FLAT", 1}, {"BIAS", 2}};
    std::sort(calList.begin(), calList.end(), [&](const auto &a, const auto &b) {
        return typeOrder.value(a.frameType, 9) < typeOrder.value(b.frameType, 9);
    });
    for (auto &c : calList) {
        if (c.mostRecent.isEmpty()) c.mostRecent = "Unknown";
        result.calibrationSummary.append(c);
    }
    return result;
}

void FitsScanner::scanDirectories()
{
    scan(m_directories);
}

void FitsScanner::scanDirectory(const QString &dirPath)
{
    scan({ dirPath });
}

void FitsScanner::scan(const QStringList &paths)
{
    if (m_running || paths.isEmpty()) return;
    m_running = true;
    m_canceled.storeRelaxed(0);
    m_filesProcessed = m_filesTotal = 0;
    m_statusText = tr("Scanning files...");
    emit runningChanged();
    emit progressChanged();

    m_lastScanRoots = paths;
    m_known = m_store ? m_store->loadByPath() : QHash<QString, MetadataEntry>();
    m_knownSkipped = m_store ? m_store->loadSkipped() : QHash<QString, SkippedFile>();
    if (m_store) {
        m_store->setDirectories(m_directories);
        m_store->setUnfinished(true);
    }

    auto *watcher = new QFutureWatcher<ScanResult>(this);
    connect(watcher, &QFutureWatcher<ScanResult>::finished, this, [this, watcher]() {
        onScanFinished(watcher);
    });
    watcher->setFuture(QtConcurrent::run(&Workers::jobs(), [this, paths] { return readFolders(paths); }));
}

void FitsScanner::onScanFinished(QFutureWatcher<ScanResult> *watcher)
{
    const ScanResult result = watcher->result();
    QStringList reachableRoots;
    for (const QString &root : std::as_const(m_lastScanRoots)) {
        const QFileInfo info(root);
        if (info.isDir() && info.isReadable())
            reachableRoots.append(root);
    }
    if (m_store) {
        if (!result.canceled) m_store->syncScan(reachableRoots, result.metadataList, result.skipped);
        m_store->setDirectories(m_directories);
        m_store->setUnfinished(false);
    }
    m_running = false;
    keepMeasurements(result, reachableRoots);
    emit scanCompleted(result.lists.metadata, result.lists.targets, result.lists.calibration);
    emit photosReady(int(result.lists.metadata.size()), true);
    if (!result.damaged.isEmpty()) emit photosDamaged(result.damaged);
    m_currentFile.clear();
    emit runningChanged();
    emit progressChanged();
    watcher->deleteLater();
    if (m_forgetLater) forgetRemoved();
}

void FitsScanner::cancel()
{
    m_canceled.storeRelaxed(1);
}

void FitsScanner::setSessionStore(SessionStore *store)
{
    m_store = store;
    if (m_store) connect(m_store, &SessionStore::startedFresh, this, [this] { showMeasurements({}); });
}

void FitsScanner::loadSession()
{
    if (m_running || !m_store) return;

    m_directories = m_store->savedDirectories();
    if (!m_directories.isEmpty()) m_store->forgetOutside(m_directories);
    emit directoriesChanged();

    m_statusText = tr("Loading saved session...");
    emit progressChanged();

    const ScanResult r = aggregateEntries(m_store->loadAll());
    const ScanLists lists = toLists(r);

    m_filesProcessed = r.metadataList.size();
    m_statusText = tr("Loaded %1 file(s) from saved session.").arg(m_filesProcessed);
    emit progressChanged();

    emit scanCompleted(lists.metadata, lists.targets, lists.calibration);
    emit photosReady(int(lists.metadata.size()), true);
    showMeasurements(m_store->measurementFiles());
    if (m_store->unfinished()) scanDirectories();
}
