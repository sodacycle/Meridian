#include "fileorganizer.h"
#include "pathrules.h"
#include "seestarservice.h"
#include "syntheticfits.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestFileOrganizer : public QObject
{
    Q_OBJECT

private slots:
    void rejectNeverOverwrites();
    void sidecarRoundTrip();
    void sirilPrepSortsFrames();
    void sirilPrepSaysWhatIsAlreadySorted();
    void sirilPrepKeepsEarlierLog();
    void removesOnlyEmptyFolders();
    void importReplacesOnlyAfterFullCopy();
    void foldersContainOnlyTheirOwnFiles();
    void longWindowsPathsAreExtended();
    void folderNamesWorkOnWindows_data();
    void folderNamesWorkOnWindows();
    void telescopeIsRecognised_data();
    void telescopeIsRecognised();
    void toolsStayInsideTheChosenFolder();
    void sirilPrepLeavesStacksAlone();
    void photosThatCouldNotMoveAreCounted();
    void stoppingStillTellsWhatWasDone();
    void marksFollowAndLeaveWithThePhoto();
    void sortedFoldersChosenDirectlyStayAsTheyAre();
    void rejectedPhotosStayInTheLibrary();
    void foldersInsideEachOtherCountOnce();
    void marksManyPhotos();
    void movesManyRejectedPhotos();
    void aBusyOrganizerAnswersAtOnce();
    void stoppingAnyToolLosesNothing();
};

static bool ownTrash(const QTemporaryDir &dir)
{
#ifdef Q_OS_LINUX
    return QDir().mkpath(dir.filePath("share")) && qputenv("XDG_DATA_HOME", dir.filePath("share").toLocal8Bit());
#else
    Q_UNUSED(dir)
    return false;
#endif
}

template <typename Work>
static QVariantMap finish(FileOrganizer &organizer, Work work)
{
    QSignalSpy done(&organizer, &FileOrganizer::operationCompleted);
    work();
    if (done.isEmpty()) done.wait(20000);
    QTest::qWait(1);
    return done.isEmpty() ? QVariantMap() : done.first().first().toMap();
}

void TestFileOrganizer::rejectNeverOverwrites()
{
    QTemporaryDir dir;
    const QString first = dir.filePath("lights/a.fit");
    QVERIFY(SyntheticFits::write(first, {}));
    FileOrganizer organizer;
    const QString firstDest = organizer.rejectFile(first);
    QVERIFY(QFile::exists(firstDest));
    QVERIFY(!QFile::exists(first));

    SyntheticFits::Frame other;
    other.noiseSeed = 9;
    QVERIFY(SyntheticFits::write(first, other));
    const QString secondDest = organizer.rejectFile(first);
    QVERIFY(firstDest != secondDest);
    QVERIFY(QFile::exists(firstDest));
    QVERIFY(QFile::exists(secondDest));
}

void TestFileOrganizer::sidecarRoundTrip()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.fit");
    QVERIFY(SyntheticFits::write(path, {}));
    FileOrganizer organizer;
    organizer.writeSidecar(path, true);
    QVERIFY(QFile::exists(path + ".mrj"));
    organizer.writeSidecar(path, false);
    QVERIFY(!QFile::exists(path + ".mrj"));
    QVERIFY(QFile::exists(path));
}

void TestFileOrganizer::sirilPrepSortsFrames()
{
    QTemporaryDir dir;
    SyntheticFits::Frame dark;
    dark.imageType = "Dark";
    QVERIFY(SyntheticFits::write(dir.filePath("one.fit"), {}));
    QVERIFY(SyntheticFits::write(dir.filePath("two.fit"), dark));
    FileOrganizer organizer;
    QSignalSpy done(&organizer, &FileOrganizer::operationCompleted);
    organizer.sirilPrep({ dir.path() });
    QVERIFY(!done.isEmpty() || done.wait(20000));
    QVERIFY(QFile::exists(dir.filePath("lights/one.fit")));
    QVERIFY(QFile::exists(dir.filePath("darks/two.fit")));
}

void TestFileOrganizer::removesOnlyEmptyFolders()
{
    QTemporaryDir dir;
    QVERIFY(QDir().mkpath(dir.filePath("empty/inner")));
    QVERIFY(SyntheticFits::write(dir.filePath("full/a.fit"), {}));
    FileOrganizer organizer;
    QSignalSpy done(&organizer, &FileOrganizer::operationCompleted);
    organizer.removeEmptyFolders({ dir.path() });
    QVERIFY(!done.isEmpty() || done.wait(20000));
    QVERIFY(!QFile::exists(dir.filePath("empty")));
    QVERIFY(QFile::exists(dir.filePath("full/a.fit")));
    QVERIFY(QFile::exists(dir.path()));
}

void TestFileOrganizer::sirilPrepKeepsEarlierLog()
{
    QTemporaryDir dir;
    FileOrganizer organizer;
    QSignalSpy done(&organizer, &FileOrganizer::operationCompleted);
    for (const QString &name : { QString("one.fit"), QString("two.fit") }) {
        QVERIFY(SyntheticFits::write(dir.filePath(name), {}));
        done.clear();
        organizer.sirilPrep({ dir.path() });
        QVERIFY(!done.isEmpty() || done.wait(20000));
    }
    QFile log(dir.filePath("sirilprep-log.txt"));
    QVERIFY(log.open(QIODevice::ReadOnly));
    const QByteArray text = log.readAll();
    QVERIFY(text.contains("one.fit"));
    QVERIFY(text.contains("two.fit"));
}

void TestFileOrganizer::importReplacesOnlyAfterFullCopy()
{
    QTemporaryDir dir;
    const QString target = dir.filePath("photo.fit");
    const auto put = [](const QString &path, const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
    };
    QVERIFY(put(target, "old copy"));
    QVERIFY(!SeestarService::copyReplacing(dir.filePath("missing.fit"), target));
    QCOMPARE(QFileInfo(target).size(), 8);

    QVERIFY(put(dir.filePath("source.fit"), "a newer copy"));
    QVERIFY(SeestarService::copyReplacing(dir.filePath("source.fit"), target));
    QCOMPARE(QFileInfo(target).size(), 12);
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 2);
}

void TestFileOrganizer::foldersContainOnlyTheirOwnFiles()
{
    using PathRules::isWithin;
    QVERIFY(isWithin("D:/Photos/a.fit", "D:/Photos", Qt::CaseSensitive));
    QVERIFY(isWithin("D:/Photos", "D:/Photos", Qt::CaseSensitive));
    QVERIFY(isWithin("D:/a.fit", "D:/", Qt::CaseSensitive));
    QVERIFY(isWithin("/a.fit", "/", Qt::CaseSensitive));
    QVERIFY(!isWithin("D:/Photos 2/a.fit", "D:/Photos", Qt::CaseInsensitive));
    QVERIFY(!isWithin("d:/photos/a.fit", "D:/Photos", Qt::CaseSensitive));
    QVERIFY(isWithin("d:/photos/a.fit", "D:/Photos", Qt::CaseInsensitive));
    QVERIFY(isWithin("//SEESTAR/EMMC Images/MyWorks", "//seestar/EMMC Images", Qt::CaseInsensitive));
    QVERIFY(!isWithin("", "D:/", Qt::CaseSensitive));
    QCOMPARE(PathRules::asPrefix("D:/"), QString("D:/"));
    QCOMPARE(PathRules::asPrefix("D:/Photos"), QString("D:/Photos/"));
    QCOMPARE(PathRules::withoutEndSlash("E:/"), QString("E:"));
    QCOMPARE(PathRules::withoutEndSlash("/"), QString("/"));
    QCOMPARE(PathRules::withoutEndSlash("/media/Seestar"), QString("/media/Seestar"));
}

void TestFileOrganizer::longWindowsPathsAreExtended()
{
    using PathRules::extendedWindowsPath;
    QCOMPARE(extendedWindowsPath("D:/Photos/a.fit"), QString("\\\\?\\D:\\Photos\\a.fit"));
    QCOMPARE(extendedWindowsPath("//seestar/EMMC Images/a.fit"), QString("\\\\?\\UNC\\seestar\\EMMC Images\\a.fit"));
    const QString done = extendedWindowsPath("D:/Photos/a.fit");
    QCOMPARE(extendedWindowsPath(done), done);
}

void TestFileOrganizer::folderNamesWorkOnWindows_data()
{
    QTest::addColumn<QString>("object");
    QTest::addColumn<QString>("folder");
    QTest::newRow("ordinary") << "M 42" << "M 42";
    QTest::newRow("spaces") << "  M   42 " << "M 42";
    QTest::newRow("slash") << "NGC 1/2" << "NGC 1-2";
    QTest::newRow("forbidden") << "a:b*c?d\"e<f>g|h\\i" << "a-b-c-d-e-f-g-h-i";
    QTest::newRow("dots and spaces at the end") << "M 42. ." << "M 42";
    QTest::newRow("only dots") << ".." << "";
    QTest::newRow("reserved") << "CON" << "_CON";
    QTest::newRow("reserved in small letters") << "aux" << "_aux";
    QTest::newRow("reserved with an ending") << "NUL.fits" << "_NUL.fits";
    QTest::newRow("reserved port") << "COM1" << "_COM1";
    QTest::newRow("not reserved") << "Comet 1" << "Comet 1";
    QTest::newRow("constellation") << "Con A" << "Con A";
    QTest::newRow("accents") << QString::fromUtf8("Étoile ñ") << QString::fromUtf8("Étoile ñ");
}

void TestFileOrganizer::folderNamesWorkOnWindows()
{
    QFETCH(QString, object);
    QFETCH(QString, folder);
    QCOMPARE(PathRules::folderName(object), folder);
}

void TestFileOrganizer::telescopeIsRecognised_data()
{
    QTest::addColumn<QString>("label");
    QTest::addColumn<QString>("device");
    QTest::addColumn<bool>("telescope");
    QTest::newRow("usb") << "Seestar" << "/dev/sdb1" << true;
    QTest::newRow("usb with a capital label") << "SEESTAR" << "\\\\?\\Volume{1}\\" << true;
    QTest::newRow("windows share") << "EMMC Images" << "\\\\seestar\\EMMC Images" << true;
    QTest::newRow("linux share") << "" << "//seestar.local/EMMC Images" << true;
    QTest::newRow("other share") << "Photos" << "\\\\nas\\seestar" << false;
    QTest::newRow("similar host") << "" << "//seestarbackup/x" << false;
    QTest::newRow("backup disk") << "Seestar backup" << "/dev/sdc1" << false;
    QTest::newRow("nothing") << "" << "" << false;
}

void TestFileOrganizer::telescopeIsRecognised()
{
    QFETCH(QString, label);
    QFETCH(QString, device);
    QFETCH(bool, telescope);
    QCOMPARE(SeestarService::isTelescope(label, device), telescope);
}

void TestFileOrganizer::toolsStayInsideTheChosenFolder()
{
#ifdef Q_OS_WIN
    QSKIP("Links need special rights here");
#endif
    QTemporaryDir dir;
    QVERIFY(SyntheticFits::write(dir.filePath("other/a.fit"), {}) && SyntheticFits::write(dir.filePath("other/Stacked_a.fit"), {}));
    QFile picture(dir.filePath("other/family.jpg"));
    QVERIFY(picture.open(QIODevice::WriteOnly) && picture.write("family") == 6);
    picture.close();
    QVERIFY(QDir().mkpath(dir.filePath("other/empty")) && QDir().mkpath(dir.filePath("mine/M 42")));
    QVERIFY(QFile::link(dir.filePath("other"), dir.filePath("mine/M 42/link")));
    QVERIFY(QFile::link(dir.filePath("mine"), dir.filePath("mine/M 42/loop")));
    QVERIFY(QFile::link("../../other/a.fit", dir.filePath("mine/M 42/linked.fit")));
    const QStringList mine { dir.filePath("mine") };
    FileOrganizer organizer;
    finish(organizer, [&] { organizer.sirilPrep(mine); });
    finish(organizer, [&] { organizer.organizeStacked(mine); });
    QCOMPARE(finish(organizer, [&] { organizer.scanJpg(mine); })["count"].toInt(), 0);
    finish(organizer, [&] { organizer.removeEmptyFolders(mine); });
    for (const char *name : { "other/a.fit", "other/Stacked_a.fit", "other/family.jpg", "other/empty", "mine/M 42/linked.fit" })
        QVERIFY2(QFile::exists(dir.filePath(name)), name);
}

void TestFileOrganizer::sirilPrepLeavesStacksAlone()
{
    QTemporaryDir dir;
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/a.fit"), {}) && SyntheticFits::write(dir.filePath("M 42/Stacked_9_a.fit"), {}));
    FileOrganizer organizer;
    finish(organizer, [&] { organizer.sirilPrep({ dir.path() }); });
    QVERIFY(QFile::exists(dir.filePath("M 42/lights/a.fit")));
    QVERIFY(QFile::exists(dir.filePath("M 42/Stacked_9_a.fit")));
}

void TestFileOrganizer::photosThatCouldNotMoveAreCounted()
{
    QTemporaryDir dir;
    for (const char *name : { "a.fit", "lights/a.fit", "Stacked_a.fit", "Stacked/Stacked_a.fit" })
        QVERIFY(SyntheticFits::write(dir.filePath(name), {}));
    FileOrganizer organizer;
    for (const bool stacks : { false, true }) {
        const QVariantMap result = finish(organizer, [&] { stacks ? organizer.organizeStacked({ dir.path() }) : organizer.sirilPrep({ dir.path() }); });
        QCOMPARE(result["failed"].toInt(), stacks ? 1 : 0);
        QVERIFY(result["message"].toString().contains(stacks ? "1 file could not be moved." : "1 file stayed where it was"));
    }
    QVERIFY(QFile::exists(dir.filePath("a.fit")) && QFile::exists(dir.filePath("Stacked_a.fit")));
    QVERIFY(!QFile::exists(dir.filePath("sirilprep-log.txt")));
}

void TestFileOrganizer::stoppingStillTellsWhatWasDone()
{
    QTemporaryDir dir;
    for (int i = 0; i < 12; ++i) {
        QVERIFY(SyntheticFits::write(dir.filePath(QString("photos/a%1.fit").arg(i)), {}));
        QFile picture(dir.filePath(QString("photos/a%1.jpg").arg(i)));
        QVERIFY(picture.open(QIODevice::WriteOnly) && picture.write("x") == 1);
    }
    FileOrganizer organizer;
    int seen = 0;
    connect(&organizer, &FileOrganizer::fileProcessed, &organizer, [&](const QString &) { if (++seen == 5) organizer.cancel(); }, Qt::DirectConnection);
    QVariantMap result = finish(organizer, [&] { organizer.sirilPrep({ dir.path() }); });
    QVERIFY(result["canceled"].toBool());
    QVERIFY(result["message"].toString().contains("Organized 5 files"));
    QFile log(dir.filePath("sirilprep-log.txt"));
    QVERIFY(log.open(QIODevice::ReadOnly));
    QCOMPARE(log.readAll().count("FROM"), 5);
    if (!ownTrash(dir)) QSKIP("Only with a Trash of its own");
    seen = 0;
    result = finish(organizer, [&] { organizer.removeJpg({ dir.filePath("photos") }); });
    QCOMPARE(result["left"].toInt(), 7);
    QCOMPARE(int(QDir(dir.filePath("photos")).entryList({ "*.jpg" }).size()), 7);
    QVERIFY(result["message"].toString().contains("Moved 5 JPG"));
}

void TestFileOrganizer::marksFollowAndLeaveWithThePhoto()
{
    QTemporaryDir dir;
    const QString stack = dir.filePath("Stacked_a.fit"), moved = dir.filePath("Stacked/Stacked_a.fit");
    QVERIFY(SyntheticFits::write(stack, {}));
    FileOrganizer organizer;
    organizer.writeSidecar(stack, true);
    finish(organizer, [&] { organizer.organizeStacked({ dir.path() }); });
    QVERIFY(QFile::exists(moved) && QFile::exists(moved + ".mrj") && !QFile::exists(stack + ".mrj"));
    if (!ownTrash(dir)) QSKIP("Only with a Trash of its own");
    QVERIFY(organizer.deleteFile(moved));
    QVERIFY(!QFile::exists(moved) && !QFile::exists(moved + ".mrj"));
}

void TestFileOrganizer::sortedFoldersChosenDirectlyStayAsTheyAre()
{
    for (const QString &name : { QString("lights"), QString("darks"), QString("rejected") }) {
        QTemporaryDir dir;
        QVERIFY(SyntheticFits::write(dir.filePath(name + "/a.fit"), {}));
        FileOrganizer organizer;
        finish(organizer, [&] { organizer.sirilPrep({ dir.filePath(name) }); });
        QVERIFY(QFile::exists(dir.filePath(name + "/a.fit")));
        QVERIFY(!QFile::exists(dir.filePath(name + "/sirilprep-log.txt")));
    }
}

void TestFileOrganizer::rejectedPhotosStayInTheLibrary()
{
    QTemporaryDir dir;
    const QString loose = dir.filePath("MyWorks/a.fit"), sorted = dir.filePath("MyWorks/M 42/lights/a.fit");
    QVERIFY(SyntheticFits::write(loose, {}) && SyntheticFits::write(sorted, {}));
    FileOrganizer organizer;
    QCOMPARE(organizer.rejectFile(loose), dir.filePath("MyWorks/rejected/a.fit"));
    QCOMPARE(organizer.rejectFile(sorted), dir.filePath("MyWorks/M 42/rejected/a.fit"));
}

void TestFileOrganizer::foldersInsideEachOtherCountOnce()
{
    QTemporaryDir dir;
    QVERIFY(QDir().mkpath(dir.filePath("M 42")));
    QFile picture(dir.filePath("M 42/a.jpg"));
    QVERIFY(picture.open(QIODevice::WriteOnly) && picture.write("x") == 1);
    FileOrganizer organizer;
    const QString all = dir.path(), one = dir.filePath("M 42");
    for (const QStringList &folders : { QStringList { all, one }, QStringList { one, all }, QStringList { one, one }, QStringList { all + '/', all } })
        QCOMPARE(finish(organizer, [&] { organizer.scanJpg(folders); })["count"].toInt(), 1);
}

static QStringList photosIn(const QTemporaryDir &dir, int count, const QString &pattern = "lights/a%1.fit")
{
    QStringList photos;
    for (int i = 0; i < count; ++i) {
        const QString path = dir.filePath(pattern.arg(i));
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly) && file.write(QByteArray::number(i)) > 0) photos << path;
    }
    return photos;
}

static int countIn(const QString &folder, const QStringList &names)
{
    int count = 0;
    QDirIterator it(folder, names, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { it.next(); ++count; }
    return count;
}

void TestFileOrganizer::marksManyPhotos()
{
    QTemporaryDir dir;
    const QStringList photos = photosIn(dir, 400), scope = photosIn(dir, 3, "scope/b%1.fit");
    FileOrganizer organizer;
    organizer.setTelescope(dir.filePath("scope"));
    QSignalSpy marked(&organizer, &FileOrganizer::photosMarked), errors(&organizer, &FileOrganizer::operationError);

    organizer.markPhotos(photos + QStringList { dir.filePath("lights/gone.fit"), scope[0] }, {});
    QVERIFY(organizer.isRunning());
    QTRY_COMPARE(marked.size(), 1);
    QCOMPARE(marked[0][0].toStringList(), photos);
    QVERIFY(!marked[0][2].toBool());
    QCOMPARE(errors.size(), 2);
    QCOMPARE(countIn(dir.path(), { "*.mrj" }), 400);
    organizer.markPhotos({}, photos);
    QTRY_COMPARE(marked.size(), 2);
    QCOMPARE(marked[1][1].toStringList(), photos);
    QCOMPARE(countIn(dir.path(), { "*.mrj" }), 0);

    int stops = 0;
    for (int round = 0; round < 15; ++round) {
        organizer.cancel();
        organizer.markPhotos(photos.mid(0, 200), photos.mid(200));
        if (round > 0) QTest::qWait(int(QRandomGenerator::global()->bounded(4)));
        organizer.cancel();
        QTRY_COMPARE(marked.size(), round + 3);
        const QStringList done = marked.last()[0].toStringList(), undone = marked.last()[1].toStringList();
        stops += marked.last()[2].toBool();
        QCOMPARE(marked.last()[2].toBool(), done.size() + undone.size() < 400);
        QCOMPARE(countIn(dir.path(), { "*.mrj" }), int(done.size()));
        for (const QString &path : done) QVERIFY(QFile::exists(path + ".mrj"));
        organizer.markPhotos({}, photos);
        QTRY_VERIFY(!organizer.isRunning());
        marked.removeLast();
        QCOMPARE(countIn(dir.path(), { "*.mrj*" }), 0);
    }
    QVERIFY(stops > 0);
}

void TestFileOrganizer::movesManyRejectedPhotos()
{
    int stops = 0;
    for (int round = 0; round < 12; ++round) {
        QTemporaryDir dir;
        const QStringList photos = photosIn(dir, 300);
        const QStringList scope = photosIn(dir, 1, "scope/b%1.fit");
        FileOrganizer organizer;
        organizer.setTelescope(dir.filePath("scope"));
        for (const QString &path : photos) QVERIFY(organizer.writeSidecar(path, true));
        QSignalSpy done(&organizer, &FileOrganizer::rejectedMoved);
        organizer.moveRejected(photos + scope);
        if (round > 1) QTest::qWait(int(QRandomGenerator::global()->bounded(8)));
        QElapsedTimer since;
        since.start();
        if (round > 0) organizer.cancel();
        QTRY_COMPARE(done.size(), 1);
        if (round > 0) QVERIFY(since.elapsed() < 500);
        const QStringList moved = done[0][0].toStringList(), left = done[0][1].toStringList();
        stops += done[0][2].toBool();
        QCOMPARE(moved + left, photos + scope);
        if (round == 0) QCOMPARE(left, scope);
        QCOMPARE(countIn(dir.filePath("rejected"), { "*.fit" }), int(moved.size()));
        for (const QString &path : moved) QVERIFY(!QFile::exists(path) && !QFile::exists(path + ".mrj"));
        for (const QString &path : left) QVERIFY(QFile::exists(path) && (path == scope[0] || QFile::exists(path + ".mrj")));
        QVERIFY(QFile::exists(scope[0]));
        organizer.moveRejected(photosIn(dir, 1, "darks/c%1.fit"));
        QTRY_COMPARE(done.size(), 2);
        QCOMPARE(done[1][0].toStringList().size(), 1);
    }
    QVERIFY(stops > 0);
}

void TestFileOrganizer::aBusyOrganizerAnswersAtOnce()
{
    QTemporaryDir dir;
    const QStringList photos = photosIn(dir, 50);
    FileOrganizer organizer;
    QSignalSpy marked(&organizer, &FileOrganizer::photosMarked), moved(&organizer, &FileOrganizer::rejectedMoved),
               errors(&organizer, &FileOrganizer::operationError);
    organizer.markPhotos(photos, {});
    organizer.markPhotos(photos, {});
    organizer.moveRejected(photos);
    QCOMPARE(marked.size(), 1);
    QCOMPARE(moved.size(), 1);
    QCOMPARE(moved[0][1].toStringList(), photos);
    QCOMPARE(errors.size(), 2);
    connect(&organizer, &FileOrganizer::photosMarked, &organizer, [&] { organizer.moveRejected(photos); });
    QTRY_COMPARE(moved.size(), 2);
    QCOMPARE(moved[1][0].toStringList(), photos);
    QTRY_VERIFY(!organizer.isRunning());
}

void TestFileOrganizer::stoppingAnyToolLosesNothing()
{
    QTemporaryDir trash;
    const bool trashed = ownTrash(trash);
    int stops = 0;
    for (int round = 0; round < 35; ++round) {
        QTemporaryDir dir;
        for (int i = 0; i < 40; ++i) {
            QVERIFY(SyntheticFits::write(dir.filePath(QString("M 42/a%1.fit").arg(i)), {}));
            QVERIFY(SyntheticFits::write(dir.filePath(QString("M 42/Stacked_%1.fit").arg(i)), {}));
            QVERIFY(QDir().mkpath(dir.filePath(QString("empty/%1").arg(i))));
        }
        photosIn(dir, 40, "M 42/p%1.jpg");
        FileOrganizer organizer;
        const int tool = round % 5;
        if (tool == 2 && !trashed) continue;
        organizer.cancel();
        const QVariantMap result = finish(organizer, [&] {
            const QStringList folders { dir.path() };
            if (tool == 0) organizer.sirilPrep(folders);
            else if (tool == 1) organizer.organizeStacked(folders);
            else if (tool == 2) organizer.removeJpg(folders);
            else if (tool == 3) organizer.scanJpg(folders);
            else organizer.removeEmptyFolders(folders);
            if (round < 5) return;
            if (round >= 10) QTest::qWait(int(QRandomGenerator::global()->bounded(12)));
            organizer.cancel();
        });
        QVERIFY(!result.isEmpty());
        const bool stopped = result["canceled"].toBool();
        if (round < 5) QVERIFY(!stopped);
        stops += stopped;
        QCOMPARE(result["failed"].toInt(), 0);
        QCOMPARE(countIn(dir.path(), { "*.fit" }), 80);
        QCOMPARE(countIn(dir.path(), { "*.jpg" }), 40 - (tool == 2 ? result["deletedCount"].toInt() : 0));
        if (tool == 3) QCOMPARE(result.contains("operation"), !stopped);
        if (tool == 0) QCOMPARE(countIn(dir.filePath("M 42/lights"), { "*.fit" }), result["movedCount"].toInt());
        if (tool == 1) QCOMPARE(countIn(dir.filePath("M 42/Stacked"), { "*.fit" }), result["movedCount"].toInt());
        if (tool == 4 && !stopped) QVERIFY(!QFileInfo::exists(dir.filePath("empty")));
    }
    QVERIFY(stops > 3);
}

void TestFileOrganizer::sirilPrepSaysWhatIsAlreadySorted()
{
    QTemporaryDir dir;
    QVERIFY(QDir().mkpath(dir.filePath("lights")));
    for (const char *name : { "one.fit", "two.fit", "three.fit", "lights/one.fit", "lights/two.fit" })
        QVERIFY(SyntheticFits::write(dir.filePath(name), {}));
    FileOrganizer organizer;
    QSignalSpy done(&organizer, &FileOrganizer::operationCompleted);
    organizer.sirilPrep({ dir.path() });
    QVERIFY(!done.isEmpty() || done.wait(20000));
    const QVariantMap result = done.first().first().toMap();
    QCOMPARE(result["movedCount"].toInt(), 1);
    QCOMPARE(result["failed"].toInt(), 0);
    QVERIFY(result["message"].toString().contains("2 files stayed"));
    for (const char *name : { "one.fit", "two.fit", "lights/one.fit", "lights/two.fit", "lights/three.fit" })
        QVERIFY(QFile::exists(dir.filePath(name)));
}

QTEST_MAIN(TestFileOrganizer)
#include "tst_fileorganizer.moc"
