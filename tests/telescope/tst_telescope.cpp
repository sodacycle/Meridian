#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class TestTelescope : public QObject
{
    Q_OBJECT

private slots:
    void withAndWithout_data();
    void withAndWithout();
};

void TestTelescope::withAndWithout_data()
{
    QTest::addColumn<QStringList>("visits");
    for (const char *visit : { "startWithout", "startWith", "sortHereWithout", "arrivesOnReady", "choiceStaysWhileItSaves", "arrivesElsewhere",
                               "arrivesDuringAQuestion", "leavesDuringAQuestion", "leavesUnnoticedBeforeYes", "arrivesWhileSorting", "leavesIdle", "leavesWhileCounting",
                               "leavesWhileCopying", "leavesWhileReading", "leavesWhileCopyingByItself", "arrivesWithBothOn", "comesBackAfterTheWelcome", "copiesStayUsable", "freeSpace",
                               "offersTheTrash", "leavesDuringTheOffer", "leavesUnnoticedDuringTheOffer", "copiesJpegsByItself" })
        QTest::newRow(visit) << QStringList { visit };
    QTest::newRow("jpegChoiceAfterARestart") << QStringList { "choosesNoJpegs", "stillNoJpegs" };
    QTest::newRow("lastTimeWith") << QStringList { "lastTimeWithBefore", "lastTimeWithAfter" };
}

void TestTelescope::withAndWithout()
{
    QFETCH(QStringList, visits);
    QTemporaryDir home;
    QVERIFY(home.isValid());
    for (const char *folder : { "config/Meridian", "data", "cache", "run", "tmp" }) QVERIFY(QDir(home.path()).mkpath(folder));
    QFile::setPermissions(home.filePath("run"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QFile settings(home.filePath("config/Meridian/Meridian.conf"));
    QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write("[firstRun]\nconsentAccepted=true\nconsentVersion=3\n[location]\npinned=true\nlatitude=35.2\nlongitude=-111.7\n[updates]\nmode=off\n");
    settings.close();

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : { "DISPLAY", "WAYLAND_DISPLAY", "DBUS_SESSION_BUS_ADDRESS" }) environment.remove(name);
    environment.insert("HOME", home.path());
    environment.insert("XDG_CONFIG_HOME", home.filePath("config"));
    environment.insert("XDG_DATA_HOME", home.filePath("data"));
    environment.insert("XDG_CACHE_HOME", home.filePath("cache"));
    environment.insert("XDG_RUNTIME_DIR", home.filePath("run"));
    environment.insert("TMPDIR", home.filePath("tmp"));
    environment.insert("QT_QPA_PLATFORM", "offscreen");
    environment.insert("QT_QUICK_BACKEND", "software");
    environment.insert("QT_FORCE_STDERR_LOGGING", "1");
    environment.insert("LANG", "en_US.UTF-8");
    environment.insert("LC_ALL", "en_US.UTF-8");
    environment.insert("LD_PRELOAD", MERIDIAN_VISITOR);
    for (const QString &visit : std::as_const(visits)) {
        environment.insert("MERIDIAN_VISIT", visit);
        QProcess program;
        program.setProcessEnvironment(environment);
        program.setProcessChannelMode(QProcess::MergedChannels);
        program.start(MERIDIAN_PROGRAM, {});
        const bool ended = program.waitForFinished(120000);
        if (!ended) program.kill();
        program.waitForFinished();
        const QString said = QString::fromUtf8(program.readAll());
        QStringList faults;
        for (const QString &line : said.split('\n'))
            if (line.startsWith("FAULT") || line.contains(".qml:")) faults << line;
        QVERIFY2(ended, qPrintable(visit + " did not end\n" + said.right(2000)));
        QVERIFY2(faults.isEmpty(), qPrintable(visit + '\n' + faults.join('\n')));
        QVERIFY2(program.exitStatus() == QProcess::NormalExit && program.exitCode() == 0 && said.contains("VISIT DONE"),
                 qPrintable(visit + '\n' + said.right(2000)));
    }
}

QTEST_GUILESS_MAIN(TestTelescope)
#include "tst_telescope.moc"
