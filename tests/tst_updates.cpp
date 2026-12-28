#include "updateservice.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

namespace {
constexpr int kPatience = 30000;
const QString kGeneral = QStringLiteral("Meridian-x86_64.AppImage");
const QString kCachy   = QStringLiteral("Meridian-CachyOS-x86_64.AppImage");

class PretendGitHub : public QTcpServer
{
public:
    struct Page { QByteArray body; int status = 200; QByteArray extra; int claims = -1; int pause = 0; bool ranges = false; };
    QHash<QByteArray, Page> pages;
    QList<QByteArray> asked;
    QList<int> starts;
    QByteArray lastRequest;

    PretendGitHub()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                socket->setProperty("head", socket->property("head").toByteArray() + socket->readAll());
                const QByteArray head = socket->property("head").toByteArray();
                if (!head.contains("\r\n\r\n")) return;
                lastRequest = head;
                socket->setProperty("head", QByteArray());
                const QByteArray path = head.split(' ').value(1);
                asked << path;
                Page page = pages.value(path, Page { "gone", 404, {}, -1, 0 });
                const qsizetype range = head.toLower().indexOf("\r\nrange: bytes=");
                const int from = range < 0 ? 0 : head.mid(range + 15, head.indexOf('-', range) - range - 15).toInt();
                starts << from;
                if (from > 0 && page.ranges) {
                    page.extra += "Content-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(page.body.size() - 1) + '/' + QByteArray::number(page.body.size()) + "\r\n";
                    page.body.remove(0, from);
                    page.status = 206;
                }
                socket->write("HTTP/1.1 " + QByteArray::number(page.status) + " X\r\nConnection: close\r\nContent-Length: "
                              + QByteArray::number(page.claims < 0 ? page.body.size() : page.claims) + "\r\n" + page.extra + "\r\n");
                if (page.pause == 0) {
                    socket->write(page.body);
                    socket->disconnectFromHost();
                    return;
                }
                socket->setProperty("at", 0);
                auto *timer = new QTimer(socket);
                connect(timer, &QTimer::timeout, socket, [socket, page] {
                    const int at = socket->property("at").toInt();
                    socket->write(page.body.mid(at, 1000));
                    socket->setProperty("at", at + 1000);
                    if (at + 1000 >= page.body.size()) socket->disconnectFromHost();
                });
                timer->start(page.pause);
            });
        });
    }
    QString address() const { return QStringLiteral("http://127.0.0.1:%1").arg(serverPort()); }
};

QByteArray sumOf(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex(); }
}

class TestUpdates : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    std::unique_ptr<PretendGitHub> m_hub;

    UpdateService::Setup setup(const QString &program = {}, const QString &fileName = kGeneral, const QString &current = "1.1.1") const
    {
        return { current, QUrl(m_hub->address() + "/list"), m_hub->address() + "/download/", "https://example.org/releases", program, fileName };
    }
    QJsonObject release(const QString &tag, const QByteArray &data = "x", const QStringList &names = { kGeneral, kCachy }) const
    {
        QJsonArray files;
        for (const QString &name : names)
            files << QJsonObject { { "name", name }, { "size", data.size() }, { "digest", "sha256:" + QString::fromLatin1(sumOf(data)) },
                                   { "browser_download_url", m_hub->address() + "/download/" + tag + "/" + name } };
        return { { "tag_name", tag }, { "draft", false }, { "prerelease", false }, { "assets", files } };
    }
    void publish(const QJsonArray &releases) { m_hub->pages["/list"] = { QJsonDocument(releases).toJson() }; }
    static QByteArray script(const QByteArray &body) { return "#!/bin/sh\n" + body + "\n" + QByteArray(40000, '#') + "\n"; }
    QByteArray program(const QString &version) const { return script("[ \"$1\" = --check ] && echo 'Meridian " + version.toUtf8() + "'"); }
    static QByteArray read(const QString &path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }
    static void write(const QString &path, const QByteArray &data)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
        file.close();
        QVERIFY(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup));
    }
    static QStringList filesIn(const QTemporaryDir &dir) { return QDir(dir.path()).entryList(QDir::Files | QDir::Hidden, QDir::Name); }

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_updates");
        QCoreApplication::setApplicationVersion("1.1.1");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    }
    void init()
    {
        QSettings().clear();
        m_hub = std::make_unique<PretendGitHub>();
        QVERIFY(m_hub->isListening());
    }

    void versions_data()
    {
        QTest::addColumn<QString>("tag");
        QTest::addColumn<QString>("version");
        QTest::newRow("three") << "1.1.2" << "1.1.2";
        QTest::newRow("two") << "1.2" << "1.2.0";
        QTest::newRow("v") << "v2.0.1" << "2.0.1";
        QTest::newRow("large") << "1.10.0" << "1.10.0";
        QTest::newRow("letter") << "1.03a" << "";
        QTest::newRow("four") << "1.0.3.1" << "";
        QTest::newRow("one") << "3" << "";
        QTest::newRow("beta") << "1.2-beta" << "";
        QTest::newRow("words") << "latest" << "";
        QTest::newRow("huge") << "99999999999.1" << "";
        QTest::newRow("line") << "1.2\n" << "1.2.0";
        QTest::newRow("empty") << "" << "";
    }
    void versions()
    {
        QFETCH(QString, tag);
        QFETCH(QString, version);
        QCOMPARE(UpdateService::versionOf(tag.trimmed()).toString(), version);
    }

    void bigOnes()
    {
        const auto big = [](const char *a, const char *b) { return UpdateService::isBig(UpdateService::versionOf(a), UpdateService::versionOf(b)); };
        QVERIFY(big("1.1.1", "1.2") && big("1.1.1", "2.0") && big("1.1.1", "1.2.3") && big("1.9.9", "1.10"));
        QVERIFY(!big("1.1.1", "1.1.2") && !big("1.1", "1.1.9") && !big("1.2", "1.1.9") && !big("2.0", "1.9"));
    }

    void picksTheNewest()
    {
        QJsonObject draft = release("3.0"), trial = release("2.9");
        draft["draft"] = true;
        trial["prerelease"] = true;
        const QJsonArray list { release("1.0.3.1"), release("1.9.1"), release("1.10"), draft, trial, release("4.0a"), release("1.2"), release("5.0", "x", { "source.zip" }) };
        const auto found = UpdateService::newest(QJsonDocument(list).toJson(), setup());
        QCOMPARE(found.tag, QString("1.10"));
        QVERIFY(found.file.toString().endsWith("/1.10/" + kGeneral));
        QVERIFY(UpdateService::newest(QJsonDocument(list).toJson(), setup({}, kCachy)).file.toString().endsWith("/1.10/" + kCachy));
        QVERIFY(!UpdateService::newest(QJsonDocument(list).toJson(), setup({}, "Meridian-Ubuntu-x86_64.AppImage")).file.isValid());
        for (const QByteArray &nonsense : { QByteArray(), QByteArray("{}"), QByteArray("[1,null,\"a\",{}]"), QByteArray("[{\"tag_name\":\"9.0\"}]"), QByteArray("[{") })
            QVERIFY(UpdateService::newest(nonsense, setup()).version.isNull());
    }

    void onlyTrustsItsOwnFiles()
    {
        for (const auto &change : QList<QPair<QString, QJsonValue>> { { "digest", QJsonValue() }, { "digest", "md5:12" }, { "size", 0 },
                                                                     { "browser_download_url", "https://example.org/" + kGeneral } }) {
            QJsonObject one = release("1.2");
            QJsonArray files = one["assets"].toArray();
            QJsonObject file = files[0].toObject();
            file[change.first] = change.second;
            files[0] = file;
            one["assets"] = files;
            const auto found = UpdateService::newest(QJsonDocument(QJsonArray { one }).toJson(), setup());
            QCOMPARE(found.tag, QString("1.2"));
            QVERIFY(!found.file.isValid());
        }
    }

    void asksAtLaunch_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QString>("skipped");
        QTest::addColumn<QString>("tag");
        QTest::addColumn<bool>("offered");
        QTest::newRow("all, small") << "all" << "" << "1.1.2" << true;
        QTest::newRow("all, big") << "all" << "" << "1.2" << true;
        QTest::newRow("all, same") << "all" << "" << "1.1.1" << false;
        QTest::newRow("all, older") << "all" << "" << "1.1.0" << false;
        QTest::newRow("big, small") << "big" << "" << "1.1.9" << false;
        QTest::newRow("big, big") << "big" << "" << "1.2.3" << true;
        QTest::newRow("big, huge") << "big" << "" << "2.0" << true;
        QTest::newRow("skipped") << "all" << "1.1.2" << "1.1.2" << false;
        QTest::newRow("after the skipped one") << "all" << "1.1.2" << "1.1.3" << true;
        QTest::newRow("nonsense setting") << "maybe" << "x" << "1.1.2" << true;
    }
    void asksAtLaunch()
    {
        QFETCH(QString, mode);
        QFETCH(QString, skipped);
        QFETCH(QString, tag);
        QFETCH(bool, offered);
        QSettings().setValue("updates/mode", mode);
        QSettings().setValue("updates/skipped", skipped);
        publish({ release(tag) });
        UpdateService service(setup());
        QSignalSpy offer(&service, &UpdateService::offered);
        service.lookAtLaunch();
        QTRY_COMPARE_WITH_TIMEOUT(m_hub->asked.size(), 1, kPatience);
        if (offered) QTRY_COMPARE_WITH_TIMEOUT(offer.size(), 1, kPatience);
        else QTest::qWait(150);
        QCOMPARE(offer.size(), offered ? 1 : 0);
        QCOMPARE(service.state(), QString(offered ? "available" : ""));
        QVERIFY(m_hub->lastRequest.toLower().contains("user-agent: meridian/1.1.1 "));
        const bool newer = UpdateService::versionOf(tag) > UpdateService::versionOf("1.1.1");
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString(newer ? "available" : "none"), kPatience);
    }

    void offMeansOff()
    {
        publish({ release("9.0") });
        UpdateService service(setup());
        service.setMode("off");
        service.lookAtLaunch();
        QTest::qWait(200);
        QVERIFY(m_hub->asked.isEmpty());
        QCOMPARE(UpdateService(setup()).mode(), QString("off"));
        service.setMode("sometimes");
        QCOMPARE(service.mode(), QString("off"));
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.skip();
        QCOMPARE(service.state(), QString());
        QCOMPARE(QSettings().value("updates/skipped").toString(), QString("9.0.0"));
    }

    void turnedOffWhileAsking()
    {
        publish({ release("9.0") });
        UpdateService service(setup());
        service.lookAtLaunch();
        service.setMode("off");
        QTRY_COMPARE_WITH_TIMEOUT(m_hub->asked.size(), 1, kPatience);
        QTest::qWait(150);
        QCOMPARE(service.state(), QString());
    }

    void withoutInternet()
    {
        UpdateService service(setup());
        QSignalSpy changed(&service, &UpdateService::stateChanged);
        for (int kind = 0; kind < 4; ++kind) {
            if (kind == 1) m_hub->pages["/list"] = { "<html>sign in to this wifi</html>" };
            if (kind == 2) m_hub->pages["/list"] = { "{\"message\":\"API rate limit exceeded\"}", 403 };
            if (kind == 3) m_hub->close();
            changed.clear();
            service.lookAtLaunch();
            QTest::qWait(200);
            QCOMPARE(changed.size(), 0);
            service.look();
            QCOMPARE(service.state(), QString("looking"));
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("failed"), kPatience);
            QVERIFY(!service.error().isEmpty());
        }
    }

    void lookingStops()
    {
        publish({ release("9.0") });
        m_hub->pages["/list"].body += QByteArray(200000, ' ');
        m_hub->pages["/list"].pause = 20;
        UpdateService service(setup());
        service.lookAtLaunch();
        service.look();
        service.look();
        QTest::qWait(60);
        QCOMPARE(service.state(), QString("looking"));
        service.stop();
        QCOMPARE(service.state(), QString());
        QTest::qWait(150);
        QCOMPARE(service.state(), QString());
    }

    void installs_data()
    {
        QTest::addColumn<QString>("fileName");
        QTest::addColumn<bool>("elsewhere");
        QTest::newRow("general") << kGeneral << false;
        QTest::newRow("cachyos") << kCachy << true;
    }
    void installs()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QFETCH(QString, fileName);
        QFETCH(bool, elsewhere);
        QTemporaryDir dir;
        const QString mine = dir.filePath("My Meridian é.AppImage");
        const QByteArray old = "old one", fresh = program("1.1.2");
        write(mine, old);
        publish({ release("1.1.2", fresh) });
        const QByteArray path = "/download/1.1.2/" + fileName.toUtf8();
        if (elsewhere) {
            m_hub->pages[path] = { "", 302, "Location: " + m_hub->address().toUtf8() + "/storage\r\n" };
            m_hub->pages["/storage"] = { fresh };
        } else {
            m_hub->pages[path] = { fresh };
        }
        UpdateService service(setup(mine, fileName));
        QSignalSpy progress(&service, &UpdateService::receivedChanged);
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        QVERIFY(service.installs());
        QCOMPARE(service.version(), QString("1.1.2"));
        service.install();
        service.install();
        QVERIFY(service.busy());
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("ready"), kPatience);
        QVERIFY(progress.size() > 1);
        QCOMPARE(service.received(), double(fresh.size()));
        QCOMPARE(read(mine), fresh);
        QCOMPARE(read(mine + ".previous"), old);
        QVERIFY(QFile::permissions(mine) & QFileDevice::ExeOwner);
        QVERIFY(QFile::permissions(mine) & QFileDevice::ReadGroup);
        QVERIFY(!(QFile::permissions(mine) & QFileDevice::ReadOther));
        QCOMPARE(filesIn(dir).size(), 2);
        service.look();
        service.stop();
        QCOMPARE(service.state(), QString("ready"));

        service.settle();
        QVERIFY(QFile::exists(mine + ".previous"));
        UpdateService(setup(mine, fileName, "1.1.1")).settle();
        QVERIFY(QFile::exists(mine + ".previous"));
        UpdateService(setup(dir.filePath("another.AppImage"), fileName, "1.1.2")).settle();
        QVERIFY(QFile::exists(mine + ".previous"));
        UpdateService(setup(mine, fileName, "1.1.2")).settle();
        QVERIFY(!QFile::exists(mine + ".previous"));
        QCOMPARE(read(mine), fresh);
    }

    void badDownloads_data()
    {
        QTest::addColumn<int>("kind");
        const char *names[] = { "changed", "cut off", "too long", "missing", "wrong version", "does not start", "not a program", "crashes" };
        for (int i = 0; i < 8; ++i) QTest::newRow(names[i]) << i;
    }
    void badDownloads()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QFETCH(int, kind);
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        QByteArray fresh = kind == 4 ? program("1.1.3") : kind == 5 ? script("exit 1") : kind == 6 ? QByteArray(5000, 'z') : kind == 7 ? script("kill -SEGV $$") : program("1.1.2");
        publish({ release("1.1.2", fresh) });
        PretendGitHub::Page page { fresh };
        if (kind == 0) page.body[1234] = 'X';
        if (kind == 1) { page.claims = int(fresh.size()); page.body.truncate(9000); }
        if (kind == 2) page.body += "more";
        if (kind != 3) m_hub->pages["/download/1.1.2/" + kGeneral.toUtf8()] = page;
        UpdateService service(setup(mine));
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.install();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("failed"), kPatience);
        QVERIFY(!service.error().isEmpty());
        QCOMPARE(read(mine), QByteArray("old one"));
        QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
    }

    void stopsAnywhere()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = script("exec sleep 20");
        publish({ release("1.1.2", fresh) });
        const QByteArray path = "/download/1.1.2/" + kGeneral.toUtf8();
        UpdateService service(setup(mine));
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        for (const int wait : { 0, 5, 40, 120 }) {
            m_hub->pages[path] = { fresh, 200, {}, -1, 20 };
            service.install();
            if (wait) QTest::qWait(wait);
            QCOMPARE(service.state(), QString("downloading"));
            service.stop();
            QCOMPARE(service.state(), QString("available"));
            QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
        }
        m_hub->pages[path] = { fresh };
        for (int round = 0; round < 2; ++round) {
            service.install();
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("testing"), kPatience);
            QTest::qWait(round * 200);
            QElapsedTimer clock;
            clock.start();
            service.stop();
            QVERIFY(clock.elapsed() < 1000);
            QCOMPARE(service.state(), QString("available"));
            QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
        }
        {
            UpdateService closing(setup(mine));
            closing.look();
            QTRY_COMPARE_WITH_TIMEOUT(closing.state(), QString("available"), kPatience);
            closing.install();
            QTRY_COMPARE_WITH_TIMEOUT(closing.state(), QString("testing"), kPatience);
        }
        QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
        QCOMPARE(read(mine), QByteArray("old one"));
    }

    void waitsForOtherWork()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = script("sleep 0.4; echo Meridian 1.1.2"), path = "/download/1.1.2/" + kGeneral.toUtf8();
        publish({ release("1.1.2", fresh) });
        auto own = setup(mine);
        own.quietMs = 150;
        UpdateService service(own);
        const auto untouched = [&] { return service.state() == "waiting" && service.busy() && read(mine) == "old one" && !QFile::exists(mine + ".previous"); };
        service.setHold(true);
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.install();
        service.install();
        QTest::qWait(250);
        QVERIFY(untouched());
        QVERIFY(!m_hub->asked.contains(path));

        service.setHold(false);
        QTest::qWait(50);
        service.setHold(true);
        QTest::qWait(250);
        QVERIFY(untouched());
        QVERIFY(!m_hub->asked.contains(path));
        service.stop();
        service.setHold(false);
        QTest::qWait(250);
        QCOMPARE(service.state(), QString("available"));
        QVERIFY(!m_hub->asked.contains(path));

        m_hub->pages[path] = { fresh, 200, {}, -1, 10 };
        service.install();
        QTRY_VERIFY_WITH_TIMEOUT(service.received() > 2000, kPatience);
        service.setHold(true);
        QVERIFY(untouched());
        const int kept = int(service.received());
        QTest::qWait(100);
        QCOMPARE(int(service.received()), kept);
        m_hub->pages[path] = { fresh, 200, {}, -1, 0, true };
        service.setHold(false);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("testing"), kPatience);
        QCOMPARE(m_hub->starts.last(), kept);
        const qsizetype asked = m_hub->asked.size();
        service.setHold(true);
        QVERIFY(untouched());
        QTest::qWait(600);
        QVERIFY(untouched());
        service.setHold(false);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("ready"), kPatience);
        QCOMPARE(m_hub->asked.size(), asked);
        QCOMPARE(read(mine), fresh);

        UpdateService::Relauncher relauncher;
        service.setRelauncher(&relauncher);
        service.setHold(true);
        service.restart();
        QVERIFY(relauncher.program.isEmpty());
        QCOMPARE(service.state(), QString("ready"));
    }

    void startsAgainWhenItCannotGoOn()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        const QByteArray fresh = program("1.1.2"), path = "/download/1.1.2/" + kGeneral.toUtf8();
        publish({ release("1.1.2", fresh) });
        for (const bool wrongPart : { false, true }) {
            write(mine, "old one");
            auto own = setup(mine);
            own.quietMs = 50;
            UpdateService service(own);
            service.look();
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
            m_hub->pages[path] = { fresh, 200, {}, -1, 10 };
            service.install();
            QTRY_VERIFY_WITH_TIMEOUT(service.received() > 2000, kPatience);
            service.setHold(true);
            if (wrongPart) m_hub->pages[path] = { fresh.mid(7), 206, "Content-Range: bytes 7-99/100\r\n" };
            else m_hub->pages[path] = { fresh };
            service.setHold(false);
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString(wrongPart ? "failed" : "ready"), kPatience);
            QCOMPARE(read(mine), wrongPart ? QByteArray("old one") : fresh);
            QVERIFY(!QFile::exists(mine + ".download"));
        }
    }

    void stoppedWhileWaiting()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = program("1.1.2");
        publish({ release("1.1.2", fresh) });
        m_hub->pages["/download/1.1.2/" + kGeneral.toUtf8()] = { fresh, 200, {}, -1, 10 };
        UpdateService service(setup(mine));
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.install();
        QTRY_VERIFY_WITH_TIMEOUT(service.received() > 2000, kPatience);
        service.setHold(true);
        QVERIFY(QFile::exists(mine + ".download"));
        service.stop();
        QCOMPARE(service.state(), QString("available"));
        QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
    }

    void waitsForOtherWindows()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = script("sleep 0.4; echo Meridian 1.1.2");
        publish({ release("1.1.2", fresh) });
        const QByteArray path = "/download/1.1.2/" + kGeneral.toUtf8();
        m_hub->pages[path] = { fresh };
        auto own = setup(mine);
        own.quietMs = 50;
        own.busyFolder = dir.filePath("working");
        UpdateService service(own), other(own), third(own);
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        other.setHold(true);
        third.setHold(true);
        service.install();
        QCOMPARE(service.state(), QString("waiting"));
        other.setHold(false);
        QTest::qWait(1300);
        QCOMPARE(service.state(), QString("waiting"));
        QVERIFY(!m_hub->asked.contains(path));
        third.setHold(false);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("testing"), kPatience);
        other.setHold(true);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("waiting"), kPatience);
        QTest::qWait(1500);
        QCOMPARE(service.state(), QString("waiting"));
        QCOMPARE(read(mine), QByteArray("old one"));
        other.setHold(false);
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("ready"), kPatience);
        QCOMPARE(read(mine), fresh);
        QVERIFY(QDir(own.busyFolder).isEmpty(QDir::Files));
    }

    void crashedWindowDoesNotCount()
    {
        QTemporaryDir dir;
        write(dir.filePath("left"), "999999999\nMeridian\n" + QSysInfo::machineHostName().toUtf8() + "\n\n\n");
        publish({ release("1.1.2") });
        write(dir.filePath("Meridian.AppImage"), "old one");
        auto own = setup(dir.filePath("Meridian.AppImage"));
        own.busyFolder = dir.filePath("working");
        QVERIFY(QDir().mkpath(own.busyFolder) && QFile::rename(dir.filePath("left"), own.busyFolder + "/left"));
        UpdateService service(own);
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.install();
        QCOMPARE(service.state(), QString("downloading"));
        QVERIFY(!QFile::exists(own.busyFolder + "/left"));
    }

    void readsTheVersion()
    {
        const auto said = [](const char *text) { return UpdateService::saidVersion(text).toString(); };
        QCOMPARE(said("Meridian 1.1.2\n"), QString("1.1.2"));
        QCOMPARE(said("Error: No suitable fusermount binary found on the $PATH\nMeridian 1.1.2\n"), QString("1.1.2"));
        QCOMPARE(said("Error: Meridian 1.1.2\n"), QString());
        QCOMPARE(said(""), QString());
    }

    void tidiesAfterACrash()
    {
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        write(mine + ".download", "half");
        UpdateService service(setup(mine));
        {
            QLockFile other(mine + ".download.lock");
            QVERIFY(other.tryLock(0));
            service.settle();
            QVERIFY(QFile::exists(mine + ".download"));
        }
        service.settle();
        QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
    }

    void oneAtATime()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = program("1.1.2");
        publish({ release("1.1.2", fresh) });
        m_hub->pages["/download/1.1.2/" + kGeneral.toUtf8()] = { fresh, 200, {}, -1, 5 };
        UpdateService first(setup(mine)), second(setup(mine));
        first.look();
        second.look();
        QTRY_VERIFY_WITH_TIMEOUT(first.state() == "available" && second.state() == "available", kPatience);
        first.install();
        second.install();
        QCOMPARE(second.state(), QString("failed"));
        QTRY_COMPARE_WITH_TIMEOUT(first.state(), QString("ready"), kPatience);
        QCOMPARE(read(mine), fresh);
        second.install();
        QCOMPARE(second.state(), QString("replaced"));
        QCOMPARE(read(mine), fresh);
    }

    void neverPutsAnOlderOneBack()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage");
        write(mine, "old one");
        const QByteArray fresh = script("sleep 0.4; echo Meridian 1.1.2"), newer = program("1.1.3");
        publish({ release("1.1.2", fresh) });
        m_hub->pages["/download/1.1.2/" + kGeneral.toUtf8()] = { fresh };
        UpdateService early(setup(mine)), late(setup(mine));
        early.look();
        late.look();
        QTRY_VERIFY_WITH_TIMEOUT(early.state() == "available" && late.state() == "available", kPatience);
        late.install();
        QTRY_COMPARE_WITH_TIMEOUT(late.state(), QString("testing"), kPatience);
        QVERIFY(QFile::remove(mine));
        write(mine, newer);
        const qsizetype asked = m_hub->asked.size();
        QTRY_COMPARE_WITH_TIMEOUT(late.state(), QString("replaced"), kPatience);
        early.install();
        QCOMPARE(early.state(), QString("replaced"));
        QCOMPARE(m_hub->asked.size(), asked);
        QCOMPARE(read(mine), newer);
        QCOMPARE(filesIn(dir), QStringList("Meridian.AppImage"));
    }

    void leftLockDoesNotBlockForever()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QString mine = dir.filePath("Meridian.AppImage"), lock = mine + ".download.lock";
        write(mine, "old one");
        const QByteArray fresh = program("1.1.2");
        publish({ release("1.1.2", fresh) });
        m_hub->pages["/download/1.1.2/" + kGeneral.toUtf8()] = { fresh };
        UpdateService service(setup(mine));
        for (const int days : { 0, 2 }) {
            write(lock, "99999\nMeridian\nold-name\n11111111-2222-3333-4444-555555555555\n\n");
            QFile left(lock);
            QVERIFY(left.open(QIODevice::ReadWrite) && left.setFileTime(QDateTime::currentDateTime().addDays(-days), QFileDevice::FileModificationTime));
            left.close();
            service.look();
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
            service.install();
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString(days ? "ready" : "failed"), kPatience);
        }
        QCOMPARE(read(mine), fresh);
    }

    void cannotReplaceItself()
    {
        publish({ release("1.1.2") });
        QTemporaryDir dir;
        const QString mine = dir.filePath("in/Meridian.AppImage");
        QVERIFY(QDir().mkpath(dir.filePath("in")));
        write(mine, "old one");
        QList<UpdateService::Setup> all { setup(), setup(mine, "Meridian-Ubuntu-x86_64.AppImage") };
#ifdef Q_OS_UNIX
        QFile::setPermissions(dir.filePath("in"), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        if (!QFileInfo(dir.filePath("in")).isWritable()) all << setup(mine);
#endif
        for (const auto &one : std::as_const(all)) {
            UpdateService service(one);
            service.look();
            QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
            QVERIFY(!service.installs());
            service.install();
            QCOMPARE(service.state(), QString("available"));
        }
        QFile::setPermissions(dir.filePath("in"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QCOMPARE(read(mine), QByteArray("old one"));
        QVERIFY(UpdateService::ownSetup().program.isEmpty());
    }

    void findsItsOwnFile()
    {
        QVERIFY(UpdateService::ownSetup().releases.toString().startsWith("https://api.github.com/repos/sodacycle/Meridian/"));
#ifdef Q_OS_WIN
        QVERIFY(UpdateService::ownSetup().program.isEmpty());
        QCOMPARE(UpdateService::ownSetup().ending, QString("-Windows-Setup.exe"));
        QSKIP("The rest is about AppImage files");
#endif
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("mount/usr/share/meridian")) && QDir().mkpath(dir.filePath("other")));
        write(dir.filePath("mount/usr/share/meridian/release-file"), kCachy.toUtf8() + "\n");
        write(dir.filePath("mine.AppImage"), QByteArray("\x7f" "ELF\2\1\1\0" "AI\2more", 15));
        write(dir.filePath("plain"), "just a file");
        const auto with = [&](const char *image, const char *mounted) {
            qputenv("MERIDIAN_BUNDLE", dir.filePath("mount").toLocal8Bit());
            qputenv("APPDIR", dir.filePath(mounted).toLocal8Bit());
            qputenv("APPIMAGE", dir.filePath(image).toLocal8Bit());
            const auto found = UpdateService::ownSetup();
            for (const char *name : { "MERIDIAN_BUNDLE", "APPDIR", "APPIMAGE" }) qunsetenv(name);
            return found;
        };
        QCOMPARE(with("mine.AppImage", "mount").program, QFileInfo(dir.filePath("mine.AppImage")).canonicalFilePath());
        QCOMPARE(with("mine.AppImage", "mount").fileName, kCachy);
        QVERIFY(with("mine.AppImage", "other").program.isEmpty());
        QVERIFY(with("plain", "mount").program.isEmpty());
        QVERIFY(with("missing", "mount").program.isEmpty());
    }

    void windowsTakesItsInstaller()
    {
        const QString one = "Meridian-1.1.2-Windows-Setup.exe", two = "Meridian-1.1.3-Windows-Setup.exe";
        auto mine = setup("x", "Meridian-%1-Windows-Setup.exe");
        mine.ending = "-Windows-Setup.exe";
        const auto best = [&](const QJsonArray &list) { return UpdateService::newest(QJsonDocument(list).toJson(), mine); };
        const auto found = best({ release("1.1.2", "x", { one, kGeneral, "Meridian-1.1.2-Windows.zip" }), release("1.1.3") });
        QCOMPARE(found.tag, QString("1.1.2"));
        QVERIFY(found.file.toString().endsWith("/download/1.1.2/" + one));
        QVERIFY(best({ release("1.1.3", "x", { one, kGeneral }) }).file.isEmpty());
        QVERIFY(best({ release("v1.1.3", "x", { two, kGeneral }) }).file.toString().endsWith(two));
        QVERIFY(best({ release("1.4", "x", { "Meridian-1.4-Windows-Setup.exe" }) }).file.toString().endsWith("/1.4/Meridian-1.4-Windows-Setup.exe"));
        QVERIFY(best({ release("1.4", "x", { "Meridian-1.4.0-Windows-Setup.exe" }) }).file.isValid());
        QVERIFY(best({ release("1.4.0", "x", { "Meridian-1.4-Windows-Setup.exe" }) }).file.isValid());
        for (const char *wrong : { "Meridian-1.4.1-Windows-Setup.exe", "Meridian--Windows-Setup.exe", "Meridian-Windows-Setup.exe", "Other-1.4-Windows-Setup.exe", "Meridian-1.4-beta-Windows-Setup.exe" })
            QVERIFY2(best({ release("1.4", "x", { wrong }) }).file.isEmpty(), wrong);
        mine.fileName.clear();
        QCOMPARE(best({ release("1.1.3", "x", { two }) }).tag, QString("1.1.3"));
        QVERIFY(best({ release("1.1.3", "x", { two }) }).file.isEmpty());
    }

    void windowsKnowsItsPlace()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("My Meridian/bin")) && QDir().mkpath(dir.filePath("copy/bin")));
        const QString mine = dir.filePath("My Meridian/bin/Meridian.exe"), other = dir.filePath("copy/bin/Meridian.exe");
        write(mine, "x");
        write(other, "x");
        const QString place = dir.filePath("My Meridian") + '/';
        QCOMPARE(UpdateService::installedProgram(place, mine), QFileInfo(mine).canonicalFilePath());
        QCOMPARE(UpdateService::installedProgram(place, other), QString());
        QCOMPARE(UpdateService::installedProgram({}, mine), QString());
        QCOMPARE(UpdateService::installedProgram(dir.filePath("gone"), mine), QString());
    }

    void windowsInstalls_data()
    {
        QTest::addColumn<QByteArray>("trouble");
        for (const char *trouble : { "", "later", "blocked", "damaged", "others" }) QTest::newRow(*trouble ? trouble : "fine") << QByteArray(trouble);
    }
    void windowsInstalls()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QFETCH(QByteArray, trouble);
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("bin")) && QDir().mkpath(dir.filePath("working")));
        const QString mine = dir.filePath("bin/Meridian.exe"), folder = dir.filePath("updates"), name = "Meridian-1.1.2-Windows-Setup.exe";
        const QString log = dir.filePath("log"), got = folder + '/' + name;
        write(mine, "old one");
        const QByteArray fresh = script("for a in \"$@\"; do echo \"$a\"; done > '" + log.toUtf8() + ".part'; mv '" + log.toUtf8() + ".part' '" + log.toUtf8() + "'");
        const QByteArray path = "/download/1.1.2/" + name.toUtf8();
        publish({ release("1.1.2", fresh, { name }) });
        m_hub->pages[path] = { fresh };
        auto how = setup(mine, "Meridian-%1-Windows-Setup.exe");
        how.ending = "-Windows-Setup.exe";
        how.installerFolder = folder;
        how.busyFolder = dir.filePath("working");
        auto service = std::make_unique<UpdateService>(how);
        const auto get = [&] {
            service->look();
            QTRY_COMPARE_WITH_TIMEOUT(service->state(), QString("available"), kPatience);
            QVERIFY(service->installs() && service->byInstaller());
            service->install();
            QTRY_COMPARE_WITH_TIMEOUT(service->state(), QString("ready"), kPatience);
        };
        get();
        QCOMPARE(read(mine), QByteArray("old one"));
        QCOMPARE(read(got), fresh);
        QCOMPARE(QDir(folder).entryList(QDir::Files | QDir::Hidden), QStringList(name));
        QVERIFY(!QFile::exists(log));
        service->settle();
        QVERIFY(QFile::exists(got));

        if (trouble == "later") {
            service = std::make_unique<UpdateService>(how);
            get();
            QCOMPARE(m_hub->asked.count(path), 1);
            write(got, QByteArray(fresh.size(), 'x'));
            service = std::make_unique<UpdateService>(how);
            get();
            QCOMPARE(m_hub->asked.count(path), 2);
            QCOMPARE(read(got), fresh);
        }
        std::unique_ptr<QLockFile> other;
        if (trouble == "blocked") QFile::setPermissions(got, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (trouble == "damaged") write(got, "half");
        if (trouble == "others") {
            other = std::make_unique<QLockFile>(dir.filePath("working/other"));
            QVERIFY(other->tryLock(0));
        }
        service->restart();
        if (trouble == "blocked" || trouble == "damaged" || trouble == "others") {
            QCOMPARE(service->state(), QString("failed"));
            QVERIFY(!service->error().isEmpty());
            QVERIFY(!service->takeResume());
            QVERIFY(!QSettings().contains("updates/trying"));
            QCOMPARE(QFile::exists(got), trouble != "damaged");
            QTest::qWait(200);
            QVERIFY(!QFile::exists(log));
            return;
        }
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(log), kPatience);
        const QList<QByteArray> said = read(log).trimmed().split('\n');
        for (const QByteArray &one : { QByteArray("/SILENT"), QByteArray("/SUPPRESSMSGBOXES"), QByteArray("/NORESTART"), QByteArray("/NOCANCEL"), QByteArray("/CURRENTUSER"), "/reopen=" + mine.toUtf8() })
            QVERIFY2(said.contains(one), one);

        publish({});
        UpdateService same(how);
        QVERIFY(same.takeResume());
        same.lookAtLaunch();
        QCOMPARE(same.state(), QString("failed"));
        QVERIFY(same.error().contains("1.1.1"));
        QVERIFY(!QSettings().contains("updates/trying"));
        same.settle();
        QVERIFY(QFile::exists(got));

        QSettings().setValue("updates/trying", "1.1.2");
        write(folder + "/Meridian-1.1.3-Windows-Setup.exe", "newer");
        how.current = "1.1.2";
        UpdateService updated(how);
        updated.lookAtLaunch();
        QCOMPARE(updated.state(), QString());
        updated.settle();
        QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList("Meridian-1.1.3-Windows-Setup.exe"));
    }

    void windowsForgetsSkippedOnes()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("bin")) && QDir().mkpath(dir.filePath("updates")));
        const QString mine = dir.filePath("bin/Meridian.exe"), name = "Meridian-1.1.2-Windows-Setup.exe";
        write(mine, "x");
        write(dir.filePath("updates/" + name), "x");
        publish({ release("1.1.2", "x", { name }) });
        auto how = setup(mine, "Meridian-%1-Windows-Setup.exe");
        how.ending = "-Windows-Setup.exe";
        how.installerFolder = dir.filePath("updates");
        UpdateService service(how);
        service.look();
        QTRY_COMPARE_WITH_TIMEOUT(service.state(), QString("available"), kPatience);
        service.skip();
        QVERIFY(!QFile::exists(dir.filePath("updates/" + name)));
    }

    void resumesOnce()
    {
        UpdateService service(setup());
        QVERIFY(!service.takeResume());
        service.restart();
        QVERIFY(!service.takeResume());
        QSettings().setValue("updates/resume", true);
        QVERIFY(service.takeResume());
        QVERIFY(!service.takeResume());
    }
};

QTEST_GUILESS_MAIN(TestUpdates)
#include "tst_updates.moc"
