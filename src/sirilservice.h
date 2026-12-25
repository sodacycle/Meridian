#pragma once
#include <QAtomicInt>
#include <QDir>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

class SirilService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    available  READ available  NOTIFY programChanged)
    Q_PROPERTY(QString program    READ program    NOTIFY programChanged)
    Q_PROPERTY(bool    running    READ running    NOTIFY runningChanged)
    Q_PROPERTY(double  progress   READ progress   NOTIFY progressChanged)
    Q_PROPERTY(int     step       READ step       NOTIFY progressChanged)
    Q_PROPERTY(int     steps      READ steps      NOTIFY progressChanged)
    Q_PROPERTY(QString resultPath READ resultPath NOTIFY resultChanged)
    Q_PROPERTY(QString lastError  READ lastError  NOTIFY resultChanged)
    Q_PROPERTY(bool    cleaning   READ cleaning   NOTIFY cleaningChanged)
    Q_PROPERTY(bool    opening    READ opening    NOTIFY openingChanged)
    Q_PROPERTY(int     openDone   READ openDone   NOTIFY openingChanged)
    Q_PROPERTY(int     openTotal  READ openTotal  NOTIFY openingChanged)
    Q_PROPERTY(QString openError  READ openError  NOTIFY openingChanged)
    Q_PROPERTY(QString openFolder READ openFolder NOTIFY openingChanged)
    Q_PROPERTY(int     framesUsed READ framesUsed NOTIFY resultChanged)

public:
    struct Command { QString program; QStringList before; };

    explicit SirilService(QObject *parent = nullptr);
    ~SirilService() override;

    bool    available() const  { return !m_command.program.isEmpty(); }
    QString program() const    { return m_command.program; }
    bool    running() const    { return m_running; }
    double  progress() const   { return m_progress; }
    int     step() const       { return m_step; }
    int     steps() const      { return m_steps; }
    QString resultPath() const { return m_resultPath; }
    QString lastError() const  { return m_lastError; }
    int     framesUsed() const { return m_framesUsed; }
    bool    cleaning() const   { return m_cleaning > 0; }
    bool    opening() const    { return m_opening; }
    int     openDone() const   { return m_openDone; }
    int     openTotal() const  { return m_openTotal; }
    QString openError() const  { return m_openError; }
    QString openFolder() const { return m_openFolder; }

    Q_INVOKABLE void look();
    Q_INVOKABLE void chooseProgram();
    Q_INVOKABLE bool setProgram(const QString &path);
    Q_INVOKABLE void start(const QStringList &lights, const QStringList &darks, const QStringList &flats,
                           const QStringList &bias, const QString &objectName, bool colour, bool mosaic = false);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void openFiles(const QStringList &photos, const QString &objectName);
    Q_INVOKABLE void stopOpening();

    static QString script(bool colour, bool darks, bool flats, bool bias, bool mosaic = false, bool overlaps = true,
                          const QStringList &ready = {});
    static Command findProgram(const QString &chosen);
    static Command findWindow(const QString &chosen);
    static QByteArray sequenceFile(const QString &name, int photos);

    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }

signals:
    void programChanged();
    void runningChanged();
    void progressChanged();
    void resultChanged();
    void openingChanged();
    void cleaningChanged();
    void opened(bool ok);
    void finished(bool ok, const QString &path, const QString &error);

private:
    QString m_telescope;
    void readOutput();
    void run();
    void endOpening(const QString &error, const QString &file = QString());
    bool launch(const QString &file);
    void end(const QString &error, const QString &path = QString());
    void clean(std::unique_ptr<QTemporaryDir> work, const QString &folder, const std::function<void()> &then);
    QString processFolder(const QDir &home);
    void leaveNoFolders();

    Command  m_command;
    QProcess m_process;
    std::unique_ptr<QTemporaryDir> m_work;
    QStringList m_madeFolders;
    QTimer   m_patience;
    QList<qint64> m_family;
    qint64   m_group = 0;
    bool     m_ending = false;
    int      m_cleaning = 0;
    QString  m_wanted;
    QString  m_said;
    QByteArray m_buffer;
    bool     m_running = false;
    bool     m_cancelled = false;
    bool     m_scriptDone = false;
    bool     m_scriptFailed = false;
    bool     m_noStarMaps = false;
    double   m_progress = 0;
    int      m_step = 0;
    int      m_steps = 0;
    int      m_framesUsed = 0;
    bool     m_opening = false;
    int      m_openDone = 0;
    int      m_openTotal = 0;
    QString  m_openError;
    QString  m_openFolder;
    QAtomicInt m_stop { 0 };
    QAtomicInt m_stopOpening { 0 };
    QFutureWatcher<QString> m_ready;
    QFutureWatcher<QString> m_copied;
    QString  m_resultPath;
    QString  m_lastError;
};
