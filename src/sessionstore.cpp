#include "sessionstore.h"
#include <algorithm>
#include "pathrules.h"

#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>

SessionStore::SessionStore(QObject *parent) : QObject(parent) {}

static constexpr int kHeaderReaderVersion = 1;

bool SessionStore::open()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        return false;
    QDir().mkpath(dir);

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"));
    m_db.setDatabaseName(dir + QStringLiteral("/session.db"));
    if (!m_db.open())
        return false;

    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));

    ensureSchema();
    m_ready = true;
    return true;
}

void SessionStore::ensureSchema()
{
    QSqlQuery q(m_db);
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS files ("
        "path TEXT PRIMARY KEY, mtime INTEGER, size INTEGER, "
        "frameType TEXT, file TEXT, target TEXT, startTimeUtc TEXT, endTimeUtc TEXT, "
        "exposureTimeS REAL, numberOfSubs INTEGER, totalExposureTimeS REAL, "
        "telescope TEXT, cameraModel TEXT, sensorTemperatureC TEXT, ra TEXT, dec TEXT, "
        "latitude TEXT, longitude TEXT, binning TEXT, filterUsed TEXT, gain TEXT, "
        "focalLengthMm TEXT, apertureMm TEXT, focusPosition TEXT, imageType TEXT, "
        "stackingSoftware TEXT, rejected INTEGER)"));
    q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS scan_dirs (path TEXT PRIMARY KEY)"));
    q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT)"));

    q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS skipped (path TEXT PRIMARY KEY, mtime INTEGER, size INTEGER)"));
    q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS measurements (path TEXT PRIMARY KEY)"));

    int savedVersion = 0;
    if (q.exec(QStringLiteral("PRAGMA user_version")) && q.next())
        savedVersion = q.value(0).toInt();
    q.finish();
    if (savedVersion < kHeaderReaderVersion
            && q.exec(QStringLiteral("DELETE FROM skipped"))
            && q.exec(QStringLiteral("UPDATE files SET mtime = 0")))
        q.exec(QStringLiteral("PRAGMA user_version = %1").arg(kHeaderReaderVersion));
}

bool SessionStore::hasSession() const
{
    return m_ready && fileCount() > 0;
}

int SessionStore::fileCount() const
{
    if (!m_ready) return 0;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM files")) && q.next())
        return q.value(0).toInt();
    return 0;
}

int SessionStore::directoryCount() const
{
    return savedDirectories().size();
}

QString SessionStore::lastScanText() const
{
    if (!m_ready) return QString();
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT value FROM meta WHERE key='last_scan'"));
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString();
}

QStringList SessionStore::savedDirectories() const
{
    QStringList dirs;
    if (!m_ready) return dirs;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT path FROM scan_dirs ORDER BY path"))) {
        while (q.next())
            dirs.append(q.value(0).toString());
    }
    return dirs;
}

static MetadataEntry entryFromQuery(const QSqlQuery &q)
{
    MetadataEntry e;
    e.path               = q.value(0).toString();
    e.fileMtime          = q.value(1).toLongLong();
    e.fileSize           = q.value(2).toLongLong();
    e.frameType          = q.value(3).toString();
    e.file               = q.value(4).toString();
    e.target             = q.value(5).toString();
    e.startTimeUtc       = q.value(6).toString();
    e.endTimeUtc         = q.value(7).toString();
    e.exposureTimeS      = q.value(8).toDouble();
    e.numberOfSubs       = q.value(9).toInt();
    e.totalExposureTimeS = q.value(10).toDouble();
    e.telescope          = q.value(11).toString();
    e.cameraModel        = q.value(12).toString();
    e.sensorTemperatureC = q.value(13).toString();
    e.ra                 = q.value(14).toString();
    e.dec                = q.value(15).toString();
    e.latitude           = q.value(16).toString();
    e.longitude          = q.value(17).toString();
    e.binning            = q.value(18).toString();
    e.filterUsed         = q.value(19).toString();
    e.gain               = q.value(20).toString();
    e.focalLengthMm      = q.value(21).toString();
    e.apertureMm         = q.value(22).toString();
    e.focusPosition      = q.value(23).toString();
    e.imageType          = q.value(24).toString();
    e.stackingSoftware   = q.value(25).toString();
    e.rejected           = q.value(26).toInt() != 0;
    return e;
}

static const QString kSelectCols = QStringLiteral(
    "path, mtime, size, frameType, file, target, startTimeUtc, endTimeUtc, "
    "exposureTimeS, numberOfSubs, totalExposureTimeS, telescope, cameraModel, "
    "sensorTemperatureC, ra, dec, latitude, longitude, binning, filterUsed, gain, "
    "focalLengthMm, apertureMm, focusPosition, imageType, stackingSoftware, rejected");

QList<MetadataEntry> SessionStore::loadAll() const
{
    QList<MetadataEntry> out;
    if (!m_ready) return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT ") + kSelectCols + QStringLiteral(" FROM files"))) {
        while (q.next())
            out.append(entryFromQuery(q));
    }
    return out;
}

QHash<QString, MetadataEntry> SessionStore::loadByPath() const
{
    QHash<QString, MetadataEntry> out;
    if (!m_ready) return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT ") + kSelectCols + QStringLiteral(" FROM files"))) {
        out.reserve(1024);
        while (q.next()) {
            MetadataEntry e = entryFromQuery(q);
            out.insert(e.path, e);
        }
    }
    return out;
}

void SessionStore::writePhotos(const QList<MetadataEntry> &entries)
{
    QSqlQuery ins(m_db);
    ins.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO files (") + kSelectCols + QStringLiteral(") VALUES "
        "(:path, :mtime, :size, :frameType, :file, :target, :startTimeUtc, :endTimeUtc, "
        ":exposureTimeS, :numberOfSubs, :totalExposureTimeS, :telescope, :cameraModel, "
        ":sensorTemperatureC, :ra, :dec, :latitude, :longitude, :binning, :filterUsed, :gain, "
        ":focalLengthMm, :apertureMm, :focusPosition, :imageType, :stackingSoftware, :rejected)"));

    for (const MetadataEntry &e : entries) {
        ins.bindValue(QStringLiteral(":path"),               e.path);
        ins.bindValue(QStringLiteral(":mtime"),              e.fileMtime);
        ins.bindValue(QStringLiteral(":size"),               e.fileSize);
        ins.bindValue(QStringLiteral(":frameType"),          e.frameType);
        ins.bindValue(QStringLiteral(":file"),               e.file);
        ins.bindValue(QStringLiteral(":target"),             e.target);
        ins.bindValue(QStringLiteral(":startTimeUtc"),       e.startTimeUtc);
        ins.bindValue(QStringLiteral(":endTimeUtc"),         e.endTimeUtc);
        ins.bindValue(QStringLiteral(":exposureTimeS"),      e.exposureTimeS);
        ins.bindValue(QStringLiteral(":numberOfSubs"),       e.numberOfSubs);
        ins.bindValue(QStringLiteral(":totalExposureTimeS"), e.totalExposureTimeS);
        ins.bindValue(QStringLiteral(":telescope"),          e.telescope);
        ins.bindValue(QStringLiteral(":cameraModel"),        e.cameraModel);
        ins.bindValue(QStringLiteral(":sensorTemperatureC"), e.sensorTemperatureC);
        ins.bindValue(QStringLiteral(":ra"),                 e.ra);
        ins.bindValue(QStringLiteral(":dec"),                e.dec);
        ins.bindValue(QStringLiteral(":latitude"),           e.latitude);
        ins.bindValue(QStringLiteral(":longitude"),          e.longitude);
        ins.bindValue(QStringLiteral(":binning"),            e.binning);
        ins.bindValue(QStringLiteral(":filterUsed"),         e.filterUsed);
        ins.bindValue(QStringLiteral(":gain"),               e.gain);
        ins.bindValue(QStringLiteral(":focalLengthMm"),      e.focalLengthMm);
        ins.bindValue(QStringLiteral(":apertureMm"),         e.apertureMm);
        ins.bindValue(QStringLiteral(":focusPosition"),      e.focusPosition);
        ins.bindValue(QStringLiteral(":imageType"),          e.imageType);
        ins.bindValue(QStringLiteral(":stackingSoftware"),   e.stackingSoftware);
        ins.bindValue(QStringLiteral(":rejected"),           e.rejected ? 1 : 0);
        ins.exec();
    }
}

QHash<QString, SkippedFile> SessionStore::loadSkipped() const
{
    QHash<QString, SkippedFile> out;
    if (!m_ready) return out;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT path, mtime, size FROM skipped")))
        while (q.next())
            out.insert(q.value(0).toString(), { q.value(0).toString(), q.value(1).toLongLong(), q.value(2).toLongLong() });
    return out;
}

void SessionStore::writeSkipped(const QList<SkippedFile> &skipped)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO skipped (path, mtime, size) VALUES (:path, :mtime, :size)"));
    for (const SkippedFile &file : skipped) {
        q.bindValue(QStringLiteral(":path"), file.path);
        q.bindValue(QStringLiteral(":mtime"), file.mtime);
        q.bindValue(QStringLiteral(":size"), file.size);
        q.exec();
    }
}

void SessionStore::addPhotos(const QList<MetadataEntry> &entries, const QList<SkippedFile> &skipped)
{
    if (!m_ready) return;
    m_db.transaction();
    writePhotos(entries);
    writeSkipped(skipped);
    m_db.commit();
}

bool SessionStore::unfinished() const
{
    if (!m_ready) return false;
    QSqlQuery q(m_db);
    return q.exec(QStringLiteral("SELECT value FROM meta WHERE key='unfinished'")) && q.next() && q.value(0).toInt() != 0;
}

void SessionStore::setUnfinished(bool unfinished)
{
    if (!m_ready) return;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO meta (key, value) VALUES ('unfinished', :v)"));
    q.bindValue(QStringLiteral(":v"), unfinished ? 1 : 0);
    q.exec();
}

void SessionStore::syncScan(const QStringList &scannedRoots, const QList<MetadataEntry> &entries, const QList<SkippedFile> &skipped)
{
    if (!m_ready) return;

    m_db.transaction();

    struct Saved { qint64 mtime; qint64 size; bool rejected; };
    QHash<QString, Saved> saved;
    QSqlQuery all(m_db);
    if (all.exec(QStringLiteral("SELECT path, mtime, size, rejected FROM files")))
        while (all.next())
            saved.insert(all.value(0).toString(), { all.value(1).toLongLong(), all.value(2).toLongLong(), all.value(3).toInt() != 0 });

    QList<MetadataEntry> changedEntries;
    for (const MetadataEntry &e : entries) {
        const auto it = saved.constFind(e.path);
        if (it == saved.cend() || it->mtime != e.fileMtime || it->size != e.fileSize || it->rejected != e.rejected)
            changedEntries << e;
        if (it != saved.cend()) saved.erase(it);
    }

    const auto scanned = [&](const QString &path) {
        return std::any_of(scannedRoots.cbegin(), scannedRoots.cend(), [&](const QString &root) { return PathRules::isWithin(path, root); });
    };

    QSqlQuery gone(m_db);
    gone.prepare(QStringLiteral("DELETE FROM files WHERE path = :path"));
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
        if (!scanned(it.key())) continue;
        gone.bindValue(QStringLiteral(":path"), it.key());
        gone.exec();
    }
    writePhotos(changedEntries);

    QHash<QString, SkippedFile> before = loadSkipped();
    QList<SkippedFile> changedSkipped;
    for (const SkippedFile &file : skipped) {
        const auto it = before.constFind(file.path);
        if (it == before.cend() || it->mtime != file.mtime || it->size != file.size)
            changedSkipped << file;
        if (it != before.cend()) before.erase(it);
    }
    gone.prepare(QStringLiteral("DELETE FROM skipped WHERE path = :path"));
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (!scanned(it.key())) continue;
        gone.bindValue(QStringLiteral(":path"), it.key());
        gone.exec();
    }
    writeSkipped(changedSkipped);

    QSqlQuery meta(m_db);
    meta.prepare(QStringLiteral("INSERT OR REPLACE INTO meta (key, value) VALUES ('last_scan', :v)"));
    meta.bindValue(QStringLiteral(":v"), QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    meta.exec();

    m_db.commit();
    emit changed();
}

void SessionStore::setDirectories(const QStringList &dirs)
{
    if (!m_ready) return;
    m_db.transaction();
    QSqlQuery clear(m_db);
    clear.exec(QStringLiteral("DELETE FROM scan_dirs"));
    QSqlQuery ins(m_db);
    ins.prepare(QStringLiteral("INSERT OR REPLACE INTO scan_dirs (path) VALUES (:p)"));
    for (const QString &d : dirs) {
        ins.bindValue(QStringLiteral(":p"), d);
        ins.exec();
    }
    m_db.commit();
    emit changed();
}

void SessionStore::forgetPhotos(const QStringList &paths)
{
    if (!m_ready || paths.isEmpty()) return;
    m_db.transaction();
    QSqlQuery gone(m_db);
    gone.prepare(QStringLiteral("DELETE FROM files WHERE path = :path"));
    for (const QString &path : paths) {
        gone.bindValue(QStringLiteral(":path"), path);
        gone.exec();
    }
    m_db.commit();
    emit changed();
}

bool SessionStore::forgetOutside(const QStringList &folders)
{
    if (!m_ready) return false;
    int removed = 0;
    m_db.transaction();
    for (const QString &table : { QStringLiteral("files"), QStringLiteral("skipped"), QStringLiteral("measurements") }) {
        QStringList outside;
        QSqlQuery all(m_db);
        if (all.exec(QStringLiteral("SELECT path FROM ") + table)) {
            while (all.next()) {
                const QString path = all.value(0).toString();
                if (std::none_of(folders.cbegin(), folders.cend(), [&](const QString &folder) { return PathRules::isWithin(path, folder); }))
                    outside << path;
            }
        }
        QSqlQuery gone(m_db);
        gone.prepare(QStringLiteral("DELETE FROM %1 WHERE path = :path").arg(table));
        for (const QString &path : std::as_const(outside)) {
            gone.bindValue(QStringLiteral(":path"), path);
            gone.exec();
        }
        if (table == QLatin1String("files")) removed = int(outside.size());
    }
    m_db.commit();
    setDirectories(folders);
    return removed > 0;
}

QStringList SessionStore::measurementFiles() const
{
    QStringList files;
    if (!m_ready) return files;
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT path FROM measurements")))
        while (q.next())
            files << q.value(0).toString();
    files.sort();
    return files;
}

void SessionStore::setMeasurementFiles(const QStringList &files)
{
    if (!m_ready || files == measurementFiles()) return;
    m_db.transaction();
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("DELETE FROM measurements"));
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO measurements (path) VALUES (:path)"));
    for (const QString &file : files) {
        q.bindValue(QStringLiteral(":path"), file);
        q.exec();
    }
    m_db.commit();
}

void SessionStore::startFresh()
{
    if (!m_ready) return;
    m_db.transaction();
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("DELETE FROM files"));
    q.exec(QStringLiteral("DELETE FROM skipped"));
    q.exec(QStringLiteral("DELETE FROM measurements"));
    q.exec(QStringLiteral("DELETE FROM scan_dirs"));
    q.exec(QStringLiteral("DELETE FROM meta"));
    m_db.commit();
    emit changed();
    emit startedFresh();
}
