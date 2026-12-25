#ifndef FILEORGANIZER_H
#define FILEORGANIZER_H

#include "pathrules.h"
#include <QObject>
#include <QString>
#include <QStringList>
#include <QAtomicInt>
#include <QVariantMap>
#include <functional>

class FileOrganizer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(int progressCurrent READ progressCurrent NOTIFY progressChanged)
    Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY progressChanged)

public:
    explicit FileOrganizer(QObject *parent = nullptr);
    ~FileOrganizer() override;

    bool isRunning() const;
    int progressCurrent() const;
    int progressTotal() const;
    QString statusText() const;

    Q_INVOKABLE void organizeStacked(const QStringList &dirPaths);
    Q_INVOKABLE void scanJpg(const QStringList &dirPaths);
    Q_INVOKABLE void removeJpg(const QStringList &dirPaths);
    Q_INVOKABLE void sirilPrep(const QStringList &dirPaths);
    Q_INVOKABLE void removeEmptyFolders(const QStringList &dirPaths);
    Q_INVOKABLE bool onTelescope(const QString &path) const { return PathRules::inside(path, m_telescope); }
    Q_INVOKABLE bool deleteFile(const QString &filePath);
    Q_INVOKABLE QString rejectFile(const QString &filePath);
    Q_INVOKABLE bool writeSidecar(const QString &fitsPath, bool rejected);
    Q_INVOKABLE void markPhotos(const QStringList &reject, const QStringList &unreject);
    Q_INVOKABLE void moveRejected(const QStringList &paths);
    Q_INVOKABLE void cancel();

    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }

signals:
    void operationCompleted(const QVariantMap &result);
    void operationError(const QString &error);
    void fileProcessed(const QString &message);
    void photosMarked(const QStringList &rejected, const QStringList &unrejected, bool cancelled);
    void rejectedMoved(const QStringList &moved, const QStringList &left, bool cancelled);
    void runningChanged();
    void progressChanged();

private:
    void launch(const std::function<QVariantMap()> &work, const std::function<void(const QVariantMap &)> &tell);
    void launchTool(const QStringList &folders, const std::function<QVariantMap(const QStringList &)> &work);
    void report(int current, int total, const QString &text);
    bool stopped() const { return m_canceled.loadRelaxed(); }
    QStringList changeable(const QStringList &folders);
    QString moveToRejected(const QString &filePath, const QAtomicInt *cancelled);
    static QString withFailures(const QString &message, int failed);
    QString m_telescope;
    void findStackedFiles(const QString &dir, QStringList &list);
    void findJpgFiles(const QString &dir, QStringList &list);
    void findFitsFiles(const QString &dir, QStringList &list);
    void removeEmptyRecursive(const QString &folder, const QString &rootPath, int &deletedCount);

    QAtomicInt m_canceled;
    bool m_running = false;
    int m_progressCurrent = 0;
    int m_progressTotal = 0;
    QString m_statusText;
};

#endif
