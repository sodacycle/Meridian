#include "bundlepaths.h"
#include "metadatamodel.h"
#include "photointake.h"
#include "schedulerservice.h"
#include "seestarservice.h"
#include "sirilservice.h"

#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class TestRoadmap : public QObject
{
    Q_OBJECT

private:
    static void write(const QString &path, const QByteArray &data, int ageSeconds = 0)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite | QIODevice::Truncate));
        file.write(data);
        file.flush();
        if (ageSeconds)
            QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(-ageSeconds), QFileDevice::FileModificationTime));
    }

    static QStringList photos(const QString &folder, const QString &kind, int count)
    {
        QStringList paths;
        for (int i = 0; i < count; ++i) {
            paths << QStringLiteral("%1/%2 é %3.fit").arg(folder, kind).arg(i);
            write(paths.last(), kind.toUtf8() + QByteArray::number(i));
        }
        return paths;
    }

    static QString fakeSiril(const QString &folder, const QByteArray &ending)
    {
        const QString path = folder + "/siril-cli";
        write(path, "#!/bin/sh\nwork=\"$2\"\nscript=\"$4\"\n"
                    "ls -R \"$work\" > \"" + folder.toUtf8() + "/seen.txt\"\ncp \"$script\" \"" + folder.toUtf8() + "/script.txt\"\n"
                    "grep -E '^(convert|calibrate|register|stack)' \"$script\" | while read line; do echo \"log: Running command: ${line%% *}\"; echo 'progress: 50.00%'; done\n" + ending);
        QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        return path;
    }

    QTemporaryDir m_settings;

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianRoadmapTest");
        QCoreApplication::setApplicationName("MeridianRoadmapTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QVERIFY(QSettings().fileName().startsWith(m_settings.path()));
        QSettings().clear();
    }

    void sirilScripts()
    {
        for (int mask = 0; mask < 16; ++mask) {
            const bool colour = mask & 1, darks = mask & 2, flats = mask & 4, bias = mask & 8;
            const QString text = SirilService::script(colour, darks, flats, bias);
            QCOMPARE(text.contains("cd darks"), darks);
            QCOMPARE(text.contains("cd flats"), flats);
            QCOMPARE(text.contains("cd biases"), bias);
            QCOMPARE(text.count("-debayer"), colour ? 1 : 0);
            QVERIFY(text.contains(darks || flats || bias ? "stack r_pp_light " : "stack r_light "));
            QVERIFY(text.contains("-out=../result"));
            int depth = 0;
            for (const QString &line : text.split('\n')) {
                if (line == "cd ..") --depth;
                else if (line == "cd ../process") QCOMPARE(depth, 1);
                else if (line.startsWith("cd ")) ++depth;
                QVERIFY(depth == 0 || depth == 1);
            }
            QCOMPARE(depth, 0);
        }
    }

    void sirilMosaicScript()
    {
        const QString text = SirilService::script(true, false, false, false, true, true);
        QVERIFY(text.startsWith("requires 1.4.0\n"));
        const int solve = text.indexOf("seqplatesolve light\n"), apply = text.indexOf("seqapplyreg light -framing=max\n"), join = text.indexOf("stack r_light ");
        QVERIFY(solve > 0 && apply > solve && join > apply);
        QVERIFY(text.contains("-maximize") && text.contains("-overlap_norm") && text.contains("-out=../result"));
        QVERIFY(!text.contains("\nregister"));
        QVERIFY(!SirilService::script(true, false, false, false, true, false).contains("-overlap_norm"));
        QVERIFY(SirilService::script(false, true, false, false, true).contains("seqplatesolve pp_light\n"));
    }

    void sirilNeverSeesOriginals()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 31/lights"), "LIGHT", 4);
        SirilService siril;
        QVERIFY(siril.setProgram(fakeSiril(dir.path(), "for f in \"$work\"/lights/*; do echo changed >> \"$f\"; done\necho picture > \"$work/result.fit\"\n")));
        QSignalSpy finished(&siril, &SirilService::finished), cleans(&siril, &SirilService::cleaningChanged);
        const auto gap = connect(&siril, &SirilService::cleaningChanged, this, [&] { if (siril.cleaning()) QVERIFY(siril.running()); });
        siril.start(lights, {}, {}, {}, "M 31", false, true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QTRY_VERIFY(!siril.cleaning());
        QCOMPARE(cleans.size(), 2);
        disconnect(gap);
        QCOMPARE(siril.lastError(), QString());
        QVERIFY(siril.resultPath().endsWith("4f_mosaic_siril.fit"));
        for (int i = 0; i < 4; ++i) {
            QFile light(lights[i]);
            QVERIFY(light.open(QIODevice::ReadOnly));
            QCOMPARE(light.readAll(), QByteArray("LIGHT") + QByteArray::number(i));
        }
    }

    void sirilWindow()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 33/lights"), "LIGHT", 5);
        const QString textOnly = fakeSiril(dir.path(), "");
        const QString window = dir.filePath("siril"), note = dir.filePath("opened.txt");
        write(window, "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"" + note.toUtf8() + ".part\"\nmv \"" + note.toUtf8() + ".part\" \"" + note.toUtf8() + "\"\n");
        QFile::setPermissions(window, QFile::permissions(window) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        for (const QString &chosen : { textOnly, window }) {
            QCOMPARE(SirilService::findWindow(chosen).program, window);
            QCOMPARE(SirilService::findProgram(chosen).program, textOnly);
        }
        const QString image = dir.filePath("Siril-1.4.AppImage");
        QVERIFY(QFile::copy(window, image));
        QCOMPARE(SirilService::findWindow(image).before, QStringList());
        QCOMPARE(SirilService::findProgram(image).before, QStringList("siril-cli"));

        SirilService siril;
        QVERIFY(siril.setProgram(window));
        QSignalSpy opened(&siril, &SirilService::opened);
        const auto read = [&] { QFile f(note); if (!f.open(QIODevice::ReadOnly)) return QString(); const QString t = QString::fromUtf8(f.readAll()).trimmed(); f.close(); QFile::remove(note); return t; };
        siril.openFiles({ lights[2] }, "M 33");
        QCOMPARE(opened.size(), 1);
        QVERIFY(opened[0][0].toBool());
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(note), 5000);
        QCOMPARE(read().normalized(QString::NormalizationForm_C), lights[2].normalized(QString::NormalizationForm_C));

        for (int round = 1; round <= 2; ++round) {
            siril.openFiles(lights, "M 33");
            QVERIFY(siril.opening());
            QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1 + round, 10000);
            QCOMPARE(siril.openError(), QString());
            QCOMPARE(siril.openFolder(), dir.filePath(round == 1 ? "M 33/process/Siril_M_33" : "M 33/process/Siril_M_33_2"));
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(note), 5000);
            QCOMPARE(read(), siril.openFolder() + "/photo_.seq");
        }
        QFile list(siril.openFolder() + "/photo_.seq");
        QVERIFY(list.open(QIODevice::ReadOnly));
        const QStringList lines = QString::fromUtf8(list.readAll()).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 7);
        QCOMPARE(lines[0], QString("S 'photo_' 1 5 5 5 -1 4 0 0"));
        QCOMPARE(lines[1], QString("L -1"));
        QCOMPARE(lines[6], QString("I 5 1"));
        for (int i = 0; i < 5; ++i) {
            const QFileInfo copy(siril.openFolder() + QString("/photo_%1.fit").arg(i + 1, 5, 10, QChar('0')));
            QVERIFY(copy.isFile() && !copy.isSymLink());
            QFile change(copy.filePath());
            QVERIFY(change.open(QIODevice::WriteOnly) && change.write("x") == 1);
            change.close();
            QFile light(lights[i]);
            QVERIFY(light.open(QIODevice::ReadOnly));
            QCOMPARE(light.readAll(), QByteArray("LIGHT") + QByteArray::number(i));
        }
        siril.openFiles(lights, "stop");
        siril.stopOpening();
        QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 4, 10000);
        QVERIFY(opened[3][0].toBool() || !QFileInfo::exists(dir.filePath("M 33/process/Siril_stop")));
        siril.openFiles({ dir.filePath("gone.fit") }, "M 33");
        QCOMPARE(opened.size(), 5);
        QVERIFY(!opened[4][0].toBool() && siril.openError().contains("gone.fit"));
    }

    void sirilRun()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 42/lights"), "LIGHT", 5);
        const QStringList darks  = photos(dir.filePath("M 42/darks"), "DARK", 3);
        SirilService siril;
        QVERIFY(!siril.setProgram(dir.filePath("nothing")));
        QVERIFY(siril.setProgram(fakeSiril(dir.path(), "echo picture > \"$work/result.fit\"\n")));
        QSignalSpy finished(&siril, &SirilService::finished);
        siril.start(lights, darks, {}, {}, "M 42 / Orión", true);
        QVERIFY(siril.running());
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(siril.lastError(), QString());
        QCOMPARE(siril.resultPath(), dir.filePath("M 42/Stacked/Stacked_M_42_Orión_5f_siril.fit"));
        QVERIFY(QFileInfo::exists(siril.resultPath()));
        QCOMPARE(siril.step(), siril.steps());
        QCOMPARE(siril.steps(), 6);
        QFile seen(dir.filePath("seen.txt"));
        QVERIFY(seen.open(QIODevice::ReadOnly));
        const QByteArray list = seen.readAll();
        QVERIFY(list.contains("00005.fit") && list.contains("darks"));
        QVERIFY2(!QFileInfo::exists(dir.filePath("M 42/process")), "work folder left behind");
        for (int i = 0; i < 5; ++i) {
            QFile light(lights[i]);
            QVERIFY(light.open(QIODevice::ReadOnly));
            QCOMPARE(light.readAll(), QByteArray("LIGHT") + QByteArray::number(i));
        }
        siril.start(lights, {}, {}, {}, "M 42 / Orión", true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 10000);
        QVERIFY(siril.resultPath().endsWith("_siril_2.fit"));
    }

    void sirilSaysMore()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 3/lights"), "LIGHT", 3);
        SirilService siril;
        QSignalSpy finished(&siril, &SirilService::finished);
        siril.setProgram(fakeSiril(dir.path(), "echo picture > \"$work/result.fit\"\necho 'log: Script execution finished successfully.'\nexit 127\n"));
        siril.start(lights, {}, {}, {}, "M 3", true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(siril.lastError(), QString());
        QVERIFY(QFileInfo::exists(siril.resultPath()));

        siril.setProgram(fakeSiril(dir.path(), "echo 'log: Normalization computation time'\nexit 127\n"));
        siril.start(lights, {}, {}, {}, "M 3", true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 10000);
        const QString crashed = siril.lastError();
        QVERIFY(!crashed.isEmpty() && !crashed.contains("Normalization"));

        siril.setProgram(fakeSiril(dir.path(), "echo 'log: Error: unable to retrieve the remote catalogue from the server'\necho 'log: Script execution failed.'\nexit 1\n"));
        siril.start(lights, {}, {}, {}, "M 3", true, true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 3, 10000);
        QVERIFY(!siril.lastError().isEmpty() && siril.lastError() != crashed && !siril.lastError().contains("unable to retrieve"));

        siril.setProgram(fakeSiril(dir.path(), "echo '1798055286: running command register'\necho 'log: Not enough stars'\necho \"log: Setting CWD (Current Working Directory) to '/x'\"\necho 'log: Script execution failed.'\nexit 1\n"));
        siril.start(lights, {}, {}, {}, "M 3", true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 4, 10000);
        QVERIFY(siril.lastError().contains("Not enough stars"));
        QCOMPARE(siril.step(), siril.steps());
    }

    void sirilTrouble()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 1/lights"), "LIGHT", 3);
        QDir().mkpath(dir.filePath("M 1/process"));
        SirilService siril;
        QSignalSpy finished(&siril, &SirilService::finished);
        siril.setProgram(fakeSiril(dir.path(), "echo 'log: Not enough stars'\nexit 1\n"));
        siril.start(lights, {}, {}, {}, "M 1", false);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QVERIFY(siril.lastError().contains("Not enough stars"));
        QVERIFY(siril.resultPath().isEmpty());
        QVERIFY(QFileInfo::exists(dir.filePath("M 1/process")));
        QVERIFY(QDir(dir.filePath("M 1/process")).isEmpty());

        siril.setProgram(fakeSiril(dir.path(), "exec sleep 30\n"));
        siril.start(lights, {}, {}, {}, "M 1", false);
        QTest::qWait(300);
        siril.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 5000);
        QVERIFY(!siril.running());
        QVERIFY(QDir(dir.filePath("M 1/process")).isEmpty());

        siril.start(lights.mid(0, 2), {}, {}, {}, "M 1", false);
        QCOMPARE(finished.size(), 3);
        QVERIFY(!siril.lastError().isEmpty());
        siril.start({ lights[0], lights[1], dir.filePath("gone.fit") }, {}, {}, {}, "M 1", false);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 4, 5000);
        QVERIFY(siril.lastError().contains("gone.fit"));
        QVERIFY(QDir(dir.filePath("M 1/process")).isEmpty());
    }

    void sirilStopsForSure_data()
    {
        QTest::addColumn<QByteArray>("program");
        QTest::newRow("polite") << QByteArray("exec sleep 43\n");
        QTest::newRow("deaf") << QByteArray("trap '' TERM\nwhile :; do sleep 0.1; done\n");
        QTest::newRow("helper") << QByteArray("sleep 44 &\necho $! > \"$2/../../helper.txt\"\nwait\n");
        QTest::newRow("deaf helper") << QByteArray("(trap '' TERM; exec sleep 45) &\necho $! > \"$2/../../helper.txt\"\nwait\n");
#ifdef Q_OS_LINUX
        QTest::newRow("separate helper") << QByteArray("trap '' TERM\nsetsid sleep 46 &\nsleep 0.1\necho $! > \"$2/../../helper.txt\"\nwait\nsleep 47\n");
#endif
    }
    void sirilStopsForSure()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QFETCH(QByteArray, program);
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 1/lights"), "LIGHT", 60);
        const QString note = dir.filePath("M 1/helper.txt");
        SirilService siril;
        siril.setProgram(fakeSiril(dir.path(), program));
        QSignalSpy finished(&siril, &SirilService::finished);
        for (const int wait : { 0, 1, 5, 20, 60, 400 }) {
            QFile::remove(note);
            finished.clear();
            siril.start(lights, {}, {}, {}, "M 1", false, wait % 2);
            if (wait > 0) QTest::qWait(wait);
            QVERIFY(siril.running());
            QElapsedTimer clock;
            clock.start();
            siril.cancel();
            siril.cancel();
            QVERIFY(!finished.isEmpty() || finished.wait(5000));
            QVERIFY2(clock.elapsed() < 1200, qPrintable(QString::number(clock.elapsed())));
            QVERIFY(!siril.running() && siril.resultPath().isEmpty());
            QTRY_VERIFY(!QFileInfo::exists(dir.filePath("M 1/process")));
            QVERIFY(!QFileInfo::exists(dir.filePath("M 1/Stacked")));
            QFile helper(note);
            if (wait < 400 || !helper.open(QIODevice::ReadOnly)) continue;
            const QByteArray id = helper.readAll().trimmed();
            QVERIFY(!id.isEmpty());
#ifdef Q_OS_LINUX
            QTRY_VERIFY(!QFileInfo::exists("/proc/" + id));
#endif
        }
        finished.clear();
        siril.setProgram(fakeSiril(dir.path(), "echo picture > \"$work/result.fit\"\n"));
        siril.start(lights, {}, {}, {}, "M 1", false);
        QVERIFY(finished.wait(10000));
        QCOMPARE(siril.lastError(), QString());
        QVERIFY(QFileInfo::exists(siril.resultPath()));
        QTRY_VERIFY(!QFileInfo::exists(dir.filePath("M 1/process")));
    }

    void handingOverStops()
    {
#ifdef Q_OS_WIN
        QSKIP("Uses a shell script");
#endif
        QTemporaryDir dir;
        const QStringList lights = photos(dir.filePath("M 2/lights"), "LIGHT", 400);
        QFile big(lights[1]);
        QVERIFY(big.open(QIODevice::ReadWrite) && big.resize(300LL * 1024 * 1024));
        big.close();
        SirilService siril;
        QVERIFY(siril.setProgram(fakeSiril(dir.path(), "")));
        const QString window = dir.filePath("siril"), note = dir.filePath("opened.txt");
        write(window, "#!/bin/sh\necho opened > \"" + note.toUtf8() + "\"\n");
        QFile::setPermissions(window, QFile::permissions(window) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        QSignalSpy opened(&siril, &SirilService::opened);
        int stopped = 0;
        for (const int wait : { 0, 1, 4, 12, 40, 90 }) {
            opened.clear();
            siril.openFiles(lights, "M 2");
            if (wait > 0) QTest::qWait(wait);
            if (!siril.opening()) break;
            QElapsedTimer clock;
            clock.start();
            siril.stopOpening();
            QVERIFY(!opened.isEmpty() || opened.wait(5000));
            QVERIFY2(clock.elapsed() < 1200, qPrintable(QString::number(clock.elapsed())));
            QVERIFY(!opened[0][0].toBool() && !siril.opening() && siril.openFolder().isEmpty());
            QTRY_VERIFY(!QFileInfo::exists(dir.filePath("M 2/process")));
            ++stopped;
        }
        QVERIFY(stopped > 1);
        QTest::qWait(100);
        QVERIFY(!QFileInfo::exists(note));
        opened.clear();
        siril.openFiles(lights, "M 2");
        QVERIFY(opened.wait(20000));
        QCOMPARE(siril.openError(), QString());
        QTRY_VERIFY(QFileInfo::exists(note));
        QCOMPARE(QFileInfo(siril.openFolder() + "/photo_00002.fit").size(), 300LL * 1024 * 1024);
    }

    void keepUp()
    {
        QTemporaryDir dir;
        const QString scope = dir.filePath("scope/MyWorks"), home = dir.filePath("home/MyWorks");
        write(scope + "/M 42/Light_1.fit", "one", 600);
        write(scope + "/M 42/Light_1.jpg", "pic", 600);
        write(scope + "/M 42/Light_2.fit", "half", 0);
        PhotoIntake intake;
        QSignalSpy finished(&intake, &PhotoIntake::finished);
        intake.keepUp(scope, home, false);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(intake.result().value("copied").toInt(), 2);
        const auto find = [&](const QString &name) {
            QDirIterator it(dir.filePath("home"), { name }, QDir::Files, QDirIterator::Subdirectories);
            return it.hasNext() ? it.next() : QString();
        };
        QVERIFY(!find("Light_1.fit").isEmpty());
        QVERIFY(find("Light_1.jpg").contains("MyWorks JPEGs"));
        QVERIFY2(find("Light_2.fit").isEmpty(), "copied a photo that was still being written");
        intake.keepUp(scope, home, false);
        QTest::qWait(400);
        QCOMPARE(finished.size(), 1);
        write(scope + "/M 42/Light_2.fit", "whole photo", 600);
        intake.keepUp(scope, home, true);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 10000);
        QCOMPARE(QFileInfo(find("Light_2.fit")).size(), 11);
        QCOMPARE(QDir(scope + "/M 42").entryList(QDir::Files).size(), 3);
    }

    void telescopeOnNetwork()
    {
        QVERIFY(SeestarService::isTelescope("Seestar", "/dev/sdb1"));
        QVERIFY(SeestarService::isTelescope("", "//seestar/EMMC Images"));
        QVERIFY(SeestarService::isTelescope("", "\\\\10.0.0.1\\EMMC Images"));
        QVERIFY(SeestarService::isTelescope("", "//SEESTAR.local/share"));
        QVERIFY(!SeestarService::isTelescope("", "//nas/Photos"));
        QVERIFY(!SeestarService::isTelescope("", "//seestarbackup/Photos"));
        QVERIFY(!SeestarService::isTelescope("My Seestar backup", "/dev/sdb1"));

#ifndef Q_OS_WIN
        QTemporaryDir dir;
        QCOMPARE(SeestarService::networkFolderIn({ dir.path(), dir.filePath("none") }), QString());
        QDir().mkpath(dir.filePath("smb-share:server=nas,share=seestar"));
        QCOMPARE(SeestarService::networkFolderIn({ dir.path() }), QString());
        const QString gnome = dir.filePath("smb-share:server=seestar.local,share=emmc%20images");
        QDir().mkpath(gnome);
        QCOMPARE(SeestarService::networkFolderIn({ dir.path() }), gnome);
        QDir().rmdir(gnome);
        const QString kde = dir.filePath("kio-fuse-AbCd/smb/guest@seestar/EMMC Images");
        QDir().mkpath(kde + "/MyWorks");
        QCOMPARE(SeestarService::networkFolderIn({ dir.path() }), kde);
#endif
    }

    void planBlocks()
    {
        QSettings().clear();
        const QString day = "2027-01-05";
        {
            SchedulerService plan;
            const auto at = [&](int minutes) { return plan.nightOf(day)["fromMs"].toDouble() + minutes * 60000.0; };
            const auto clashes = [&](int row) { return plan.timesForDate(day)[row].toMap()["clashes"].toStringList(); };
            const int first = plan.addTime(day, "M 42", at(60), at(180)), second = plan.addTime(day, "M 31", at(180), at(240));
            QVERIFY(first > 0 && second > 0);
            QVERIFY(clashes(0).isEmpty());
            QSignalSpy changed(&plan, &SchedulerService::scheduleChanged);
            QVERIFY(plan.changeTime(second, at(165), at(240)));
            QCOMPARE(changed.size(), 1);
            QCOMPARE(clashes(0), QStringList("M 31"));
            QCOMPARE(clashes(1), QStringList("M 42"));
            QVERIFY(!plan.changeTime(second, at(-15), at(240)));
            QVERIFY(!plan.changeTime(second, at(700), at(735)));
            QVERIFY(!plan.changeTime(second, at(200), at(200)));
            QVERIFY(!plan.changeTime(second + 1, at(0), at(60)));
        }
        SchedulerService again;
        QCOMPARE(again.timesForDate(day)[1].toMap()["startMs"].toDouble(), again.nightOf(day)["fromMs"].toDouble() + 165 * 60000.0);
        again.removeTime(again.timesForDate(day)[0].toMap()["id"].toInt());
        QVERIFY(again.timesForDate(day)[0].toMap()["clashes"].toStringList().isEmpty());
    }

    void flipFrames()
    {
        MetadataTableModel model;
        const auto row = [](const char *kind, const char *target, const char *start, const char *path, bool rejected = false) {
            return QVariant(QVariantMap { { "Frame Type", kind }, { "Target", target }, { "Start Time UTC", start }, { "Path", path },
                                          { "File", QString(path).section('/', -1) }, { "Rejected", rejected } });
        };
        model.setData({ row("LIGHT", "M 42", "2026-01-02 03:00:00", "/b.fit"), row("LIGHT", "M 42", "2026-01-01 23:00:00", "/a.fit"),
                        row("LIGHT", "M 31", "2026-01-01 22:00:00", "/c.fit"), row("DARK", "M 42", "2026-01-01 21:00:00", "/d.fit"),
                        row("FLAT", "", "", "/f.fit", true), row("BIAS", "", "", "/e.fit") },
                      { "Frame Type", "File", "Target", "Start Time UTC", "Rejected" });
        const QVariantList frames = model.framesForTarget("M 42");
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames[0].toMap()["path"].toString(), QString("/a.fit"));
        QCOMPARE(frames[0].toMap()["night"].toString(), QString("2026-01-01"));
        QCOMPARE(frames[1].toMap()["night"].toString(), QString("2026-01-01"));
        QCOMPARE(model.calibrationPaths(), QStringList({ "/d.fit", "/e.fit" }));
    }

    void bundlePathsStayPrivate()
    {
        QCOMPARE(BundlePaths::without("/tmp/app/usr/lib:/opt/lib:/tmp/apple", "/tmp/app"), QByteArray("/opt/lib:/tmp/apple"));
        QCOMPARE(BundlePaths::without("/tmp/app/usr/lib", "/tmp/app"), QByteArray());

        const QList<QByteArray> names = { "MERIDIAN_BUNDLE", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QML_IMPORT_PATH", "XDG_DATA_DIRS", "QT_QPA_PLATFORM_PLUGIN_PATH", "QT_QPA_PLATFORM", "QT_QPA_PLATFORMTHEME", "MERIDIAN_THEME" };
        QHash<QByteArray, QByteArray> before;
        for (const QByteArray &name : names) if (qEnvironmentVariableIsSet(name.constData())) before[name] = qgetenv(name.constData());

        qunsetenv("MERIDIAN_BUNDLE");
        qputenv("LD_LIBRARY_PATH", "/tmp/app/usr/lib");
        BundlePaths::hideFromOtherPrograms();
        QCOMPARE(qgetenv("LD_LIBRARY_PATH"), QByteArray("/tmp/app/usr/lib"));

        qputenv("MERIDIAN_BUNDLE", "/tmp/app");
        qputenv("XDG_DATA_DIRS", "/tmp/app/usr/share:/usr/share");
        qputenv("QT_QPA_PLATFORM", "xcb");
        qunsetenv("MERIDIAN_THEME");
        qputenv("QT_QPA_PLATFORMTHEME", "chosen");
        BundlePaths::hideFromOtherPrograms();
        QVERIFY(!qEnvironmentVariableIsSet("LD_LIBRARY_PATH"));
        QVERIFY(!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"));
        QVERIFY(!qEnvironmentVariableIsSet("MERIDIAN_BUNDLE"));
        QCOMPARE(qgetenv("XDG_DATA_DIRS"), QByteArray("/usr/share"));
        QCOMPARE(qgetenv("QT_QPA_PLATFORMTHEME"), QByteArray("chosen"));

        qputenv("MERIDIAN_BUNDLE", "/tmp/app");
        qputenv("MERIDIAN_THEME", "1");
        BundlePaths::hideFromOtherPrograms();
        QVERIFY(!qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME"));

        for (const QByteArray &name : names) {
            if (before.contains(name)) qputenv(name.constData(), before[name]);
            else qunsetenv(name.constData());
        }
    }
};

QTEST_MAIN(TestRoadmap)
#include "tst_roadmap.moc"
