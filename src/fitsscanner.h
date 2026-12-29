#ifndef FITSCANNER_H
#define FITSCANNER_H

#include <QObject>
#include <QTimer>
#include <QString>
#include <QList>
#include <QStringList>
#include <QVariantMap>
#include <QAtomicInt>
#include <QHash>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QSet>
#include <optional>
#include <utility>

class SessionStore;

struct MetadataEntry {
    QString frameType;
    QString file;
    QString path;
    QString target;
    QString startTimeUtc;
    QString endTimeUtc;
    double exposureTimeS = 0;
    int numberOfSubs = 1;
    double totalExposureTimeS = 0;
    QString telescope;
    QString cameraModel;
    QString sensorTemperatureC;
    QString ra;
    QString dec;
    QString latitude;
    QString longitude;
    QString binning;
    QString filterUsed;
    QString gain;
    QString focalLengthMm;
    QString apertureMm;
    QString focusPosition;
    QString imageType;
    QString stackingSoftware;
    bool    rejected = false;
    qint64  fileMtime = 0;
    qint64  fileSize = 0;

    QVariantMap toVariantMap() const;
};

struct SkippedFile {
    QString path;
    qint64  mtime = 0;
    qint64  size = 0;
};

struct TargetSummaryEntry {
    QString target;
    int fitsCount = 0;
    int filesWithExposure = 0;
    double totalIntegrationTimeS = 0;

    QVariantMap toVariantMap() const;
};

struct CalibrationSummaryEntry {
    QString frameType;
    double exposureTimeS = 0;
    QString gain;
    QString binning;
    QString sensorTempC;
    int count = 0;
    QString mostRecent;

    QVariantMap toVariantMap() const;
};

struct ScanLists {
    QVariantList metadata;
    QVariantList targets;
    QVariantList calibration;
};

struct ScanResult {
    QList<MetadataEntry> metadataList;
    QList<SkippedFile> skipped;
    QStringList damaged;
    QStringList measurements;
    QList<TargetSummaryEntry> targetSummary;
    QList<CalibrationSummaryEntry> calibrationSummary;
    ScanLists lists;
    bool canceled = false;
};

class FitsScanner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(int filesProcessed READ filesProcessed NOTIFY progressChanged)
    Q_PROPERTY(int filesTotal READ filesTotal NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY progressChanged)
    Q_PROPERTY(QString currentFile READ currentFile NOTIFY progressChanged)
    Q_PROPERTY(QStringList directories READ directories NOTIFY directoriesChanged)
    Q_PROPERTY(QString currentScanDirectory READ currentScanDirectory NOTIFY currentScanDirectoryChanged)

    struct FrameTypeResult {
        QString frameType;
        QString method;
    };

public:
    explicit FitsScanner(QObject *parent = nullptr);
    ~FitsScanner() override;

    bool isRunning() const;
    int filesProcessed() const;
    int filesTotal() const;
    QString statusText() const;
    QString currentFile() const;
    QStringList directories() const;
    QString currentScanDirectory() const;
    QStringList measurementFiles() const;

    Q_INVOKABLE QString selectDirectory();
    Q_INVOKABLE void addDirectory(const QString &path);
    Q_INVOKABLE void removeDirectory(int index);
    Q_INVOKABLE void clearDirectories();
    Q_INVOKABLE void forgetPhotos(const QStringList &paths);
    Q_INVOKABLE void scanDirectories();
    Q_INVOKABLE void scanDirectory(const QString &dirPath);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE QStringList listFitsFiles() const;
    Q_INVOKABLE QStringList listFitsInDir(const QString &dir) const;

    void setSessionStore(SessionStore *store);
    Q_INVOKABLE void loadSession();

    static bool metadataIndicatesStacking(const QHash<QString, QVariant> &header);
    static QString anyField(const QHash<QString, QVariant> &header,
                            const QStringList &keys,
                            const QString &fallback = "Unknown");
    static QString formatHMS(double totalSeconds);
    static FrameTypeResult detectFrameType(const QHash<QString, QVariant> &header,
                                           const QString &filename);
    static QString extractTargetFromFilename(const QString &filename);
    static QString classifyCatalog(const QString &targetName);

signals:
    void scanCompleted(const QVariantList &metadataList,
                       const QVariantList &targetSummary,
                       const QVariantList &calibrationSummary);
    void photosForgotten(const QVariantList &metadata, const QVariantList &targets, const QVariantList &calibration);
    void partialScanCompleted(const QVariantList &metadataList,
                              const QVariantList &targetSummary,
                              const QVariantList &calibrationSummary);
    void scanError(const QString &error);
    void photosDamaged(const QStringList &paths);
    void photosReady(int count, bool complete);
    void runningChanged();
    void progressChanged();
    void directoriesChanged();
    void currentScanDirectoryChanged();
    void measurementFilesChanged();

private:
    void keepMeasurements(const ScanResult &result, const QStringList &readFolders);
    void showMeasurements(const QStringList &files, bool always = false);
    void forgetRemoved();
    void showWithoutGone();
    QStringList m_gone;
    QTimer m_goneTimer;
    void showSaved();
    bool m_forgetLater = false;
    ScanResult aggregateEntries(const QList<MetadataEntry> &entries) const;
    struct PhotoFile {
        QString path;
        qint64  mtime = 0;
        qint64  size = 0;
        bool    rejected = false;
        bool    read = false;
        bool    damaged = false;
        std::pair<quint64, quint64> place;
        std::optional<MetadataEntry> entry;
    };

    void scan(const QStringList &paths);
    ScanResult readFolders(const QStringList &paths);
    void listPhotos(const QString &dir, QList<PhotoFile> &files, QSet<QString> &seen, QSet<QString> &linked, QStringList &measurements);
    static bool leadsRound(const QFileInfo &folder, const QString &dir, QSet<QString> &linked);
    void showProgress(int done, int total, const QString &file);
    void keepProgress(const QList<MetadataEntry> &entries, const QList<SkippedFile> &skipped);
    static QString plainTarget(const QString &name);
    static std::optional<MetadataEntry> guessFromName(const PhotoFile &file);
    static std::optional<MetadataEntry> readPhoto(PhotoFile &file);
    void sortByPlaceOnDisk(QList<PhotoFile *> &files);
    static ScanLists toLists(const ScanResult &result);
    void collectFitsFiles(const QString &dir, QSet<QString> &linked, QStringList &out) const;
    void onScanFinished(QFutureWatcher<ScanResult> *watcher);

    QAtomicInt m_canceled;
    bool m_running = false;
    int m_filesProcessed = 0;
    int m_filesTotal = 0;
    QString m_statusText;
    QString m_currentFile;
    QStringList m_directories;
    QString m_currentScanDirectory;

    SessionStore *m_store = nullptr;
    QHash<QString, MetadataEntry> m_known;
    QHash<QString, SkippedFile> m_knownSkipped;
    QStringList m_lastScanRoots;
    QStringList m_measurements;
};

#endif
