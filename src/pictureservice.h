#pragma once
#include <QAtomicInt>
#include <QFuture>
#include <QList>
#include <QObject>
#include <QString>
#include <memory>

class PictureService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    saving    READ saving    NOTIFY changed)
    Q_PROPERTY(bool    stopped   READ stopped   NOTIFY changed)
    Q_PROPERTY(QString savedPath READ savedPath NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)

public:
    explicit PictureService(QObject *parent = nullptr);
    ~PictureService() override;

    bool    saving() const    { return m_state != nullptr; }
    bool    stopped() const   { return m_stopped; }
    QString savedPath() const { return m_savedPath; }
    QString lastError() const { return m_lastError; }

    void setTelescope(const QString &mountPath) { m_telescope = mountPath; }

    Q_INVOKABLE void chooseAndSave(const QString &photo, const QString &look);
    Q_INVOKABLE void save(const QString &photo, const QString &look, const QString &target);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void showSaved();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void forget();
    Q_INVOKABLE double suitedStretch(const QString &photo) const;

signals:
    void changed();
    void finished(bool ok, const QString &path, const QString &error);

private:
    using State = std::shared_ptr<QAtomicInt>;
    struct Job { State state; QFuture<QString> work; };
    void end(const QString &error);

    QString m_telescope;
    QString m_target;
    QString m_savedPath;
    QString m_lastError;
    State m_state;
    QList<Job> m_jobs;
    bool m_stopped = false;
};
