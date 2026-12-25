#include "fitsparser.h"
#include "fitsscanner.h"
#include "phototime.h"
#include <QScopeGuard>
#include <ctime>
#include <thread>
#include "metadatamodel.h"
#include "sessionstore.h"
#include "photogallerymodel.h"
#include "syntheticfits.h"

#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class TestLibrary : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void readsHeaderPastFirstBlock();
    void trimsPaddingInTextValues();
    void keepsSlashInsideQuotes();
    void survivesDamagedFiles_data();
    void survivesDamagedFiles();
    void recognisesFrameTypes_data();
    void recognisesFrameTypes();
    void scansFolderAndSummarises();
    void sortedCalibrationFramesAreListed();
    void rereadsFilesCachedByOlderVersion();
    void unpluggedFolderKeepsItsSession();
    void removedFolderTakesItsPhotosAlong();
    void movedPhotosLeaveTheTotals();
    void bigFoldersShowUpBeforeTheyAreRead();
    void stoppingKeepsWhatWasRead();
    void photoTimesInAnyTimeZone();
    void stoppingAtAnyMoment();
    void foldersInsideEachOtherCountOnce();
    void stackedFilesAreReadOnlyOnce();
    void readsRealTelescopeFiles();

private:
    QVariantList scan(FitsScanner &scanner, const QString &dir);
};

void TestLibrary::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_library");
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
}

QVariantList TestLibrary::scan(FitsScanner &scanner, const QString &dir)
{
    QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
    scanner.clearDirectories();
    scanner.addDirectory(dir);
    scanner.scanDirectories();
    if (done.isEmpty() && !done.wait(20000))
        return {};
    return done.last().at(0).toList();
}

void TestLibrary::readsHeaderPastFirstBlock()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("frame.fit");
    QVERIFY(SyntheticFits::write(path, {}));

    const auto header = FitsParser::parseHeader(path);
    QCOMPARE(header.value("NAXIS1").toInt(), 320);
    QCOMPARE(header.value("GAIN").toInt(), 200);
    QCOMPARE(header.value("FOCUSPOS").toInt(), 1194);
    QCOMPARE(header.value("OBJECT").toString(), QString("M 42"));
}

void TestLibrary::trimsPaddingInTextValues()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("frame.fit");
    QVERIFY(SyntheticFits::write(path, {}));
    const auto header = FitsParser::parseHeader(path);
    QCOMPARE(header.value("FILTER").toString(), QString("IRCUT"));
    QCOMPARE(header.value("IMAGETYP").toString(), QString("Light"));
}

void TestLibrary::keepsSlashInsideQuotes()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("frame.fit");
    SyntheticFits::Frame frame;
    frame.object = "Ha/OIII field";
    QVERIFY(SyntheticFits::write(path, frame));
    QCOMPARE(FitsParser::parseHeader(path).value("OBJECT").toString(), QString("Ha/OIII field"));
}

void TestLibrary::survivesDamagedFiles_data()
{
    QTest::addColumn<QByteArray>("content");
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("text") << QByteArray("this is not a FITS file");
    QTest::newRow("no end card") << QByteArray(2880 * 3, 'x');
    QTest::newRow("cut short") << SyntheticFits::seestarStyleHeader({}).left(500);
}

void TestLibrary::survivesDamagedFiles()
{
    QFETCH(QByteArray, content);
    QTemporaryDir dir;
    const QString path = dir.filePath("bad.fit");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(content);
    f.close();
    QVERIFY(!FitsParser::parseHeader(path).contains("GAIN"));
}

void TestLibrary::recognisesFrameTypes_data()
{
    QTest::addColumn<QString>("imageType");
    QTest::addColumn<QString>("fileName");
    QTest::addColumn<QString>("expected");
    QTest::newRow("light header") << "Light" << "a.fit" << "LIGHT";
    QTest::newRow("header beats name") << "Dark" << "Light_a.fit" << "DARK";
    QTest::newRow("flat name") << "" << "Flat_1.fit" << "FLAT";
    QTest::newRow("bias word") << "" << "master bias 3.fits" << "BIAS";
    QTest::newRow("assumed") << "" << "something.fit" << "LIGHT";
}

void TestLibrary::recognisesFrameTypes()
{
    QFETCH(QString, imageType);
    QFETCH(QString, fileName);
    QFETCH(QString, expected);
    QHash<QString, QVariant> header;
    if (!imageType.isEmpty())
        header["IMAGETYP"] = imageType;
    QCOMPARE(FitsScanner::detectFrameType(header, fileName).frameType, expected);
}

void TestLibrary::scansFolderAndSummarises()
{
    QTemporaryDir dir;
    for (int i = 0; i < 3; ++i)
        QVERIFY(SyntheticFits::write(dir.filePath(QString("M 42_sub/Light_M 42_10.0s_%1.fit").arg(i)), {}));
    SyntheticFits::Frame dark;
    dark.imageType = "Dark";
        QVERIFY(SyntheticFits::write(dir.filePath("Dark_1.fit"), dark));

    FitsScanner scanner;
    const QVariantList rows = scan(scanner, dir.path());
    QCOMPARE(rows.size(), 4);

    int lights = 0;
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        QCOMPARE(row.value("Gain").toString(), QString("200"));
        QCOMPARE(row.value("Filter Used").toString(), QString("IRCUT"));
        if (row.value("Frame Type").toString() == "LIGHT") {
            ++lights;
            QCOMPARE(row.value("Target").toString(), QString("M 42"));
            QCOMPARE(row.value("Telescope").toString(), QString("ZWO Seestar S30"));
        }
    }
    QCOMPARE(lights, 3);
}

void TestLibrary::rereadsFilesCachedByOlderVersion()
{
    QTemporaryDir dir;
    QVERIFY(SyntheticFits::write(dir.filePath("Light_M 42_10.0s_1.fit"), {}));

    {
        SessionStore store;
        QVERIFY(store.open());
        FitsScanner scanner;
        scanner.setSessionStore(&store);
        QCOMPARE(scan(scanner, dir.path()).size(), 1);
    }
    {
        QSqlQuery q(QSqlDatabase::database());
        QVERIFY(q.exec("UPDATE files SET gain='Unknown'"));
    }
    {
        SessionStore store;
        QVERIFY(store.open());
        FitsScanner scanner;
        scanner.setSessionStore(&store);
        const QVariantList rows = scan(scanner, dir.path());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value("Gain").toString(), QString("Unknown"));
    }
    {
        QSqlQuery q(QSqlDatabase::database());
        QVERIFY(q.exec("PRAGMA user_version=0"));
    }
    {
        SessionStore store;
        QVERIFY(store.open());
        QCOMPARE(store.fileCount(), 1);
        FitsScanner scanner;
        scanner.setSessionStore(&store);
        const QVariantList rows = scan(scanner, dir.path());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value("Gain").toString(), QString("200"));
    }
}

void TestLibrary::unpluggedFolderKeepsItsSession()
{
    QTemporaryDir dir;
    const QString drive = dir.filePath("drive");
    QVERIFY(SyntheticFits::write(drive + "/a.fit", {}));
    QVERIFY(SyntheticFits::write(drive + "/b.fit", {}));

    SessionStore store;
    QVERIFY(store.open());
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    const int before = store.fileCount();
    QCOMPARE(scan(scanner, drive).size(), 2);
    QCOMPARE(store.fileCount(), before + 2);

    QVERIFY(QDir().rename(drive, dir.filePath("unplugged")));
    scan(scanner, drive);
    QCOMPARE(store.fileCount(), before + 2);

    QVERIFY(QDir().rename(dir.filePath("unplugged"), drive));
    QVERIFY(QFile::remove(drive + "/b.fit"));
    scan(scanner, drive);
    QCOMPARE(store.fileCount(), before + 1);
}

void TestLibrary::removedFolderTakesItsPhotosAlong()
{
    QTemporaryDir dir;
    const QString kept = dir.filePath("kept"), dropped = dir.filePath("dropped");
    for (const QString &name : { kept + "/a.fit", kept + "/deep/b.fit", dropped + "/c.fit", dropped + "/d.fit" })
        QVERIFY(SyntheticFits::write(name, {}));

    SessionStore store;
    QVERIFY(store.open());
    store.startFresh();
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    scanner.addDirectory(kept);
    scanner.addDirectory(kept + "/deep");
    scanner.addDirectory(dropped);
    QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
    scanner.scanDirectories();
    QVERIFY(!done.isEmpty() || done.wait(20000));
    QCOMPARE(done.last().at(0).toList().size(), 4);

    scanner.removeDirectory(1);
    QCOMPARE(store.fileCount(), 4);
    scanner.removeDirectory(1);
    QCOMPARE(done.last().at(0).toList().size(), 2);
    QCOMPARE(store.fileCount(), 2);
    QCOMPARE(store.savedDirectories(), QStringList { kept });
    QVERIFY(QFileInfo::exists(dropped + "/c.fit"));

    FitsScanner later;
    later.setSessionStore(&store);
    QSignalSpy resumed(&later, &FitsScanner::scanCompleted);
    later.loadSession();
    QCOMPARE(resumed.last().at(0).toList().size(), 2);

    scanner.addDirectory(dropped);
    done.clear();
    scanner.scanDirectories();
    scanner.removeDirectory(1);
    QTRY_VERIFY_WITH_TIMEOUT(!scanner.isRunning(), 20000);
    QCOMPARE(done.last().at(0).toList().size(), 2);
    QCOMPARE(store.fileCount(), 2);

    scanner.removeDirectory(0);
    QVERIFY(!store.hasSession());
    QVERIFY(done.last().at(0).toList().isEmpty());
}

void TestLibrary::movedPhotosLeaveTheTotals()
{
    QTemporaryDir dir;
    const QString folder = dir.filePath("photos");
    for (const char *name : { "/a.fit", "/b.fit", "/c.fit" }) QVERIFY(SyntheticFits::write(folder + name, {}));
    SessionStore store;
    QVERIFY(store.open());
    store.startFresh();
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    PhotoGalleryModel gallery;
    gallery.setScanner(&scanner);
    QCOMPARE(scan(scanner, folder).size(), 3);
    QCOMPARE(gallery.count(), 1);
    const int photos = PhotoGalleryModel::PhotoCountRole, preview = PhotoGalleryModel::PreviewPathRole;
    QCOMPARE(gallery.data(gallery.index(0), photos).toInt(), 3);

    const QString shown = gallery.data(gallery.index(0), preview).toString();
    QVERIFY(QFile::remove(shown));
    QSignalSpy gone(&scanner, &FitsScanner::photosForgotten);
    scanner.forgetPhotos({ shown, folder + "/still-there.fit" });
    QVERIFY(gone.wait(5000));
    QCOMPARE(gallery.data(gallery.index(0), photos).toInt(), 2);
    QVERIFY(QFileInfo::exists(gallery.data(gallery.index(0), preview).toString()));
    QCOMPARE(store.fileCount(), 2);
    scanner.forgetPhotos({ gallery.data(gallery.index(0), preview).toString() });
    QVERIFY(gone.wait(5000));
    QCOMPARE(store.fileCount(), 2);
}

void TestLibrary::bigFoldersShowUpBeforeTheyAreRead()
{
    QTemporaryDir dir;
    const QString first = dir.filePath("Light_mosaic_M 42_10.0s_IRCUT_20260110-000000.fit");
    QVERIFY(SyntheticFits::write(first, {}));
    for (int i = 1; i < 300; ++i)
        QVERIFY(QFile::copy(first, dir.filePath(QString("Light_mosaic_M 42_10.0s_IRCUT_20260110-00%1%2.fit").arg(i / 60, 2, 10, QChar('0')).arg(i % 60, 2, 10, QChar('0')))));
    QFile mark(first + ".mrj");
    QVERIFY(mark.open(QIODevice::WriteOnly));
    mark.close();

    FitsScanner scanner;
    QSignalSpy ready(&scanner, &FitsScanner::photosReady);
    QSignalSpy early(&scanner, &FitsScanner::partialScanCompleted);
    const QVariantList rows = scan(scanner, dir.path());
    QCOMPARE(rows.size(), 300);
    QCOMPARE(scanner.filesTotal(), 300);
    QCOMPARE(early.size(), 1);
    QCOMPARE(ready.size(), 2);
    QCOMPARE(ready.first(), QVariantList({ 300, false }));
    QCOMPARE(ready.last(), QVariantList({ 300, true }));
    const QVariantList guessed = early.first().at(0).toList();
    QCOMPARE(guessed.size(), 300);
    int rejected = 0;
    for (int i = 0; i < 300; ++i) {
        const QVariantMap before = guessed.at(i).toMap(), after = rows.at(i).toMap();
        for (const char *same : { "Path", "File", "Target", "Frame Type", "Exposure Time s", "Total Exposure Time s", "Filter Used", "Binning", "Rejected" })
            QCOMPARE(before.value(same), after.value(same));
        QCOMPARE(after.value("Gain").toString(), QString("200"));
        rejected += after.value("Rejected").toBool();
    }
    QCOMPARE(rejected, 1);
}

void TestLibrary::photoTimesInAnyTimeZone()
{
    const QByteArray before = qgetenv("TZ");
    const auto back = qScopeGuard([&] { qputenv("TZ", before); tzset(); });
    for (const char *zone : { "America/Phoenix", "UTC", "Asia/Kolkata", "America/New_York", "Australia/Lord_Howe", "Europe/Dublin", "Asia/Kathmandu" }) {
        qputenv("TZ", zone);
        tzset();
        std::thread([&] {
            for (QDateTime at(QDate(2026, 1, 1), QTime(0, 7, 11), QTimeZone::utc()); at.date().year() == 2026; at = at.addSecs(5333)) {
                const QDateTime plain = QDateTime(at.date(), at.time());
                if (PhotoTime::fromLocalClock(at.date(), at.time()) != plain.toUTC()) qFatal("%s %s", zone, qPrintable(at.toString()));
                const QDateTime read = PhotoTime::fromUtcText(at.toString("yyyy-MM-ddTHH:mm:ss"));
                if (read != at || read.timeSpec() != Qt::UTC) qFatal("%s %s", zone, qPrintable(at.toString()));
            }
        }).join();
    }
    const QDateTime noon(QDate(2026, 3, 8), QTime(12, 0), QTimeZone::utc());
    QCOMPARE(PhotoTime::fromUtcText("2026-03-08T12:00:00Z"), noon);
    QCOMPARE(PhotoTime::fromUtcText("2026-03-08 12:00:00"), noon);
    QCOMPARE(PhotoTime::fromUtcText("2026-03-08T14:00:00+02:00"), noon);
    QCOMPARE(PhotoTime::fromUtcText("2026-03-08T12:00:00.250000").toString("HH:mm:ss"), QString("12:00:00"));
    QCOMPARE(PhotoTime::fromUtcText("2026-03-08"), noon.addSecs(-12 * 3600));
    QVERIFY(!PhotoTime::fromUtcText("Unknown").isValid());
    QVERIFY(!PhotoTime::fromUtcText({}).isValid());
}

void TestLibrary::stoppingAtAnyMoment()
{
    QTemporaryDir dir;
    const QString first = dir.filePath("a/Light_M 42_10.0s_IRCUT_20260110-000000.fit");
    QVERIFY(SyntheticFits::write(first, {}));
    for (int i = 1; i < 1500; ++i) {
        const QString folder = dir.filePath(QString("folder %1").arg(i % 40));
        QDir().mkpath(folder);
        QVERIFY(QFile::copy(first, folder + QString("/Light_M 42_10.0s_IRCUT_20260110-%1.fit").arg(i, 6, 10, QChar('0'))));
    }
    SessionStore store;
    QVERIFY(store.open());
    store.startFresh();
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    QElapsedTimer clock;
    clock.start();
    QCOMPARE(scan(scanner, dir.path()).size(), 1500);
    const qint64 whole = clock.elapsed();
    QCOMPARE(store.fileCount(), 1500);

    QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
    const auto stopAfter = [&](int wait) {
        done.clear();
        scanner.scanDirectory(dir.path());
        if (wait > 0) QTest::qWait(wait);
        clock.start();
        scanner.cancel();
        QVERIFY(!done.isEmpty() || done.wait(10000));
        QVERIFY2(clock.elapsed() < 1500, qPrintable(QString::number(clock.elapsed())));
        QVERIFY(!scanner.isRunning());
        QCOMPARE(done[0][0].toList().size(), 1500);
    };
    stopAfter(0);
    QCOMPARE(store.fileCount(), 1500);
    for (int round = 0; round < 12; ++round) {
        if (round % 2) store.startFresh();
        else scan(scanner, dir.path());
        done.clear();
        scanner.scanDirectory(dir.path());
        QTest::qWait(int(QRandomGenerator::global()->bounded(whole + 1)));
        clock.start();
        scanner.cancel();
        QVERIFY(!done.isEmpty() || done.wait(10000));
        QVERIFY2(clock.elapsed() < 1500, qPrintable(QString::number(clock.elapsed())));
        QVERIFY(!scanner.isRunning());
        if (round % 2 == 0) {
            QCOMPARE(done[0][0].toList().size(), 1500);
            QCOMPARE(store.fileCount(), 1500);
        }
    }
    QCOMPARE(scan(scanner, dir.path()).size(), 1500);
    QCOMPARE(store.fileCount(), 1500);
    store.startFresh();
}

void TestLibrary::stoppingKeepsWhatWasRead()
{
    QTemporaryDir dir;
    const QString first = dir.filePath("Light_M 42_10.0s_IRCUT_20260110-000000.fit");
    QVERIFY(SyntheticFits::write(first, {}));
    for (int i = 1; i < 1500; ++i)
        QVERIFY(QFile::copy(first, dir.filePath(QString("Light_M 42_10.0s_IRCUT_20260110-%1.fit").arg(i, 6, 10, QChar('0')))));

    SessionStore store;
    QVERIFY(store.open());
    store.startFresh();
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    QObject::connect(&scanner, &FitsScanner::progressChanged, &scanner, [&] { if (scanner.filesProcessed() > 100) scanner.cancel(); });
    QCOMPARE(scan(scanner, dir.path()).size(), 1500);
    const int kept = store.fileCount();
    QVERIFY2(kept >= 100 && kept <= 1500, qPrintable(QString::number(kept)));
    QVERIFY(!store.unfinished());
    for (const MetadataEntry &e : store.loadAll())
        QCOMPARE(e.gain, QString("200"));

    store.setUnfinished(true);
    FitsScanner next;
    next.setSessionStore(&store);
    QSignalSpy done(&next, &FitsScanner::scanCompleted);
    next.loadSession();
    QCOMPARE(done.size(), 1);
    QVERIFY(next.isRunning());
    QVERIFY(done.wait(30000));
    QCOMPARE(store.fileCount(), 1500);
    QVERIFY(!store.unfinished());
    store.startFresh();
}

void TestLibrary::foldersInsideEachOtherCountOnce()
{
    QTemporaryDir dir;
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/a.fit"), {}));
    FitsScanner scanner;
    scanner.addDirectory(dir.path());
    scanner.addDirectory(dir.filePath("M 42"));
    QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
    scanner.scanDirectories();
    QVERIFY(done.wait(10000));
    QCOMPARE(done.first().at(0).toList().size(), 1);
}

void TestLibrary::stackedFilesAreReadOnlyOnce()
{
    QTemporaryDir dir;
    const QString light = dir.filePath("a.fit"), stacked = dir.filePath("Stacked_9_M 42.fit");
    QVERIFY(SyntheticFits::write(light, {}));
    QVERIFY(SyntheticFits::write(stacked, {}));

    SessionStore store;
    QVERIFY(store.open());
    store.startFresh();
    FitsScanner scanner;
    scanner.setSessionStore(&store);
    QCOMPARE(scan(scanner, dir.path()).size(), 1);
    QCOMPARE(store.loadSkipped().size(), 1);
    QVERIFY(store.loadSkipped().contains(stacked));
    QCOMPARE(scan(scanner, dir.path()).size(), 1);
    QCOMPARE(scanner.filesTotal(), 2);
    QCOMPARE(store.loadSkipped().size(), 1);

    QVERIFY(QFile::remove(stacked));
    QCOMPARE(scan(scanner, dir.path()).size(), 1);
    QCOMPARE(store.loadSkipped().size(), 0);
    store.startFresh();
}

void TestLibrary::sortedCalibrationFramesAreListed()
{
    QTemporaryDir dir;
    SyntheticFits::Frame dark, unnamed;
    dark.imageType = "Dark";
    unnamed.imageType = "";
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/lights/Light_M 42_1.fit"), {}));
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/darks/one.fit"), dark));
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/biases/two.fit"), unnamed));
    QVERIFY(SyntheticFits::write(dir.filePath("M 42/Stacked/three.fit"), {}));
    FitsScanner scanner;
    const QVariantList rows = scan(scanner, dir.path());
    QStringList types;
    for (const QVariant &row : rows) types << row.toMap().value("Frame Type").toString();
    types.sort();
    QCOMPARE(types, QStringList({ "BIAS", "DARK", "LIGHT" }));

    MetadataTableModel model;
    model.setData(rows, {});
    QCOMPARE(model.pathsForTarget("M 42").size(), 1);
}

void TestLibrary::readsRealTelescopeFiles()
{
    const QString samples = qEnvironmentVariable("MERIDIAN_SAMPLE_DIR");
    if (samples.isEmpty())
        QSKIP("Set MERIDIAN_SAMPLE_DIR to a folder of light frames to run this check.");

    const QStringList files = QDir(samples).entryList({ "*.fit", "*.fits" }, QDir::Files);
    FitsScanner scanner;
    const QVariantList rows = scan(scanner, samples);
    QCOMPARE(rows.size(), files.size());
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        QVERIFY(row.value("Target").toString() != "Unknown");
        QVERIFY(row.value("Gain").toString() != "Unknown");
        const bool hasFilter = FitsParser::parseHeader(row.value("Path").toString()).contains("FILTER");
        QCOMPARE(row.value("Filter Used").toString() != "Unknown", hasFilter);
    }
}

QTEST_MAIN(TestLibrary)
#include "tst_library.moc"
