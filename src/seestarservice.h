#pragma once
#include <QFutureWatcher>
#include <QObject>
#include <QTimer>
#include <QString>

class SeestarService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    connected  READ connected  NOTIFY connectedChanged)
    Q_PROPERTY(QString mountPath  READ mountPath  NOTIFY connectedChanged)
    Q_PROPERTY(bool    hasMyWorks READ hasMyWorks NOTIFY connectedChanged)
    Q_PROPERTY(qint64  freeBytes  READ freeBytes  NOTIFY freeBytesChanged)

public:
    explicit SeestarService(QObject *parent = nullptr) : SeestarService(QString(), parent) {}
    explicit SeestarService(const QString &folder, QObject *parent = nullptr);

    bool    connected()  const { return m_state.connected; }
    QString mountPath()  const { return m_state.mountPath; }
    bool    hasMyWorks() const { return m_state.hasMyWorks; }
    qint64  freeBytes()  const { return m_state.freeBytes; }

    Q_INVOKABLE static bool folderAway(const QString &folder);
    static bool isTelescope(const QString &volumeName, const QString &device);
    static QString networkFolderIn(const QStringList &places);
    static bool copyReplacing(const QString &source, const QString &target);

signals:
    void connectedChanged();
    void freeBytesChanged();

private:
    struct State {
        bool    connected  = false;
        bool    hasMyWorks = false;
        qint64  freeBytes  = 0;
        QString mountPath;
    };

    static State lookForTelescope(const QString &folder);
    void poll();
    void apply(const State &state);

    QTimer m_timer;
    QFutureWatcher<State> m_watcher;
    State  m_state;
    const QString m_folder;
};
