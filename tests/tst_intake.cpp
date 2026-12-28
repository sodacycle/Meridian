#include "fileorganizer.h"
#include "photointake.h"
#include "fitsscanner.h"
#include "pathrules.h"
#include "syntheticfits.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <atomic>
#include <chrono>
#include <thread>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

#ifdef Q_OS_WIN
constexpr int kStopLimit = 5000;
#else
constexpr int kStopLimit = 500;
#endif

class TestIntake : public QObject
{
    Q_OBJECT

private slots:
    void theBarCountsThePhotosBeingSorted();
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)));
    }
    void cleanupTestCase()
    {
        const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (data.contains(QLatin1String("/.qttest/"))) QDir(data + "/Trash").removeRecursively();
    }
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
    void skippedJpegsAreOnlyCounted();
    void copyingByItselfFollowsTheChoice_data();
    void copyingByItselfFollowsTheChoice();
    void leftJpegsGoToTheTrashWhenAsked();
    void movingLeftJpegsCanStop();
    void sortsPhotosAlreadyHere();
    void familyPicturesAreLeftAlone();
    void aVanishingTelescopeLeavesNoLockedPhotos();
    void lockedPhotosOpenAgain_data();
    void lockedPhotosOpenAgain();
    void copiesCanAlwaysBeChanged();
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
    void foldersLikeARealSeestar_data();
    void foldersLikeARealSeestar();
    void aLogIsCopiedOnce();
    void aGrownLogStaysOneFile_data();
    void aGrownLogStaysOneFile();
    void aChangedLogLandsBesideTheOld_data();
    void aChangedLogLandsBesideTheOld();
    void aLateChangeInALogIsNoticed();
    void otherFilesAreComparedWhole();
    void aLogGoneFromTheTelescopeStaysHere();
    void aNumberedLogKeepsGrowing_data();
    void aNumberedLogKeepsGrowing();
    void aNumberedLogOfAnotherStarIsLeftAlone();
    void aStoppedLogIsWhole();
    void aFailedLogKeepsTheOldOne();
    void aLogBeingWrittenIsLeftForLater();
    void countingAndCopyingAgreeAboutLogs();
    void measurementsAreCounted();

private:
    QScopedPointer<QTemporaryDir> m_dir;
    QString m_scope, m_photos, m_jpegs;
    QAtomicInt m_go { 0 };

    static bool put(const QString &path, const QByteArray &bytes);
    static QStringList tree(const QString &folder);
    QVariantMap run(const QString &source, const QString &jpegs, bool sort = true);
    bool telescope();
    static QByteArray lines(int from, int to);
    static QByteArray read(const QString &path);
    static bool age(const QString &path, int seconds);
    QVariantMap bring(bool during = false, int restSeconds = 0);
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

void TestIntake::skippedJpegsAreOnlyCounted()
{
    QVERIFY(run(m_scope, "skip")["copied"].toInt() == 4);
    QCOMPARE(run(m_scope, "skip")["jpegsLeft"].toInt(), 0);
    QVERIFY(tree(m_dir->filePath("computer")).filter(".jpg").isEmpty());

    const QString apart = m_jpegs + "/M 42_sub/Light_M 42_10.0s_IRCUT_1.jpg", beside = m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_2_thn.jpg";
    QVERIFY(put(apart, "12345") && put(beside, "123"));
    const QStringList others { m_photos + "/Holiday/beach.jpg", m_jpegs + "/Holiday/beach.jpg", m_photos + "/M 42_sub/me at the telescope.jpg",
                               m_photos + "/cover.jpg", m_dir->filePath("computer/Light_M 42.jpg") };
    for (const QString &other : others) QVERIFY(put(other, "family"));
    const QStringList before = tree(m_dir->filePath("computer")), there = tree(m_scope);
    const QVariantMap result = run(m_scope, "skip");
    QCOMPARE(result["jpegsLeft"].toInt(), 2);
    QCOMPARE(result["jpegsLeftBytes"].toLongLong(), 8);
    QCOMPARE(result["jpegsTrashed"].toInt() + result["jpegsMoved"].toInt(), 0);
    QStringList left = result["leftJpegs"].toStringList(), wanted { apart, beside };
    left.sort();
    wanted.sort();
    QCOMPARE(left, wanted);
    QCOMPARE(tree(m_dir->filePath("computer")), before);
    QCOMPARE(tree(m_scope), there);
    QVERIFY(!run(m_scope, "keep").contains("jpegsLeft"));
    QVERIFY(!run(m_scope, "separate").contains("jpegsLeft"));
}

void TestIntake::copyingByItselfFollowsTheChoice_data()
{
    QTest::addColumn<QString>("choice");
    QTest::addColumn<int>("jpegs");
    QTest::newRow("separate") << "separate" << 3;
    QTest::newRow("keep") << "keep" << 3;
    QTest::newRow("trash") << "trash" << 0;
}

void TestIntake::copyingByItselfFollowsTheChoice()
{
    QFETCH(QString, choice);
    QFETCH(int, jpegs);
    for (const QString &file : tree(m_scope)) {
        QFile old(m_scope + '/' + file);
        QVERIFY(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTime().addSecs(-600), QFileDevice::FileModificationTime));
    }
    const QString mine = m_photos + "/M 42_sub/Light_M 42_10.0s_IRCUT_9.jpg";
    QVERIFY(put(mine, "mine"));
    const QStringList there = tree(m_scope);
    PhotoIntake intake;
    QSignalSpy done(&intake, &PhotoIntake::finished);
    intake.keepUp(m_scope, m_photos, false, choice);
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(intake.result()["failed"].toInt(), 0);
    QCOMPARE(tree(m_photos).filter(".fit").size(), 4);
    QCOMPARE(QFile::exists(mine), choice == "trash");
    QCOMPARE(tree(m_jpegs).size(), jpegs + (choice == "trash" ? 0 : 1));
    QCOMPARE(intake.result()["jpegsTrashed"].toInt(), 0);
    QCOMPARE(intake.result()["jpegsLeft"].toInt(), choice == "trash" ? 1 : 0);
    QVERIFY(!intake.result().contains("leftJpegs"));
    QCOMPARE(tree(m_scope), there);
}

void TestIntake::leftJpegsGoToTheTrashWhenAsked()
{
    QStringList left;
    for (int i = 0; i < 5; ++i) left << m_jpegs + QString("/M 42_sub/Light_M 42_10.0s_IRCUT_%1.jpg").arg(i);
    const QString family = m_photos + "/M 42_sub/party.jpg";
    for (const QString &file : left + QStringList { family }) QVERIFY(put(file, "picture"));
    PhotoIntake intake;
    QSignalSpy done(&intake, &PhotoIntake::finished), trashed(&intake, &PhotoIntake::jpegsTrashed);
    intake.trashJpegs();
    QVERIFY(!intake.trashing());
    intake.start(m_scope, m_photos, "skip", true);
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(intake.result()["jpegsLeft"].toInt(), 5);
    const QStringList there = tree(m_scope), photos = tree(m_photos);

    intake.trashJpegs(m_dir->filePath("unplugged/MyWorks"));
    QTRY_COMPARE(trashed.size(), 1);
    QCOMPARE(trashed[0][0].toMap()["moved"].toInt(), 0);
    QCOMPARE(trashed[0][0].toMap()["jpegsLeft"].toInt(), 5);
    for (const QString &file : left) QVERIFY(QFile::exists(file));

    QVERIFY(put(m_jpegs + "/M 42_sub/Light_later.jpg", "later"));
    QVERIFY(QFile::remove(left.takeFirst()));
    intake.trashJpegs(m_scope);
    QVERIFY(intake.trashing());
    intake.start(m_scope, m_photos, "separate", true);
    QVERIFY(!intake.working());
    QTRY_COMPARE(trashed.size(), 2);
    QVERIFY(!intake.trashing());
    QCOMPARE(trashed[1][0].toMap()["moved"].toInt(), 4);
    QCOMPARE(trashed[1][0].toMap()["failed"].toInt(), 0);
    QCOMPARE(trashed[1][0].toMap()["jpegsLeft"].toInt(), 0);
    QCOMPARE(tree(m_jpegs), QStringList { "M 42_sub/Light_later.jpg" });
    QCOMPARE(tree(m_photos), photos);
    QCOMPARE(tree(m_scope), there);
}

void TestIntake::movingLeftJpegsCanStop()
{
    for (int i = 0; i < 120; ++i) QVERIFY(put(m_jpegs + QString("/M 42_sub/Light_%1.jpg").arg(i), "x"));
    PhotoIntake intake;
    QSignalSpy done(&intake, &PhotoIntake::finished), trashed(&intake, &PhotoIntake::jpegsTrashed);
    intake.start(m_scope, m_photos, "skip", true);
    QTRY_COMPARE(done.size(), 1);
    int moved = 0, stops = 0;
    for (int press = 0; press < 40 && !tree(m_jpegs).isEmpty(); ++press) {
        intake.trashJpegs();
        QVERIFY(intake.trashing());
        if (press < 20) {
            QTest::qWait(press % 8);
            intake.cancel();
        }
        QTRY_COMPARE_WITH_TIMEOUT(trashed.size(), press + 1, 30000);
        const QVariantMap result = trashed.last()[0].toMap();
        moved += result["moved"].toInt();
        stops += result["cancelled"].toBool();
        QCOMPARE(result["failed"].toInt(), 0);
        QCOMPARE(result["jpegsLeft"].toInt(), int(tree(m_jpegs).size()));
        QCOMPARE(moved + int(tree(m_jpegs).size()), 120);
    }
    QVERIFY(stops > 0);
    QCOMPARE(moved, 120);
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

void TestIntake::aVanishingTelescopeLeavesNoLockedPhotos()
{
#ifdef Q_OS_UNIX
    const QString drive = m_dir->filePath("drive"), away = m_dir->filePath("gone"), source = drive + "/a.fit", target = m_dir->filePath("copy.fit");
    const QDateTime taken = QDateTime::currentDateTime().addDays(-3);
    QVERIFY(QDir().mkpath(drive) && put(source, "photo"));
    QFile file(source);
    QVERIFY(file.open(QIODevice::ReadWrite) && file.setFileTime(taken, QFileDevice::FileModificationTime));
    file.close();
    int whole = 0;
    for (int i = 0; i < 20000; ++i) {
        std::atomic_bool ready = false;
        std::thread puller([&] {
            ready = true;
            const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(i % 200);
            while (std::chrono::steady_clock::now() < until) { }
            QDir().rename(drive, away);
        });
        while (!ready) { }
        const bool copied = PhotoIntake::copyWhole(source, target);
        puller.join();
        QVERIFY(QDir().rename(away, drive));
        QCOMPARE(QFile::exists(target), copied);
        if (!copied) continue;
        ++whole;
        QVERIFY2(QFile::permissions(target) == QFile::permissions(source), qPrintable(QString("round %1").arg(i)));
        QCOMPARE(QFileInfo(target).lastModified().toSecsSinceEpoch(), taken.toSecsSinceEpoch());
        QVERIFY(QFile::remove(target));
    }
    QVERIFY(whole > 0);
#endif
}

void TestIntake::copiesCanAlwaysBeChanged()
{
    const QString source = m_dir->filePath("fixed.fit"), target = m_dir->filePath("copy.fit");
    QVERIFY(put(source, "photo") && QFile::setPermissions(source, QFileDevice::ReadOwner));
    QVERIFY(PhotoIntake::copyWhole(source, target));
    QVERIFY(QFileInfo(target).isReadable() && QFileInfo(target).isWritable());
    QVERIFY(QFile::setPermissions(source, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
}

void TestIntake::lockedPhotosOpenAgain_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("with a time") << "Light_M 42_10.0s_IRCUT_20260110-040103.fit";
    QTest::newRow("without a time") << "Light_M 42_10.0s_IRCUT_77.fit";
}

void TestIntake::lockedPhotosOpenAgain()
{
#ifdef Q_OS_UNIX
    QFETCH(QString, name);
    QVERIFY(SyntheticFits::write(m_scope + "/M 42_sub/" + name, {}));
    run(m_scope, "separate");
    QDirIterator it(m_photos, { name }, QDir::Files, QDirIterator::Subdirectories);
    QVERIFY(it.hasNext());
    const QString photo = it.next();
    const QFileDevice::Permissions before = QFile::permissions(photo);
    QVERIFY(QFile::setPermissions(photo, {}));
    QCOMPARE(run(m_scope, "separate").value("copied").toInt(), 0);
    QCOMPARE(QFile::permissions(photo), before);
    QVERIFY(QFileInfo(photo).isReadable());
#endif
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
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), press + 1, 30000);
            QVERIFY(since.elapsed() < kStopLimit);
            stops += intake.result()["cancelled"].toBool();
            QCOMPARE(intake.result()["failed"].toInt(), 0);
            QCOMPARE(tree(m_scope), before);
            QVERIFY(tree(m_dir->filePath("computer")).filter(".part").isEmpty());
        }
        intake.start(m_scope, m_photos, "separate", true);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 5, 30000);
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

void TestIntake::foldersLikeARealSeestar_data()
{
    QTest::addColumn<QString>("jpegs");
    QTest::addColumn<bool>("sortWhileCopying");
    QTest::newRow("separate") << "separate" << false;
    QTest::newRow("separate, sorted while copying") << "separate" << true;
    QTest::newRow("trash") << "trash" << false;
    QTest::newRow("keep") << "keep" << false;
}

void TestIntake::foldersLikeARealSeestar()
{
    QFETCH(QString, jpegs);
    QFETCH(bool, sortWhileCopying);
    QVERIFY(QDir(m_scope).removeRecursively());
    const QString light = "M 42_sub/Light_M 42_10.0s_LP_20260110-201501", stack = "M 42/Stacked_5_M 42_10.0s_LP_20260110-203044",
                  restacked = "M 42/DSO_Stacked_12_M 42_10.0s_20260111_091502",
                  tile = "M 42_mosaic_sub/Light_mosaic_M 42_30.0s_IRCUT_20260112-220709", mosaic = "M 42_mosaic/Stacked_3_mosaic_M 42_30.0s_IRCUT_20260112-223010",
                  named = "NGC 2244 Satellite Cluster_sub/Light_NGC 2244 Satellite Cluster_20.0s_LP_20260113-010203",
                  video = "Planetary_video/2026-01-14-213000-Jupiter";
    QStringList photos, pictures, others { video + "-RAW.avi", video + "-RAW.avi.txt", video + ".mp4" };
    for (const QString &photo : { light, stack, restacked, tile, mosaic, named }) {
        SyntheticFits::Frame frame;
        frame.object = photo == named ? "NGC 2244 Satellite Cluster" : "M 42";
        frame.noiseSeed = quint32(photos.size() + 1);
        QVERIFY(SyntheticFits::write(m_scope + '/' + photo + ".fit", frame));
        photos << photo + ".fit";
        pictures << photo + ".jpg" << photo + "_thn.jpg";
    }
    pictures << video + "-RAW_thn.jpg" << video + "_thn.jpg";
    for (const QString &file : pictures + others) QVERIFY(put(m_scope + '/' + file, file.toUtf8()));
    for (const char *empty : { "/../.Trash-1000/files", "/../.Trash-1000/info", "/../batch_stack_tmp" }) QVERIFY(QDir().mkpath(m_scope + empty));
    const QDateTime taken(QDate(2026, 1, 14), QTime(21, 30, 5, 970), QTimeZone::utc());
    for (const QString &file : photos + pictures + others) {
        QFile it(m_scope + '/' + file);
        QVERIFY(it.open(QIODevice::ReadWrite) && it.setFileTime(taken, QFileDevice::FileModificationTime));
    }
    const QStringList before = tree(m_scope);

    QVariantMap found = PhotoIntake::survey(m_scope, m_photos, m_go, 45);
    QCOMPARE(found["photos"].toInt(), 6);
    QCOMPARE(found["objects"].toInt(), 2);
    QCOMPARE(found["jpegs"].toInt(), 14);
    QCOMPARE(found["newFiles"].toInt(), 9);
    QCOMPARE(found["newJpegs"].toMap()["separate"].toInt(), 14);
    QCOMPARE(found["newJpegs"].toMap()["keep"].toInt(), 14);
    QCOMPARE(found["newJpegBytes"].toMap()["separate"].toLongLong(), found["jpegBytes"].toLongLong());

    const auto go = [&] { return PhotoIntake::run(m_scope, m_photos, jpegs, true, m_go, [](const QString &, const QString &, int, int) {}, sortWhileCopying, 45); };
    QVariantMap result = go();
    QCOMPARE(result["problem"].toString(), QString());
    QCOMPARE(result["failed"].toInt(), 0);
    QCOMPARE(result["unsure"].toInt(), 0);
    QCOMPARE(result["copied"].toInt(), jpegs == "trash" ? 9 : 23);
    QCOMPARE(result["sorted"].toInt(), 3);
    QStringList here = others, apart;
    for (const QString &photo : std::as_const(photos))
        here << (photo.contains("_sub/") ? QString(photo).replace("_sub/", "_sub/lights/") : photo);
    if (jpegs == "separate") apart = pictures;
    if (jpegs == "keep") here << pictures;
    here.sort();
    apart.sort();
    QCOMPARE(tree(m_photos), here);
    QCOMPARE(tree(m_jpegs), apart);
    QCOMPARE(tree(m_scope), before);
    for (const QString &file : std::as_const(here)) {
        const QString own = QString(file).remove("lights/");
        QVERIFY2(PhotoIntake::sameContents(m_photos + '/' + file, m_scope + '/' + own), qPrintable(file));
        QCOMPARE(QFileInfo(m_photos + '/' + file).lastModified(), QFileInfo(m_scope + '/' + own).lastModified());
    }

    found = PhotoIntake::survey(m_scope, m_photos, m_go, 45);
    QCOMPARE(found["newFiles"].toInt(), 0);
    if (jpegs != "trash") QCOMPARE(found["newJpegs"].toMap()[jpegs].toInt(), 0);
    else QCOMPARE(found["newJpegs"].toMap()["separate"].toInt(), 14);
    result = go();
    QCOMPARE(result["copied"].toInt() + result["sorted"].toInt() + result["failed"].toInt() + result["jpegsMoved"].toInt(), 0);
    QCOMPARE(result["skipped"].toInt(), jpegs == "trash" ? 9 : 23);
    QCOMPARE(tree(m_photos), here);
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

static const QString kLog = QStringLiteral("/Photometry/RR Lyr.csv");
static const QString kSecondLog = QStringLiteral("/Photometry/RR Lyr_2.csv");

QByteArray TestIntake::lines(int from, int to)
{
    QByteArray out;
    if (from == 0) out = "Name,Type,RA,DEC,Mag(obs),Mag(err),EXP,EXP start\n";
    for (int i = from; i < to; ++i)
        out += "RR Lyr,VAR,291.36,42.78,7." + QByteArray::number(1000 + i % 900) + ",0.02,10.0s," + QByteArray::number(20261019000000 + i) + '\n';
    return out;
}

QByteArray TestIntake::read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("missing");
}

bool TestIntake::age(const QString &path, int seconds)
{
    QFile file(path);
    return file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTime().addSecs(-seconds), QFileDevice::FileModificationTime);
}

QVariantMap TestIntake::bring(bool during, int restSeconds)
{
    return PhotoIntake::run(m_scope, m_photos, "separate", true, m_go, [](const QString &, const QString &, int, int) {}, during, restSeconds);
}

void TestIntake::aLogIsCopiedOnce()
{
    const QString among = "/M 42_sub/M 42.CSV";
    QVERIFY(put(m_scope + kLog, lines(0, 50)) && put(m_scope + among, lines(0, 3000)));
    QCOMPARE(bring()["copied"].toInt(), 9);
    QCOMPARE(read(m_photos + kLog), lines(0, 50));
    QCOMPARE(read(m_photos + among), lines(0, 3000));
    const QStringList after = tree(m_dir->path());
    for (const bool during : { false, true }) QCOMPARE(bring(during)["copied"].toInt(), 0);
    QCOMPARE(tree(m_dir->path()), after);
}

void TestIntake::aGrownLogStaysOneFile_data()
{
    QTest::addColumn<bool>("during");
    QTest::newRow("sorting afterwards") << false;
    QTest::newRow("sorting while copying") << true;
}

void TestIntake::aGrownLogStaysOneFile()
{
    QFETCH(bool, during);
    const QString among = "/M 42_sub/M 42.csv";
    for (const int count : { 20, 40, 3000, 6000 }) {
        QVERIFY(put(m_scope + kLog, lines(0, count)) && put(m_scope + among, lines(0, count + 1)));
        QCOMPARE(bring(during)["failed"].toInt(), 0);
        QCOMPARE(tree(m_photos).filter(".csv"), QStringList({ "M 42_sub/M 42.csv", "Photometry/RR Lyr.csv" }));
        QCOMPARE(read(m_photos + kLog), lines(0, count));
        QCOMPARE(read(m_photos + among), lines(0, count + 1));
    }
    QCOMPARE(bring(during)["copied"].toInt(), 0);
}

void TestIntake::aChangedLogLandsBesideTheOld_data()
{
    QTest::addColumn<QByteArray>("next");
    QTest::newRow("shorter") << lines(0, 10);
    QTest::newRow("started again") << lines(200, 220);
    QTest::newRow("earlier line changed") << lines(0, 90).replace("7.1005", "8.8888");
    QTest::newRow("same size") << lines(0, 50).replace("7.1005", "8.8888");
    QTest::newRow("emptied") << QByteArray();
}

void TestIntake::aChangedLogLandsBesideTheOld()
{
    QFETCH(QByteArray, next);
    QVERIFY(put(m_scope + kLog, lines(0, 50)));
    bring();
    QVERIFY(put(m_scope + kLog, next));
    QCOMPARE(bring()["copied"].toInt(), 1);
    QCOMPARE(read(m_photos + kLog), lines(0, 50));
    QCOMPARE(read(m_photos + kSecondLog), next);
    const QStringList after = tree(m_dir->path());
    for (const bool during : { false, true }) QCOMPARE(bring(during)["copied"].toInt(), 0);
    QCOMPARE(tree(m_dir->path()), after);
}

void TestIntake::aLateChangeInALogIsNoticed()
{
    const QByteArray first = lines(0, 3000);
    QByteArray second = first;
    second[second.size() - 5] = second.at(second.size() - 5) == '1' ? '2' : '1';
    QVERIFY(first.size() > 100 * 1024);
    QVERIFY(put(m_scope + kLog, first) && age(m_scope + kLog, 600));
    bring();
    QVERIFY(put(m_scope + kLog, second) && age(m_scope + kLog, 600));
    QCOMPARE(PhotoIntake::survey(m_scope, m_photos, m_go)["newFiles"].toInt(), 1);
    QCOMPARE(bring()["copied"].toInt(), 1);
    QCOMPARE(read(m_photos + kLog), first);
    QCOMPARE(read(m_photos + kSecondLog), second);
    QCOMPARE(bring()["copied"].toInt(), 0);
}

void TestIntake::otherFilesAreComparedWhole()
{
    const QString video = "/Lunar/Moon-RAW.avi";
    const QByteArray first(300 * 1024, 'a');
    QByteArray second = first;
    second[second.size() - 5] = 'b';
    QVERIFY(put(m_scope + video, first) && age(m_scope + video, 6000));
    bring();
    QCOMPARE(bring()["copied"].toInt(), 0);
    QVERIFY(age(m_photos + video, 60));
    QCOMPARE(bring()["copied"].toInt(), 0);
    QVERIFY(put(m_scope + video, second) && age(m_scope + video, 600));
    QCOMPARE(bring()["copied"].toInt(), 1);
    QCOMPARE(read(m_photos + video), first);
    QCOMPARE(read(m_photos + "/Lunar/Moon-RAW_2.avi"), second);
    QCOMPARE(bring()["copied"].toInt(), 0);
}

void TestIntake::aLogGoneFromTheTelescopeStaysHere()
{
    QVERIFY(put(m_scope + kLog, lines(0, 50)));
    const QStringList before = tree(m_scope);
    bring();
    QCOMPARE(tree(m_scope), before);
    QCOMPARE(read(m_scope + kLog), lines(0, 50));
    QVERIFY(QFile::remove(m_scope + kLog));
    for (const bool during : { false, true }) {
        bring(during);
        QCOMPARE(read(m_photos + kLog), lines(0, 50));
    }
}

void TestIntake::aNumberedLogKeepsGrowing_data()
{
    QTest::addColumn<QString>("numbered");
    QTest::addColumn<bool>("during");
    for (const bool during : { false, true })
        for (const char *name : { "/Photometry/RR Lyr_1.csv", "/Photometry/RR Lyr_2.csv", "/Photometry/RR Lyr_7.csv" })
            QTest::addRow("%s %d", name, during) << QString(name) << during;
}

void TestIntake::aNumberedLogKeepsGrowing()
{
    QFETCH(QString, numbered);
    QFETCH(bool, during);
    const QByteArray mine = lines(500, 700);
    bring(during);
    QVERIFY(put(m_photos + kLog, mine) && put(m_photos + numbered, lines(0, 20)));
    for (const int count : { 20, 40, 3000, 6000 }) {
        QVERIFY(put(m_scope + kLog, lines(0, count)));
        QCOMPARE(PhotoIntake::survey(m_scope, m_photos, m_go)["newFiles"].toInt(), count > 20 ? 1 : 0);
        bring(during);
        QCOMPARE(tree(m_photos).filter(".csv").size(), 2);
        QCOMPARE(read(m_photos + kLog), mine);
        QCOMPARE(read(m_photos + numbered), lines(0, count));
    }
    QCOMPARE(bring(during)["copied"].toInt(), 0);
}

void TestIntake::aNumberedLogOfAnotherStarIsLeftAlone()
{
    const QByteArray mine = lines(500, 700), start = lines(0, 0);
    QVERIFY(put(m_photos + kLog, mine));
    QVERIFY(put(m_scope + kSecondLog, start) && put(m_photos + kSecondLog, start));
    for (const int count : { 20, 40, 60 }) {
        QVERIFY(put(m_scope + kLog, lines(0, count)));
        bring();
        QCOMPARE(read(m_photos + kLog), mine);
        QCOMPARE(read(m_photos + kSecondLog), start);
        QCOMPARE(read(m_photos + "/Photometry/RR Lyr_3.csv"), lines(0, count));
        QCOMPARE(tree(m_photos).filter(".csv").size(), 3);
    }
    QCOMPARE(bring()["copied"].toInt(), 0);
}

void TestIntake::aStoppedLogIsWhole()
{
    const QByteArray old = lines(0, 40000), grown = lines(0, 160000);
    int kept = 0;
    for (int round = 0; round < 40; ++round) {
        QVERIFY(put(m_scope + kLog, grown) && put(m_photos + kLog, old));
        m_go.storeRelaxed(0);
        std::thread presser;
        PhotoIntake::run(m_scope, m_photos, "separate", true, m_go, [&](const QString &phase, const QString &file, int, int) {
            if (phase != "copy" || file != "RR Lyr.csv" || presser.joinable()) return;
            presser = std::thread([&, round] {
                std::this_thread::sleep_for(std::chrono::microseconds(round * 250));
                m_go.storeRelaxed(1);
            });
        }, round % 2);
        if (presser.joinable()) presser.join();
        const QByteArray now = read(m_photos + kLog);
        QVERIFY(now == old || now == grown);
        kept += now == old;
        QCOMPARE(tree(m_photos).filter("RR Lyr"), QStringList({ "Photometry/RR Lyr.csv" }));
        m_go.storeRelaxed(0);
        bring();
        QVERIFY(read(m_photos + kLog) == grown);
        QCOMPARE(tree(m_photos).filter("RR Lyr").size(), 1);
    }
    QVERIFY(kept > 0);
}

void TestIntake::aFailedLogKeepsTheOldOne()
{
#ifdef Q_OS_UNIX
    const QByteArray old = lines(0, 40), grown = lines(0, 60000);
    QVERIFY(grown.size() > 3 * 1024 * 1024);
    QVERIFY(put(m_scope + kLog, old));
    bring();
    QVERIFY(put(m_scope + kLog, grown));
    struct rlimit before;
    QCOMPARE(getrlimit(RLIMIT_FSIZE, &before), 0);
    struct rlimit small = before;
    small.rlim_cur = 1024 * 1024;
    const auto handler = std::signal(SIGXFSZ, SIG_IGN);
    setrlimit(RLIMIT_FSIZE, &small);
    const QVariantMap result = bring();
    setrlimit(RLIMIT_FSIZE, &before);
    std::signal(SIGXFSZ, handler);
    QCOMPARE(result["failed"].toInt(), 1);
    QCOMPARE(result["copied"].toInt(), 0);
    QCOMPARE(read(m_photos + kLog), old);
    QCOMPARE(tree(m_photos).filter("RR Lyr").size(), 1);
    QCOMPARE(bring()["copied"].toInt(), 1);
    QVERIFY(read(m_photos + kLog) == grown);
    QCOMPARE(tree(m_photos).filter("RR Lyr").size(), 1);
#else
    QSKIP("Only where a write can be made to fail");
#endif
}

void TestIntake::aLogBeingWrittenIsLeftForLater()
{
    QVERIFY(put(m_scope + kLog, lines(0, 50)));
    QCOMPARE(bring(false, 45)["copied"].toInt(), 0);
    QVERIFY(!QFileInfo::exists(m_photos + kLog));
    QVERIFY(age(m_scope + kLog, 600));
    QCOMPARE(PhotoIntake::survey(m_scope, m_photos, m_go, 45)["newFiles"].toInt(), 1);
    QCOMPARE(bring(false, 45)["copied"].toInt(), 1);
    QVERIFY(put(m_scope + kLog, lines(0, 70)));
    QCOMPARE(bring(false, 45)["copied"].toInt(), 0);
    QCOMPARE(read(m_photos + kLog), lines(0, 50));
    QVERIFY(age(m_scope + kLog, 600));
    QCOMPARE(bring(false, 45)["copied"].toInt(), 1);
    QCOMPARE(read(m_photos + kLog), lines(0, 70));
}

void TestIntake::countingAndCopyingAgreeAboutLogs()
{
    bring();
    const QByteArray long1 = lines(0, 3000);
    QByteArray late = long1;
    late[late.size() - 5] = late.at(late.size() - 5) == '1' ? '2' : '1';
    int step = 0;
    for (const QByteArray &now : { lines(0, 20), lines(0, 40), lines(0, 40), lines(0, 5), lines(0, 9), long1, late, late, lines(300, 320), lines(300, 340), QByteArray() }) {
        QVERIFY(put(m_scope + kLog, now));
        const int found = PhotoIntake::survey(m_scope, m_photos, m_go)["newFiles"].toInt();
        const QVariantMap result = bring(step++ % 2);
        QCOMPARE(result["copied"].toInt(), found);
        QCOMPARE(PhotoIntake::survey(m_scope, m_photos, m_go)["newFiles"].toInt(), 0);
    }
}

void TestIntake::measurementsAreCounted()
{
    QVERIFY(put(m_scope + kLog, lines(0, 20)) && put(m_scope + "/M 42_sub/M 42.CSV", lines(0, 30)) && put(m_scope + "/M 42/notes.txt", "notes"));
    QCOMPARE(bring()["measurements"].toInt(), 2);
    const QVariantMap again = bring();
    QVERIFY(again.contains("measurements"));
    QCOMPARE(again["measurements"].toInt(), 0);
    QVERIFY(put(m_scope + kLog, lines(0, 25)));
    QCOMPARE(bring()["measurements"].toInt(), 1);
}

QTEST_MAIN(TestIntake)
#include "tst_intake.moc"
