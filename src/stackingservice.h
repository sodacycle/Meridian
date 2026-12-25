#ifndef STACKINGSERVICE_H
#define STACKINGSERVICE_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QAtomicInt>
#include <QFutureWatcher>
#include <memory>

struct StackResult {
    bool    ok = false;
    QString error;
    QString warning;
    QString outputPath;
    QString newFolder;
    int     framesUsed = 0;
    int     framesTotal = 0;
    int     framesSetAside = 0;
};

class StackingService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    stacking      READ isStacking    NOTIFY stackingChanged)
    Q_PROPERTY(int     progressDone  READ progressDone  NOTIFY progressChanged)
    Q_PROPERTY(int     progressTotal READ progressTotal NOTIFY progressChanged)
    Q_PROPERTY(QString phase         READ phase         NOTIFY progressChanged)
    Q_PROPERTY(QString resultPath    READ resultPath    NOTIFY resultChanged)
    Q_PROPERTY(int     framesUsed    READ framesUsed    NOTIFY resultChanged)
    Q_PROPERTY(int     framesTotal   READ framesTotal   NOTIFY resultChanged)
    Q_PROPERTY(int     framesSetAside READ framesSetAside NOTIFY resultChanged)
    Q_PROPERTY(QString lastError     READ lastError     NOTIFY resultChanged)
    Q_PROPERTY(QString lastWarning   READ lastWarning   NOTIFY resultChanged)
    Q_PROPERTY(bool    stopped       READ stopped       NOTIFY resultChanged)
    Q_PROPERTY(bool    searching     READ searching     NOTIFY searchingChanged)

public:
    explicit StackingService(QObject *parent = nullptr);
    ~StackingService() override;

    bool    isStacking() const    { return m_stacking; }
    int     progressDone() const  { return m_done; }
    int     progressTotal() const { return m_total; }
    QString phase() const         { return m_phase; }
    QString resultPath() const    { return m_resultPath; }
    int     framesUsed() const    { return m_framesUsed; }
    int     framesTotal() const   { return m_framesTotal; }
    int     framesSetAside() const { return m_framesSetAside; }
    QString lastError() const     { return m_lastError; }
    QString lastWarning() const   { return m_lastWarning; }
    bool    stopped() const       { return m_stopped; }
    bool    searching() const     { return m_search != nullptr; }

    Q_INVOKABLE void integrate(const QStringList &paths,
                               const QString &referencePath,
                               const QString &targetName,
                               bool align,
                               const QString &combineMethod,
                               const QString &outputMode,
                               bool autoBalance,
                               const QVariantMap &calibration,
                               const QVariantList &panelIds = QVariantList(),
                               bool mosaic = false,
                               const QVariantMap &options = QVariantMap());
    Q_INVOKABLE QStringList selectCalibrationFolder();
    Q_INVOKABLE QVariantMap  autoMatchCalibration(const QStringList &lightPaths,
                                                   const QStringList &library = QStringList());
    Q_INVOKABLE void searchCalibration(const QStringList &lightPaths, const QStringList &library);
    Q_INVOKABLE void stopSearch();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE static bool isColour(const QString &path);
    static QString resultName(const QString &object);

    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }

signals:
    void stackingChanged();
    void progressChanged();
    void resultChanged();
    void searchingChanged();
    void calibrationFound(const QVariantMap &found, bool stopped);
    void finished(bool ok, const QString &outputPath, const QString &error);

public slots:
    void reportProgress(int done, int total, const QString &phase);

private slots:
    void onFinished();

private:
    static QVariantMap matchCalibration(const QStringList &lightPaths, const QStringList &library, const QAtomicInt &stop);

    QString m_telescope;
    bool    m_stacking = false;
    bool    m_stopped = false;
    int     m_done = 0;
    int     m_total = 0;
    QString m_phase;
    QString m_resultPath;
    int     m_framesUsed = 0;
    int     m_framesTotal = 0;
    int     m_framesSetAside = 0;
    QString m_lastError;
    QString m_lastWarning;

    QAtomicInt m_cancel { 0 };
    std::shared_ptr<QAtomicInt> m_stopSearch;
    QFutureWatcher<QVariantMap> *m_search = nullptr;
    QFutureWatcher<StackResult> *m_watcher = nullptr;
};

#endif
