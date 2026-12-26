#pragma once
#include <QAtomicInt>
#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <functional>
#include <memory>

class PhotoIntake : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    looking READ looking NOTIFY stateChanged)
    Q_PROPERTY(bool    working READ working NOTIFY stateChanged)
    Q_PROPERTY(bool    settling READ settling NOTIFY stateChanged)
    Q_PROPERTY(bool    trashing READ trashing NOTIFY stateChanged)
    Q_PROPERTY(bool    checking READ checking NOTIFY checkingChanged)
    Q_PROPERTY(QString phase   READ phase   NOTIFY progressChanged)
    Q_PROPERTY(QString current READ current NOTIFY progressChanged)
    Q_PROPERTY(int     done    READ done    NOTIFY progressChanged)
    Q_PROPERTY(int     total   READ total   NOTIFY progressChanged)
    Q_PROPERTY(QVariantMap found  READ found  NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap result READ result NOTIFY stateChanged)

public:
    explicit PhotoIntake(QObject *parent = nullptr);
    ~PhotoIntake() override;

    bool looking() const { return m_looking; }
    bool checking() const { return m_checking; }
    bool working() const { return m_working; }
    bool settling() const { return m_settling; }
    bool trashing() const { return m_trashing; }
    QString phase() const { return m_phase; }
    QString current() const { return m_current; }
    int done() const { return m_done; }
    int total() const { return m_total; }
    QVariantMap found() const { return m_found; }
    QVariantMap result() const { return m_result; }

    Q_INVOKABLE static QString photosFolderIn(const QString &location);
    Q_INVOKABLE static QString jpegFolderFor(const QString &photosFolder);

    Q_INVOKABLE static QUrl folderUrl(const QString &path);

    Q_INVOKABLE void look(const QString &source, const QString &photosFolder);
    Q_INVOKABLE void start(const QString &source, const QString &photosFolder,
                           const QString &jpegs, bool sortForSiril, bool sortWhileCopying = false,
                           bool leaveUnfinished = false);
    Q_INVOKABLE void keepUp(const QString &source, const QString &photosFolder, bool sortWhileCopying,
                            const QString &choice = QStringLiteral("separate"));
    Q_INVOKABLE void trashJpegs(const QString &source = {});
    Q_INVOKABLE static QVariantMap waitingCopies(const QStringList &photosFolders);
    Q_INVOKABLE void settleCopies(const QString &photosFolder, bool trash);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void forget();

    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }

    using Progress = std::function<void(const QString &phase, const QString &file, int done, int total)>;
    static QString problemWith(const QString &source, const QString &photosFolder);
    static QVariantMap survey(const QString &source, const QString &photosFolder, const QAtomicInt &cancelled,
                              int restSeconds = 0);
    static QVariantMap run(const QString &source, const QString &photosFolder, const QString &jpegs,
                           bool sortForSiril, const QAtomicInt &cancelled, const Progress &progress,
                           bool sortWhileCopying = false, int restSeconds = 0);
    static bool sameStart(const QString &first, const QString &second);
    static bool sameContents(const QString &first, const QString &second, const QAtomicInt *cancelled = nullptr);
    static QString twinOf(const QString &file, const QString &wanted, const QAtomicInt *cancelled = nullptr);
    static bool settle(const QString &photosFolder, bool trash, const QAtomicInt *cancelled = nullptr);
    static QStringList leftJpegs(const QString &photosFolder, const QAtomicInt &cancelled);
    static QVariantMap trash(const QStringList &jpegs, const QString &photosFolder, const QAtomicInt &cancelled);
    static QString freeName(const QString &target);
    static bool copyWhole(const QString &source, const QString &target, const QAtomicInt *cancelled = nullptr);
    static bool moveFile(const QString &from, const QString &target, const QAtomicInt *cancelled = nullptr);
    static bool moveSafely(const QString &from, const QString &wanted, QString *landed = nullptr,
                           const QAtomicInt *cancelled = nullptr);

signals:
    void stateChanged();
    void checkingChanged();
    void progressChanged();
    void finished(const QVariantMap &result);
    void copiesSettled(bool worked, bool trash, const QString &folder, bool stopped);
    void jpegsTrashed(const QVariantMap &result);
    void reportProgress(const QString &phase, const QString &file, int done, int total);

private:
    using Stop = std::shared_ptr<QAtomicInt>;
    struct Job { Stop stop; QFuture<void> work; };
    Stop newStop();

    static QString telescopeProblem(const QString &photosFolder, const QString &telescope);
    void begin(const QString &source, const QString &photosFolder, const QString &jpegs, bool sortForSiril,
               bool sortWhileCopying, int restSeconds);

    QString m_telescope;
    bool m_looking = false;
    bool m_working = false;
    int  m_done = 0;
    int  m_total = 0;
    int  m_lookId = 0;
    bool m_checking = false;
    bool m_settling = false;
    bool m_trashing = false;
    QStringList m_leftJpegs;
    QString m_leftIn;
    QString m_phase;
    QString m_current;
    QVariantMap m_found;
    QVariantMap m_result;
    Stop m_stopLook, m_stopCheck, m_stopWork, m_stopSettle, m_stopTrash;
    QList<Job> m_jobs;
};
