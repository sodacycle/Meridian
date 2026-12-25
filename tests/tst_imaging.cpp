#include "fitspixelreader.h"
#include "framecullingservice.h"
#include "stackingservice.h"
#include "starfinder.h"
#include "syntheticfits.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/resource.h>
#endif

class TestImaging : public QObject
{
    Q_OBJECT

private slots:
    void closingWhileStackingIsClean();
    void resultGoesBesideTheLightsFolder();
    void readsPixelsInOrder();
    void findsStars();
    void cullingRejectsBlurredFrame();
    void stackAlignsAndReducesNoise();
    void colourStackHasThreePlanes();
    void stackLeavesOriginalsAlone();
    void stackReportsUnreadableReference();
    void stackNeverReplacesEarlierStack();
    void stackReportsFullDisk();
    void recognisesColourPhotos();

private:
    QStringList writeSet(const QTemporaryDir &dir, int count, const QString &bayer = {});
    QString stack(const QStringList &paths, const QString &mode, QString *error = nullptr, int *used = nullptr);
};

QStringList TestImaging::writeSet(const QTemporaryDir &dir, int count, const QString &bayer)
{
    QStringList paths;
    for (int i = 0; i < count; ++i) {
        SyntheticFits::Frame f;
        f.shiftX = i * 1.5;
        f.shiftY = -i * 1.0;
        f.noiseSeed = 100 + i;
        f.noise = 40.0;
        f.bayerPattern = bayer;
        const QString path = dir.filePath(QString("Light_%1.fit").arg(i));
        if (!SyntheticFits::write(path, f))
            return {};
        paths << path;
    }
    return paths;
}

QString TestImaging::stack(const QStringList &paths, const QString &mode, QString *error, int *used)
{
    StackingService service;
    QSignalSpy done(&service, &StackingService::finished);
    service.integrate(paths, paths.first(), "M 42", true, "average", mode, false, {});
    if (done.isEmpty() && !done.wait(40000))
        return {};
    if (error) *error = done.first().at(2).toString();
    if (used) *used = service.framesUsed();
    return done.first().at(1).toString();
}

void TestImaging::readsPixelsInOrder()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.fit");
    SyntheticFits::Frame f;
    f.width = 160;
    f.height = 120;
    f.starCount = 6;
    QVERIFY(SyntheticFits::write(path, f));
    const FitsPixelData data = FitsPixelReader::read(path);
    QVERIFY(data.valid);
    QCOMPARE(data.width, 160);
    QCOMPARE(data.height, 120);
    const QPointF star = SyntheticFits::starPositions(f).at(1);
    const float at = data.pixels[size_t(std::lround(star.y())) * data.width + size_t(std::lround(star.x()))];
    QVERIFY(at > 3000.0f);
}

void TestImaging::findsStars()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("a.fit");
    QVERIFY(SyntheticFits::write(path, {}));
    const FrameQuality q = StarFinder::analyze(FitsPixelReader::read(path));
    QVERIFY(q.valid);
    QVERIFY2(std::abs(q.starCount - 45) <= 4, qPrintable(QString::number(q.starCount)));
    QVERIFY(q.medianEccentricity < 0.5);
}

void TestImaging::cullingRejectsBlurredFrame()
{
    QTemporaryDir dir;
    SyntheticFits::Frame sharp;
    SyntheticFits::Frame similar;
    similar.noiseSeed = 5;
    SyntheticFits::Frame cloudy;
    cloudy.starWidth = 3.2;
    cloudy.brightness = 700.0;
    cloudy.starCount = 45;
    cloudy.noise = 60.0;
    const QStringList paths { dir.filePath("sharp.fit"), dir.filePath("similar.fit"), dir.filePath("cloudy.fit") };
    QVERIFY(SyntheticFits::write(paths[0], sharp));
    QVERIFY(SyntheticFits::write(paths[1], similar));
    QVERIFY(SyntheticFits::write(paths[2], cloudy));

    FrameCullingService service;
    QSignalSpy control(&service, &FrameCullingService::controlAnalyzed);
    service.analyzeControl(paths[0]);
    QVERIFY(!control.isEmpty() || control.wait(20000));
    QVERIFY(service.controlValid());

    QSignalSpy batch(&service, &FrameCullingService::batchResultsChanged);
    service.analyzeBatch(paths, "balanced", {});
    QVERIFY(!batch.isEmpty() || batch.wait(20000));

    const QVariantList results = service.batchResults();
    QCOMPARE(results.size(), 3);
    QCOMPARE(results[0].toMap().value("classification").toString(), QString("PASS"));
    QCOMPARE(results[1].toMap().value("classification").toString(), QString("PASS"));
    QVERIFY(results[2].toMap().value("classification").toString() != "PASS");
}

void TestImaging::stackAlignsAndReducesNoise()
{
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 6);
    QCOMPARE(paths.size(), 6);
    QString error;
    int used = 0;
    const QString out = stack(paths, "mono", &error, &used);
    QVERIFY2(!out.isEmpty(), qPrintable(error));
    QCOMPARE(used, 6);

    const FitsPixelData single = FitsPixelReader::read(paths.first());
    const FitsPixelData result = FitsPixelReader::read(out);
    QVERIFY(result.valid);
    QCOMPARE(result.width, single.width);

    const FrameQuality before = StarFinder::analyze(single);
    const FrameQuality after = StarFinder::analyze(result);
    QVERIFY2(after.backgroundNoise < before.backgroundNoise * 0.65,
             qPrintable(QString("%1 -> %2").arg(before.backgroundNoise).arg(after.backgroundNoise)));
    QVERIFY(after.medianFwhm < before.medianFwhm * 1.35);
}

void TestImaging::colourStackHasThreePlanes()
{
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 3, "GRBG");
    QString error;
    const QString out = stack(paths, "colorfull", &error);
    QVERIFY2(!out.isEmpty(), qPrintable(error));
    const FitsColorData colour = FitsPixelReader::readColor(out, true);
    QVERIFY(colour.valid);
    QCOMPARE(colour.channels, 3);
}

void TestImaging::stackLeavesOriginalsAlone()
{
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 3);
    QList<QByteArray> before;
    for (const QString &p : paths) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::ReadOnly));
        before << f.readAll();
    }
    QVERIFY(!stack(paths, "mono").isEmpty());
    for (int i = 0; i < paths.size(); ++i) {
        QFile f(paths[i]);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before[i]);
    }
}

void TestImaging::stackReportsUnreadableReference()
{
    QTemporaryDir dir;
    QStringList paths = writeSet(dir, 2);
    paths.prepend(dir.filePath("missing.fit"));
    QString error;
    QVERIFY(stack(paths, "mono", &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestImaging::stackNeverReplacesEarlierStack()
{
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 3);
    const QString first = stack(paths, "mono");
    QVERIFY(!first.isEmpty());
    QFile f(first);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("kept");
    f.close();

    const QString second = stack(paths, "mono");
    QVERIFY(!second.isEmpty());
    QVERIFY(second != first);
    QCOMPARE(QFileInfo(first).size(), 4);
    QVERIFY(FitsPixelReader::read(second).valid);
}

void TestImaging::stackReportsFullDisk()
{
#ifdef Q_OS_LINUX
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 3);
    rlimit old {};
    QCOMPARE(getrlimit(RLIMIT_FSIZE, &old), 0);
    auto oldHandler = std::signal(SIGXFSZ, SIG_IGN);
    rlimit small = old;
    small.rlim_cur = 100000;
    QCOMPARE(setrlimit(RLIMIT_FSIZE, &small), 0);
    QString error;
    const QString out = stack(paths, "mono", &error);
    setrlimit(RLIMIT_FSIZE, &old);
    std::signal(SIGXFSZ, oldHandler);

    QVERIFY(out.isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(QDir(dir.filePath("stacked")).entryList(QDir::Files).isEmpty());
#else
    QSKIP("Needs a file size limit.");
#endif
}

void TestImaging::recognisesColourPhotos()
{
    QTemporaryDir dir;
    QVERIFY(StackingService::isColour(writeSet(dir, 1, "GRBG").value(0)));
    QVERIFY(!StackingService::isColour(writeSet(dir, 1).value(0)));
    QVERIFY(!StackingService::isColour({}));
    QVERIFY(!StackingService::isColour(dir.filePath("missing.fit")));
}

void TestImaging::closingWhileStackingIsClean()
{
    QTemporaryDir dir;
    const QStringList paths = writeSet(dir, 8);
    {
        StackingService service;
        service.integrate(paths, paths.first(), "M 42", true, "average", "mono", false, {});
        QVERIFY(service.isStacking());
    }
    QTest::qWait(50);
    QVERIFY(QDir(dir.filePath("stacked")).entryList(QDir::Files).isEmpty());
}

void TestImaging::resultGoesBesideTheLightsFolder()
{
    QTemporaryDir dir;
    QVERIFY(QDir(dir.path()).mkpath("M 42/lights"));
    QStringList sorted;
    const QStringList paths = writeSet(dir, 3);
    for (const QString &path : paths) {
        sorted << dir.filePath("M 42/lights/" + QFileInfo(path).fileName());
        QVERIFY(QFile::rename(path, sorted.last()));
    }
    const QString out = stack(sorted, "mono");
    QCOMPARE(QFileInfo(out).absolutePath(), QFileInfo(dir.filePath("M 42/Stacked")).absoluteFilePath());
}

QTEST_MAIN(TestImaging)
#include "tst_imaging.moc"
