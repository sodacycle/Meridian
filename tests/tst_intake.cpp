#include "fileorganizer.h"
#include "photointake.h"
#include "fitsscanner.h"
#include "pathrules.h"
#include "syntheticfits.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <chrono>
#include <thread>

class TestIntake : public QObject
{
    Q_OBJECT

private slots:
    void theBarCountsThePhotosBeingSorted();
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init();

    void foldersAreNamedPlainly();
    void surveyCountsWithoutTouching();
    void copySortsAndSeparatesJpegs();
    void sortingWhileCopyingEndsTheSame_data();
    void sortingWhileCopyingEndsTheSame();
    void stoppingWhileSortingLeavesCopiedPhotosSorted();
    void telescopeIsNeverChanged();
    void secondImportCopiesOnlyNewPhotos();
    void rejectedPhotosAreNotCopiedAgain();
    void unwantedJpegsAreNotCopied();
    void jpegsCanStayWhereTheyAre();
    void sortsPhotosAlreadyHere();
    void familyPicturesAreLeftAlone();
    void nothingIsOverwritten();
    void rejectedMarksFollowThePhoto();
    void exactCopiesWaitForAnAnswer();
    void copiesNumberedEarlierAreFound();
    void waitingCopiesAreNotScanned();
    void calibrationUsesSirilsNames();
    void mixedFoldersAreDividedByObject();
    void unnamedMixedFoldersGetOneFolderPerObject();
    void unclearPhotosStayPut();
    void dangerousPlacesAreRefused();
    void stoppingLeavesEverythingWhole();
    void worksInTheBackground();
    void copyingNeverReplacesAFile();
    void aNumberedPhotoIsNotCopiedAgain();
    void unfinishedPhotosAreLeftForLater();
    void stacksReachTheirFolderAfterAStop();
    void sameNameAndSizeIsStillCompared();
    void photosMovedToAnotherObjectAreNotCopiedAgain();
    void anOldMarkDoesNotRejectANewPhoto();
    void aSortedFolderIsNotSortedInsideItself();
    void aLargeCopyStopsAtOnce();
    void movingToAnotherDiskCanStop();
    void stoppingAtAnyMomentLosesNothing();
    void stoppingCopiesLeavesTheRestWaiting();
    void countingStops();
    void aStopCountsForOneJobOnly();

private:
    QScopedPointer<QTemporaryDir> m_dir;
    QString m_scope, m_photos, m_jpegs;
    QAtomicInt m_go { 0 };

    static bool put(const QString &path, const QByteArray &bytes);
    static QStringList tree(const QString &folder);
    QVariantMap run(const QString &source, const QString &jpegs, bool sort = true);
    bool telescope();
};

bool TestIntake::put(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}

QStringList TestIntake::tree(const QString &folder)
{
    QStringList out;
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.endsWith("meridian-sort-log.txt")) out << QDir(folder).relativeFilePath(path);
    }
    out.sort();
    return out;
}

QVariantMap TestIntake::run(const QString &source, const QString &jpegs, bool sort)
{
    return PhotoIntake::run(source, m_photos, jpegs, sort, m_go, [](const QString &, const QString &, int, int) {});
}

bool TestIntake::telescope()
{
    return SyntheticFits::write(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit", {})
        && SyntheticFits::write(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_2.fit", {})
        && put(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg", "one")
        && put(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_1_thn.jpg", "small")
        && SyntheticFits::write(m_scope + "/M 42/Stacked_2_M 42_10.0s.fit", {})
        && put(m_scope + "/M 42/Stacked_2_M 42_10.0s.jpg", "stack")
        && SyntheticFits::write(m_scope + "/NGC 7000_sub/Light_NGC 7000_10.0s_1.fit", {});
}

void TestIntake::init()
{
    m_dir.reset(new QTemporaryDir);
    m_go.storeRelaxed(0);
    m_scope  = m_dir->filePath("telescope/MyWorks");
    m_photos = m_dir->filePath("computer/MyWorks");
    m_jpegs  = m_dir->filePath("computer/MyWorks JPEGs");
    QVERIFY(QDir().mkpath(m_dir->filePath("computer")));
    QVERIFY(telescope());
}

void TestIntake::foldersAreNamedPlainly()
{
    QCOMPARE(PhotoIntake::photosFolderIn("/home/a/Space"), QString("/home/a/Space/MyWorks"));
    QCOMPARE(PhotoIntake::photosFolderIn("/home/a/MyWorks/"), QString("/home/a/MyWorks"));
    QCOMPARE(PhotoIntake::jpegFolderFor("/home/a/MyWorks/"), QString("/home/a/MyWorks JPEGs"));
    for (const QString &path : { QString("/home/a/M 42 #1 100%"), QString::fromUtf8("/home/José/Fotos") })
        QCOMPARE(PhotoIntake::folderUrl(path).toLocalFile(), path);
}

void TestIntake::surveyCountsWithoutTouching()
{
    const QStringList before = tree(m_dir->path());
    const QVariantMap found = PhotoIntake::survey(m_scope, m_photos, m_go);
    QCOMPARE(found["photos"].toInt(), 4);
    QCOMPARE(found["objects"].toInt(), 2);
    QCOMPARE(found["jpegs"].toInt(), 3);
    QCOMPARE(found["newFiles"].toInt(), 4);
    QCOMPARE(tree(m_dir->path()), before);
}

void TestIntake::copySortsAndSeparatesJpegs()
{
    const QVariantMap result = run(m_scope, "separate");
    QCOMPARE(result["problem"].toString(), QString());
    QCOMPARE(result["copied"].toInt(), 7);
    QCOMPARE(result["sorted"].toInt(), 3);
    QCOMPARE(tree(m_photos), QStringList({ "M 42/Stacked_2_M 42_10.0s.fit",
                                           "M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit",
                                           "M 42_sub/lights/Light_M 42_10.0s_IRCUT_2.fit",
                                           "NGC 7000_sub/lights/Light_NGC 7000_10.0s_1.fit" }));
    QCOMPARE(tree(m_jpegs), QStringList({ "M 42/Stacked_2_M 42_10.0s.jpg",
                                          "M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg",
                                          "M 42_sub/Light_M 42_10.0s_IRCUT_1_thn.jpg" }));
}

void TestIntake::sortingWhileCopyingEndsTheSame_data()
{
    QTest::addColumn<QString>("jpegs");
    QTest::newRow("separate") << "separate";
    QTest::newRow("trash") << "trash";
    QTest::newRow("keep") << "keep";
}

void TestIntake::sortingWhileCopyingEndsTheSame()
{
    QFETCH(QString, jpegs);
    const QString one = "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit";
    SyntheticFits::Frame dark, unclear;
    dark.imageType = "Dark";
    unclear.imageType = "";
    QVERIFY(put(m_scope + one + ".mrj", "{}"));
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/Stacked_2_M 42.fit", {}));
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/cap_on.fit", dark));
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/picture.fit", unclear));
    QVERIFY(SyntheticFits::write(m_scope + "/M 31/lights/Light_done.fit", {}));
    QFile whole(m_scope + one);
    QVERIFY(whole.open(QIODevice::ReadOnly));
    const QByteArray half = whole.read(whole.size() / 2);
    QVERIFY(put(m_photos + one, half));
    const QStringList before = tree(m_scope);

    const QString other = m_dir->filePath("other/MyWorks");
    QVERIFY(put(other + one, half));
    const auto quiet = [](const QString &, const QString &, int, int) {};
    const QVariantMap after = PhotoIntake::run(m_scope, other, jpegs, true, m_go, quiet);
    const QVariantMap during = PhotoIntake::run(m_scope, m_photos, jpegs, true, m_go, quiet, true);

    QCOMPARE(tree(m_photos), tree(other));
    QCOMPARE(tree(m_jpegs), tree(PhotoIntake::jpegFolderFor(other)));
    for (const QString &count : { QString("copied"), QString("sorted"), QString("stacks"), QString("unsure"), QString("failed") })
        QCOMPARE(during[count].toInt(), after[count].toInt());
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit.mrj"));
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/Stacked/Stacked_2_M 42.fit"));
    QCOMPARE(tree(m_scope), before);
    QCOMPARE(PhotoIntake::run(m_scope, m_photos, jpegs, true, m_go, quiet, true)["copied"].toInt(), 0);
}

void TestIntake::stoppingWhileSortingLeavesCopiedPhotosSorted()
{
    for (const bool during : { false, true }) {
        const QString photos = m_dir->filePath(during ? "during/MyWorks" : "after/MyWorks");
        m_go.storeRelaxed(0);
        const QVariantMap result = PhotoIntake::run(m_scope, photos, "trash", true, m_go,
            [&](const QString &phase, const QString &, int done, int) {
                if (phase == "copy" && done == 2) m_go.storeRelaxed(1);
            }, during);
        QVERIFY(result["cancelled"].toBool());
        QCOMPARE(tree(photos).filter("/lights/").size(), during ? 1 : 0);
        QCOMPARE(tree(photos).filter("/Light_").size(), 1);
    }
    m_go.storeRelaxed(0);
}

void TestIntake::telescopeIsNeverChanged()
{
    const QStringList before = tree(m_scope);
    for (const QString &choice : { QString("separate"), QString("trash"), QString("keep") }) {
        run(m_scope, choice);
        QCOMPARE(tree(m_scope), before);
    }
}

void TestIntake::secondImportCopiesOnlyNewPhotos()
{
    run(m_scope, "separate");
    const QStringList photos = tree(m_photos), jpegs = tree(m_jpegs);
    QCOMPARE(PhotoIntake::survey(m_scope, m_photos, m_go)["newFiles"].toInt(), 0);
    QVariantMap again = run(m_scope, "separate");
    QCOMPARE(again["copied"].toInt(), 0);
    QCOMPARE(again["skipped"].toInt(), 7);
    QCOMPARE(tree(m_photos), photos);
    QCOMPARE(tree(m_jpegs), jpegs);

    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_3.fit", {}));
    again = run(m_scope, "separate");
    QCOMPARE(again["copied"].toInt(), 1);
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_3.fit"));
}

void TestIntake::rejectedPhotosAreNotCopiedAgain()
{
    run(m_scope, "separate");
    FileOrganizer organizer;
    QVERIFY(!organizer.rejectFile(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit").isEmpty());
    QCOMPARE(run(m_scope, "separate")["copied"].toInt(), 0);
}

void TestIntake::unwantedJpegsAreNotCopied()
{
    QCOMPARE(run(m_scope, "trash")["copied"].toInt(), 4);
    QVERIFY(!QFile::exists(m_jpegs));
    QVERIFY(tree(m_photos).filter(".jpg").isEmpty());
}

void TestIntake::jpegsCanStayWhereTheyAre()
{
    run(m_scope, "keep");
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg"));
    QVERIFY(!QFile::exists(m_jpegs));
}

void TestIntake::sortsPhotosAlreadyHere()
{
    QVERIFY(QDir().rename(m_scope, m_photos));
    const QVariantMap result = run({}, "separate");
    QCOMPARE(result["sorted"].toInt(), 3);
    QCOMPARE(result["jpegsMoved"].toInt(), 3);
    QVERIFY(QFile::exists(m_jpegs + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg"));
    QVERIFY(tree(m_photos).filter(".jpg").isEmpty());
    QCOMPARE(run({}, "separate")["sorted"].toInt(), 0);
}

void TestIntake::familyPicturesAreLeftAlone()
{
    QVERIFY(QDir().rename(m_scope, m_photos));
    const QString family = m_photos + "/Holiday/beach.jpg";
    QVERIFY(put(family, "beach"));
    QCOMPARE(PhotoIntake::survey({}, m_photos, m_go)["otherJpegs"].toInt(), 1);
    run({}, "separate");
    QVERIFY(QFile::exists(family));
    run({}, "trash");
    QVERIFY(QFile::exists(family));
}

void TestIntake::nothingIsOverwritten()
{
    QVERIFY(QDir().rename(m_scope, m_photos));
    const QString taken = m_jpegs + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg";
    QVERIFY(put(taken, "an older picture"));
    run({}, "separate");
    QCOMPARE(QFileInfo(taken).size(), 16);
    QCOMPARE(QFileInfo(m_jpegs + "/M 42_sub/Light_M 42_10.0s_IRCUT_1_2.jpg").size(), 3);
}

void TestIntake::exactCopiesWaitForAnAnswer()
{
    const QString photo = "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit", sorted = "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit";
    const QString waiting = PathRules::waitingCopiesFor(m_photos), kept = PathRules::keptCopiesFor(m_photos);
    run(m_scope, "separate");
    QCOMPARE(PhotoIntake::waitingCopies({ m_photos })["count"].toInt(), 0);

    for (int round = 0; round < 2; ++round) {
        QVERIFY(QFile::copy(m_photos + sorted, m_photos + photo));
        QVERIFY(put(m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg", "one"));
        const QVariantMap result = run({}, "separate");
        QCOMPARE(result["duplicates"].toInt(), 2);
        QCOMPARE(result["sorted"].toInt(), 0);
        QCOMPARE(result["failed"].toInt(), 0);
        QVERIFY(QFile::exists(m_photos + sorted) && !QFile::exists(m_photos + photo));
        QVERIFY(!QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1_2.fit"));
        const QVariantMap copies = PhotoIntake::waitingCopies({ "", "/nowhere", m_photos });
        QCOMPARE(copies["count"].toInt(), 2);
        QCOMPARE(copies["folder"].toString(), waiting);
        QCOMPARE(copies["photosFolder"].toString(), m_photos);
        QCOMPARE(run({}, "separate")["duplicates"].toInt(), 0);
        QVERIFY(PhotoIntake::settle(m_photos, false));
        QVERIFY(!QFileInfo::exists(waiting));
        QCOMPARE(tree(kept).size(), 2 * (round + 1));
    }
    QVERIFY(!PhotoIntake::settle(m_photos, false));

    QVERIFY(QFile::copy(m_photos + sorted, m_photos + photo));
    QFile changed(m_photos + photo);
    QVERIFY(changed.open(QIODevice::ReadWrite) && changed.seek(changed.size() - 1));
    char last;
    QVERIFY(changed.peek(&last, 1) == 1);
    last ^= 1;
    QCOMPARE(changed.write(&last, 1), 1);
    changed.close();
    const QVariantMap result = run({}, "separate");
    QCOMPARE(result["duplicates"].toInt(), 0);
    QCOMPARE(result["sorted"].toInt(), 1);
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1_2.fit"));
}

void TestIntake::copiesNumberedEarlierAreFound()
{
    run(m_scope, "separate");
    const QString lights = m_photos + "/M 42_sub/lights/";
    QVERIFY(QFile::copy(lights + "Light_M 42_10.0s_IRCUT_1.fit", lights + "Light_M 42_10.0s_IRCUT_1_2.fit"));
    SyntheticFits::Frame other;
    other.imageType = "Dark";
    QVERIFY(SyntheticFits::write(lights + "Light_M 42_10.0s_IRCUT_2_2.fit", other));
    QCOMPARE(run({}, "separate")["duplicates"].toInt(), 1);
    QVERIFY(QFile::exists(lights + "Light_M 42_10.0s_IRCUT_1.fit") && !QFile::exists(lights + "Light_M 42_10.0s_IRCUT_1_2.fit"));
    QVERIFY(QFile::exists(lights + "Light_M 42_10.0s_IRCUT_2_2.fit"));
}

void TestIntake::waitingCopiesAreNotScanned()
{
    run(m_scope, "separate");
    QVERIFY(QFile::copy(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit", m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit"));
    QCOMPARE(run({}, "separate")["duplicates"].toInt(), 1);
    QVERIFY(SyntheticFits::write(m_dir->filePath("computer/My Duplicates/a.fit"), {}));
    for (int round = 0; round < 2; ++round) {
        FitsScanner scanner;
        scanner.addDirectory(m_dir->filePath("computer"));
        QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
        scanner.scanDirectories();
        QVERIFY(done.wait(10000));
        QCOMPARE(done.first().at(0).toList().size(), 4);
        QCOMPARE(scanner.listFitsFiles().filter("(not decided)").size(), 0);
        if (round == 0) {
            PhotoIntake intake;
            QSignalSpy settled(&intake, &PhotoIntake::copiesSettled);
            intake.settleCopies(m_photos, false);
            QVERIFY(settled.wait(10000));
            QCOMPARE(settled.first(), QVariantList({ true, false, PathRules::keptCopiesFor(m_photos), false }));
        }
    }
}

void TestIntake::rejectedMarksFollowThePhoto()
{
    QVERIFY(QDir().rename(m_scope, m_photos));
    QVERIFY(put(m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit.mrj", "{\"rejected\":true}"));
    run({}, "keep");
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit.mrj"));
    QVERIFY(!QFile::exists(m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit.mrj"));
}

void TestIntake::calibrationUsesSirilsNames()
{
    for (const QString &type : { QString("Dark"), QString("Flat"), QString("Bias"), QString("Light") }) {
        SyntheticFits::Frame frame;
        frame.imageType = type;
        QVERIFY(SyntheticFits::write(m_photos + "/M 31/" + type.toLower() + "_a.fit", frame));
    }
    QVERIFY(SyntheticFits::write(m_photos + "/M 31/Stacked_9_M 31.fit", {}));
    run({}, "keep");
    QCOMPARE(tree(m_photos), QStringList({ "M 31/Stacked/Stacked_9_M 31.fit", "M 31/biases/bias_a.fit",
                                           "M 31/darks/dark_a.fit", "M 31/flats/flat_a.fit",
                                           "M 31/lights/light_a.fit" }));
}

void TestIntake::mixedFoldersAreDividedByObject()
{
    SyntheticFits::Frame stray;
    stray.object = "M 31";
    QVERIFY(QDir().rename(m_scope, m_photos));
    QVERIFY(SyntheticFits::write(m_photos + "/M 42_sub/Light_stray.fit", stray));
    QVERIFY(put(m_photos + "/M 42_sub/Light_stray.fit.mrj", "{}"));
    QVERIFY(put(m_photos + "/M 42_sub/Light_stray_thn.jpg", "tiny"));
    run({}, "separate");
    QVERIFY(QFile::exists(m_photos + "/M 31/lights/Light_stray.fit"));
    QVERIFY(QFile::exists(m_photos + "/M 31/lights/Light_stray.fit.mrj"));
    QVERIFY(QFile::exists(m_jpegs + "/M 31/Light_stray_thn.jpg"));
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit"));
    QVERIFY(QFile::exists(m_jpegs + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg"));
}

void TestIntake::unnamedMixedFoldersGetOneFolderPerObject()
{
    SyntheticFits::Frame one, two, three, dark;
    one.object = "M 31";
    two.object = "NGC 1/2";
    three.object = "";
    dark.object = "M 31";
    dark.imageType = "Dark";
    QVERIFY(SyntheticFits::write(m_photos + "/Night 1/a.fit", one));
    QVERIFY(SyntheticFits::write(m_photos + "/Night 1/b.fit", two));
    QVERIFY(SyntheticFits::write(m_photos + "/Night 1/c.fit", three));
    QVERIFY(SyntheticFits::write(m_photos + "/Night 1/dark.fit", dark));
    run({}, "keep");
    QCOMPARE(tree(m_photos), QStringList({ "Night 1/M 31/lights/a.fit", "Night 1/NGC 1-2/lights/b.fit",
                                           "Night 1/darks/dark.fit", "Night 1/lights/c.fit" }));
}

void TestIntake::unclearPhotosStayPut()
{
    SyntheticFits::Frame frame;
    frame.imageType = "";
    const QString path = m_photos + "/M 31/picture.fit";
    QVERIFY(SyntheticFits::write(path, frame));
    QCOMPARE(run({}, "keep")["unsure"].toInt(), 1);
    QVERIFY(QFile::exists(path));
}

void TestIntake::dangerousPlacesAreRefused()
{
    QVERIFY(!PhotoIntake::problemWith({}, {}).isEmpty());
    QVERIFY(!PhotoIntake::problemWith({}, "/").isEmpty());
    QVERIFY(!PhotoIntake::problemWith({}, QDir::homePath()).isEmpty());
    QVERIFY(!PhotoIntake::problemWith(m_scope, m_scope).isEmpty());
    QVERIFY(!PhotoIntake::problemWith(m_scope, m_scope + "/M 42/MyWorks").isEmpty());
    QVERIFY(!PhotoIntake::problemWith(m_scope, QFileInfo(m_scope).absolutePath()).isEmpty());
    QVERIFY(!PhotoIntake::problemWith(m_dir->filePath("gone"), m_photos).isEmpty());
    QVERIFY(PhotoIntake::problemWith(m_scope, m_photos).isEmpty());
}

void TestIntake::stoppingLeavesEverythingWhole()
{
    const QStringList before = tree(m_scope);
    int steps = 0;
    const QVariantMap result = PhotoIntake::run(m_scope, m_photos, "separate", true, m_go,
        [&](const QString &, const QString &, int, int) { if (++steps == 3) m_go.storeRelaxed(1); });
    QVERIFY(result["cancelled"].toBool());
    QCOMPARE(tree(m_scope), before);
    QVERIFY(tree(m_dir->filePath("computer")).filter(".part").isEmpty());
    m_go.storeRelaxed(0);
    run(m_scope, "separate");
    QCOMPARE(tree(m_photos).size(), 4);
    QCOMPARE(tree(m_jpegs).size(), 3);
}

void TestIntake::worksInTheBackground()
{
    PhotoIntake intake;
    intake.look(m_scope, m_photos);
    QTRY_VERIFY(!intake.looking());
    QCOMPARE(intake.found()["photos"].toInt(), 4);
    QSignalSpy done(&intake, &PhotoIntake::finished);
    intake.start(m_scope, m_photos, "separate", true);
    QVERIFY(intake.working());
    QTRY_COMPARE(done.size(), 1);
    QVERIFY(!intake.working());
    QCOMPARE(intake.result()["sorted"].toInt(), 3);
}

void TestIntake::copyingNeverReplacesAFile()
{
    const QString mine = m_photos + "/M 42/Stacked_2_M 42_10.0s.fit", notes = m_photos + "/M 42/notes.txt";
    const QString picture = m_jpegs + "/M 42/Stacked_2_M 42_10.0s.jpg";
    QVERIFY(put(mine, "my own version") && put(notes, "my notes") && put(picture, "my edited picture"));
    QVERIFY(put(m_scope + "/M 42/notes.txt", "telescope"));
    run(m_scope, "separate");
    QCOMPARE(QFileInfo(mine).size(), 14);
    QCOMPARE(QFileInfo(notes).size(), 8);
    QCOMPARE(QFileInfo(picture).size(), 17);
    QVERIFY(QFile::exists(m_photos + "/M 42/Stacked_2_M 42_10.0s_2.fit"));
    const QStringList after = tree(m_dir->path());
    const QVariantMap again = run(m_scope, "separate");
    QCOMPARE(again["copied"].toInt(), 0);
    QCOMPARE(again["duplicates"].toInt(), 0);
    QCOMPARE(tree(m_dir->path()), after);
}

void TestIntake::aNumberedPhotoIsNotCopiedAgain()
{
    QVERIFY(put(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit", "another photo"));
    QCOMPARE(run(m_scope, "keep")["copied"].toInt(), 7);
    const QStringList after = tree(m_dir->path());
    QVERIFY(after.contains("computer/MyWorks/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1_2.fit"));
    for (int i = 0; i < 2; ++i) QCOMPARE(run(m_scope, "keep")["copied"].toInt(), 0);
    QCOMPARE(tree(m_dir->path()), after);
}

void TestIntake::unfinishedPhotosAreLeftForLater()
{
    const QString old = m_scope + "/NGC 7000_sub/Light_NGC 7000_10.0s_1.fit";
    QFile file(old);
    QVERIFY(file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTime().addSecs(-600), QFileDevice::FileModificationTime));
    file.close();
    PhotoIntake intake;
    QSignalSpy done(&intake, &PhotoIntake::finished);
    intake.start(m_scope, m_photos, "trash", true, false, true);
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(intake.result()["copied"].toInt(), 1);
    QCOMPARE(intake.result()["waiting"].toInt(), 3);
    QCOMPARE(tree(m_photos), QStringList({ "NGC 7000_sub/lights/Light_NGC 7000_10.0s_1.fit" }));
    QVERIFY(QFileInfo(m_photos + "/NGC 7000_sub/lights/Light_NGC 7000_10.0s_1.fit").lastModified().secsTo(QDateTime::currentDateTime()) > 500);
}

void TestIntake::stacksReachTheirFolderAfterAStop()
{
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/Stacked_9_M 42.fit", {}));
    PhotoIntake::run(m_scope, m_photos, "trash", true, m_go, [&](const QString &, const QString &file, int, int) {
        if (file.startsWith("Stacked_9")) m_go.storeRelaxed(1);
    }, true);
    m_go.storeRelaxed(0);
    PhotoIntake::run(m_scope, m_photos, "trash", true, m_go, [](const QString &, const QString &, int, int) {}, true);
    QVERIFY(QFile::exists(m_photos + "/M 42_sub/Stacked/Stacked_9_M 42.fit"));
    QVERIFY(QFile::exists(m_photos + "/M 42/Stacked_2_M 42_10.0s.fit"));
}

void TestIntake::sameNameAndSizeIsStillCompared()
{
    SyntheticFits::Frame other;
    other.noiseSeed = 77;
    QVERIFY(SyntheticFits::write(m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit", other));
    QCOMPARE(run(m_scope, "trash")["copied"].toInt(), 4);
    QVERIFY(PhotoIntake::sameContents(m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit",
                                      m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1_2.fit"));
}

void TestIntake::photosMovedToAnotherObjectAreNotCopiedAgain()
{
    SyntheticFits::Frame other;
    other.object = "M 13";
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/Light_M 13_1.fit", other) && put(m_scope + "/M 42_sub/Light_M 13_1.jpg", "thirteen"));
    QVERIFY(QDir().mkpath(m_photos + "/M 42_sub"));
    for (const QString &file : tree(m_scope + "/M 42_sub"))
        QVERIFY(QFile::copy(m_scope + "/M 42_sub/" + file, m_photos + "/M 42_sub/" + file));
    run({}, "separate");
    QVERIFY(QFile::exists(m_photos + "/M 13/lights/Light_M 13_1.fit"));
    run(m_scope, "separate");
    QCOMPARE(tree(m_photos).filter("M 13").size(), 1);
    QCOMPARE(tree(m_jpegs).filter("M 13").size(), 1);
}

void TestIntake::anOldMarkDoesNotRejectANewPhoto()
{
    const QString photo = m_photos + "/M 42_sub/lights/Light_M 42_10.0s_IRCUT_1.fit";
    const QString loose = m_photos + "/M 42/Stacked_2_M 42_10.0s.fit";
    QVERIFY(put(photo + ".mrj", "{}") && put(loose + ".mrj", "{}"));
    run(m_scope, "trash");
    QVERIFY(QFile::exists(photo) && !QFile::exists(photo + ".mrj"));
    QVERIFY(QFile::exists(loose) && !QFile::exists(loose + ".mrj"));
}

void TestIntake::aSortedFolderIsNotSortedInsideItself()
{
    m_photos = m_dir->filePath("computer/lights");
    QVERIFY(SyntheticFits::write(m_photos + "/a.fit", {}));
    run({}, "keep");
    QCOMPARE(tree(m_photos), QStringList({ "a.fit" }));
}

void TestIntake::aLargeCopyStopsAtOnce()
{
    const QString large = m_dir->filePath("large.fit"), target = m_dir->filePath("copy.fit");
    QFile file(large);
    QVERIFY(file.open(QIODevice::WriteOnly));
    if (!file.resize(16LL * 1024 * 1024 * 1024)) QSKIP("This drive cannot hold sparse files");
    file.close();
    QVERIFY(put(target, "earlier"));
    QElapsedTimer since;
    std::thread presser([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        since.start();
        m_go.storeRelaxed(1);
    });
    const bool copied = PhotoIntake::copyWhole(large, target, &m_go);
    const qint64 took = since.elapsed();
    presser.join();
    QVERIFY(!copied);
    QVERIFY2(took < 500, qPrintable(QString("%1 ms").arg(took)));
    QVERIFY(!QFile::exists(target + ".part"));
    QCOMPARE(QFileInfo(target).size(), 7);
}

void TestIntake::movingToAnotherDiskCanStop()
{
    QTemporaryDir other("/dev/shm/meridian-XXXXXX");
    if (!other.isValid() || QStorageInfo(other.path()).device() == QStorageInfo(m_dir->path()).device()
            || QStorageInfo(other.path()).rootPath() == QStorageInfo(m_dir->path()).rootPath()) QSKIP("Only with a second disk");
    const QString photo = m_scope + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.fit", target = other.filePath("a.fit");
    const QDateTime taken = QFileInfo(photo).lastModified();
    m_go.storeRelaxed(1);
    QVERIFY(!PhotoIntake::moveFile(photo, target, &m_go));
    QVERIFY(QFile::exists(photo) && QDir(other.path()).isEmpty());
    m_go.storeRelaxed(0);
    QVERIFY(PhotoIntake::moveFile(photo, target, &m_go));
    QVERIFY(!QFile::exists(photo) && QFile::exists(target));
    QCOMPARE(QFileInfo(target).lastModified(), taken);
    QVERIFY(put(photo, "new") && !PhotoIntake::moveFile(photo, target, &m_go));
    QVERIFY(QFileInfo(target).size() > 3 && QFile::exists(photo));
}

void TestIntake::stoppingAtAnyMomentLosesNothing()
{
    for (int i = 0; i < 12; ++i) {
        SyntheticFits::Frame frame;
        frame.noiseSeed = 100 + i;
        QVERIFY(SyntheticFits::write(m_scope + QString("/M 13_sub/Light_M 13_%1.fit").arg(i), frame));
        QVERIFY(put(m_scope + QString("/M 13_sub/Light_M 13_%1.jpg").arg(i), QByteArray::number(i)));
    }
    const QStringList before = tree(m_scope);
    run(m_scope, "separate");
    const QStringList photos = tree(m_photos), jpegs = tree(m_jpegs);
    int stops = 0;
    for (int round = 0; round < 15; ++round) {
        QVERIFY(QDir(m_dir->filePath("computer")).removeRecursively() && QDir().mkpath(m_dir->filePath("computer")));
        PhotoIntake intake;
        QSignalSpy done(&intake, &PhotoIntake::finished);
        for (int press = 0; press < 4; ++press) {
            intake.start(m_scope, m_photos, "separate", true, round % 2);
            if (press > 0) QTest::qWait(int(QRandomGenerator::global()->bounded(25)));
            QElapsedTimer since;
            since.start();
            intake.cancel();
            QTRY_COMPARE(done.size(), press + 1);
            QVERIFY(since.elapsed() < 500);
            stops += intake.result()["cancelled"].toBool();
            QCOMPARE(intake.result()["failed"].toInt(), 0);
            QCOMPARE(tree(m_scope), before);
            QVERIFY(tree(m_dir->filePath("computer")).filter(".part").isEmpty());
        }
        intake.start(m_scope, m_photos, "separate", true);
        QTRY_COMPARE(done.size(), 5);
        QCOMPARE(tree(m_photos), photos);
        QCOMPARE(tree(m_jpegs), jpegs);
        QCOMPARE(PhotoIntake::waitingCopies({ m_photos })["count"].toInt(), 0);
        for (const QString &file : photos.filter("M 13"))
            QVERIFY(PhotoIntake::sameContents(m_photos + "/" + file, m_scope + "/" + QString(file).remove("lights/")));
    }
    QVERIFY2(stops >= 15, qPrintable(QString("only %1 stops").arg(stops)));
}

void TestIntake::stoppingCopiesLeavesTheRestWaiting()
{
    const QString waiting = PathRules::waitingCopiesFor(m_photos), kept = PathRules::keptCopiesFor(m_photos);
    QVERIFY(QDir().mkpath(m_photos) && put(kept + "/earlier.fit", "earlier"));
    for (int i = 0; i < 600; ++i) QVERIFY(put(waiting + QString("/M %1/a%2.fit").arg(i % 7).arg(i), QByteArray::number(i)));
    PhotoIntake intake;
    QSignalSpy settled(&intake, &PhotoIntake::copiesSettled);
    int stops = 0;
    for (int press = 0; press < 200 && QFileInfo::exists(waiting); ++press) {
        intake.settleCopies(m_photos, false);
        QVERIFY(intake.settling());
        if (press > 0 && press < 30) QTest::qWait(int(QRandomGenerator::global()->bounded(4)));
        if (press < 30) intake.cancel();
        QTRY_COMPARE(settled.size(), press + 1);
        QVERIFY(!intake.settling());
        const bool worked = settled.last()[0].toBool(), stopped = settled.last()[3].toBool();
        QVERIFY(worked != stopped);
        stops += stopped;
        const int left = PhotoIntake::waitingCopies({ m_photos })["count"].toInt();
        QCOMPARE(left == 0, worked);
        QCOMPARE(left + int(tree(kept).size()), 601);
    }
    QVERIFY(stops > 0);
    QCOMPARE(tree(kept).size(), 601);
    intake.cancel();
    QVERIFY(put(waiting + "/b.fit", "b"));
    intake.settleCopies(m_photos, false);
    QTRY_VERIFY(!intake.settling());
    QVERIFY(settled.last()[0].toBool());
}

void TestIntake::countingStops()
{
    for (int i = 0; i < 3000; ++i) QVERIFY(put(m_scope + QString("/M %1/x%2.fit").arg(i % 9).arg(i), "x"));
    PhotoIntake intake;
    intake.look(m_scope, m_photos);
    QTest::qWait(2);
    intake.cancel();
    QVERIFY(!intake.looking());
    QVERIFY(intake.found()["cancelled"].toBool() || intake.found()["photos"].toInt() == 3004);
    intake.look(m_scope, m_photos);
    intake.cancel();
    intake.look(m_scope, m_photos);
    QTRY_VERIFY(!intake.looking());
    QCOMPARE(intake.found()["photos"].toInt(), 3004);
    m_go.storeRelaxed(1);
    QVERIFY(PhotoIntake::survey(m_scope, m_photos, m_go)["cancelled"].toBool());
}

void TestIntake::aStopCountsForOneJobOnly()
{
    PhotoIntake intake;
    QSignalSpy done(&intake, &PhotoIntake::finished);
    intake.start(m_scope, m_photos, "separate", true);
    intake.cancel();
    QTRY_COMPARE(done.size(), 1);
    const int copied = intake.result()["copied"].toInt(), arrived = int(tree(m_photos).size());
    if (intake.result()["cancelled"].toBool()) QVERIFY2(copied >= arrived && copied <= 7, qPrintable(QString::number(copied)));
    else QCOMPARE(copied, 7);
    QVERIFY(QDir(m_photos).removeRecursively() || !QDir(m_photos).exists());
    intake.cancel();
    intake.start(m_scope, m_photos, "separate", true);
    QTRY_COMPARE(done.size(), 2);
    QVERIFY(!intake.result()["cancelled"].toBool());
    QCOMPARE(tree(m_photos).size(), 4);

    SyntheticFits::Frame frame;
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/later.fit", frame));
    QFile later(m_scope + "/M 42_sub/later.fit");
    QVERIFY(later.open(QIODevice::ReadWrite) && later.setFileTime(QDateTime::currentDateTime().addSecs(-600), QFileDevice::FileModificationTime));
    later.close();
    QSignalSpy checks(&intake, &PhotoIntake::checkingChanged);
    intake.keepUp(m_scope, m_photos, false);
    QVERIFY(intake.checking());
    QCOMPARE(checks.size(), 1);
    intake.cancel();
    QTest::qWait(300);
    QVERIFY(!intake.checking());
    QCOMPARE(checks.size(), 2);
    QCOMPARE(done.size(), 2);
    QVERIFY(!intake.working());
    const auto gap = connect(&intake, &PhotoIntake::checkingChanged, this, [&] { QVERIFY(intake.checking() || intake.working()); });
    intake.keepUp(m_scope, m_photos, false);
    QTRY_COMPARE(done.size(), 3);
    disconnect(gap);
    QCOMPARE(intake.result()["copied"].toInt(), 1);
}

void TestIntake::theBarCountsThePhotosBeingSorted()
{
    QTemporaryDir dir;
    const QDir photos(dir.path());
    QVERIFY(photos.mkpath("M 1_sub/lights"));
    for (int i = 0; i < 12; ++i) {
        if (i < 5) QVERIFY(SyntheticFits::write(photos.filePath(QString("M 1_sub/Light_%1.fit").arg(i)), {}));
        QVERIFY(SyntheticFits::write(photos.filePath(QString("M 1_sub/lights/Light_%1.fit").arg(i)), {}));
    }
    QList<int> steps, totals;
    QAtomicInt go;
    const QVariantMap result = PhotoIntake::run({}, dir.path(), "keep", true, go, [&](const QString &phase, const QString &, int done, int total) {
        if (phase == "sort") { steps << done; totals << total; }
    });
    QCOMPARE(result["duplicates"].toInt(), 5);
    QCOMPARE(steps, (QList<int> { 0, 1, 2, 3, 4 }));
    QCOMPARE(totals, QList<int>(5, 5));
    QDir(PathRules::waitingCopiesFor(dir.path())).removeRecursively();
}

QTEST_MAIN(TestIntake)
#include "tst_intake.moc"
