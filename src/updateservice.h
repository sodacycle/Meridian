#pragma once

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>
#include <memory>

class QLockFile;
class QNetworkReply;

class UpdateService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool hold READ hold WRITE setHold NOTIFY holdChanged)
    Q_PROPERTY(bool installs READ installs NOTIFY stateChanged)
    Q_PROPERTY(bool byInstaller READ byInstaller CONSTANT)
    Q_PROPERTY(QString current READ current CONSTANT)
    Q_PROPERTY(QString version READ version NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(double bytes READ bytes NOTIFY stateChanged)
    Q_PROPERTY(double received READ received NOTIFY receivedChanged)

public:
    struct Setup {
        QString current;
        QUrl    releases;
        QString downloads;
        QString page;
        QString program;
        QString fileName;
        QString busyFolder;
        int     quietMs = 3000;
        QString ending = QStringLiteral(".AppImage");
        QString installerFolder = {};
    };
    struct Release {
        QVersionNumber version;
        QString tag;
        QUrl    file;
        QString sha256;
        qint64  bytes = 0;
    };

    explicit UpdateService(QObject *parent = nullptr);
    explicit UpdateService(const Setup &setup, QObject *parent = nullptr);
    ~UpdateService() override;

    static Setup ownSetup();
    static QVersionNumber versionOf(const QString &tag);
    static QVersionNumber saidVersion(const QByteArray &output);
    static bool isBig(const QVersionNumber &from, const QVersionNumber &to);
    static Release newest(const QByteArray &list, const Setup &setup);
    static bool isWanted(const QString &name, const QString &wanted, const QVersionNumber &version);
    static QString installedProgram(const QString &place, const QString &running);

    QString mode() const { return m_mode; }
    void setMode(const QString &mode);
    QString state() const { return m_state; }
    bool busy() const;
    bool hold() const { return m_hold; }
    void setHold(bool hold);
    bool installs() const;
    bool byInstaller() const { return !m_setup.installerFolder.isEmpty(); }
    QString current() const { return m_setup.current; }
    QString version() const { return m_release.version.toString(); }
    QString error() const { return m_error; }
    double bytes() const { return double(m_release.bytes); }
    double received() const { return double(m_received); }

    Q_INVOKABLE void lookAtLaunch();
    Q_INVOKABLE void look();
    Q_INVOKABLE void install();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void skip();
    Q_INVOKABLE void restart();
    Q_INVOKABLE bool takeResume();
    Q_INVOKABLE void openPage() const;

    void settle();

    struct Relauncher {
        ~Relauncher();
        QString program;
    };
    void setRelauncher(Relauncher *relauncher) { m_relauncher = relauncher; }

signals:
    void modeChanged();
    void holdChanged();
    void stateChanged();
    void receivedChanged();
    void offered();

private:
    void ask(bool byHand);
    void answer(QNetworkReply *reply, bool byHand);
    void setState(const QString &state, const QString &error = {});
    void take(QNetworkReply *reply);
    void downloaded(QNetworkReply *reply);
    void fetch();
    void check();
    void pause();
    bool held() const { return m_hold || m_othersWork; }
    bool othersWork() const;
    void changeHold(bool hold, bool othersWork);
    void tryOut();
    void triedOut(bool starts);
    void putInPlace();
    void runInstaller();
    bool alreadyHere() const;
    QString target() const;
    void dropDownload();
    void endTrial();
    void fail(const QString &error);
    bool replacedMeanwhile() const;
    QString offlineText() const;

    Setup   m_setup;
    QDateTime m_written;
    qint64  m_size = 0;
    QString m_mode;
    QString m_state;
    QString m_error;
    Release m_release;
    qint64  m_received = 0;
    qint64  m_from = 0;
    Relauncher *m_relauncher = nullptr;

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    QCryptographicHash m_hash;
    std::unique_ptr<QLockFile> m_lock;
    std::unique_ptr<QLockFile> m_working;
    std::unique_ptr<QProcess> m_trial;
    QTimer m_patience;
    QTimer m_quiet;
    QTimer m_watch;
    bool   m_hold = false;
    bool   m_othersWork = false;
};
