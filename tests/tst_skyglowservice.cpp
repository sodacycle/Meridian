#include "fitspixelreader.h"
#include "fitsparser.h"
#include "picturemaker.h"
#include "skyglowservice.h"
#include "skyglowstore.h"
#include "syntheticfits.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <random>

using PictureMaker::Look;

namespace {

double glowAt(int x, int y, int width, int height, int c) { return (c + 1) * 10.0 * std::pow(double(x) / width, 3) + 20.0 * double(y) / height; }

bool save(const QString &path, bool place = true, int width = 300, int height = 400, int channels = 3, int seed = 3)
{
    using namespace SyntheticFits;
    QByteArray h = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", channels == 3 ? "3" : "2")
                 + numberCard("NAXIS1", QString::number(width)) + numberCard("NAXIS2", QString::number(height));
    if (channels == 3) h += numberCard("NAXIS3", "3");
    if (place) h += numberCard("CRVAL1", "148.9") + numberCard("CRVAL2", "69.1") + numberCard("CRPIX1", QString::number(width / 2)) + numberCard("CRPIX2", QString::number(height / 2))
                  + numberCard("CD1_1", "-0.002") + numberCard("CD1_2", "0") + numberCard("CD2_1", "0") + numberCard("CD2_2", "-0.002");
    h += textCard("OBJECT", "M 81") + textCard("ROWORDER", "TOP-DOWN") + textCard("FILTER", "LP") + card("END");
    padToBlock(h, ' ');
    std::mt19937 random(seed);
    std::normal_distribution<double> grain(0.0, 5.0);
    std::vector<float> values;
    values.reserve(size_t(width) * height * channels);
    for (int c = 0; c < channels; ++c)
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) values.push_back(float(1000.0 + glowAt(x, y, width, height, c) + grain(random)));
    QByteArray data(qsizetype(values.size() * 4), '\0');
    qToBigEndian<float>(values.data(), qsizetype(values.size()), data.data());
    padToBlock(data, '\0');
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(h + data) == h.size() + data.size();
}

QByteArray sumOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1) : QByteArray();
}

QVariantMap first(const QVariantList &list, bool own)
{
    for (const QVariant &v : list) if (v.toMap().value("own").toBool() == own) return v.toMap();
    return {};
}

int count(const QVariantList &list, bool own)
{
    return int(std::count_if(list.begin(), list.end(), [&](const QVariant &v) { return v.toMap().value("own").toBool() == own; }));
}

QVariantMap withId(const QVariantList &list, int id)
{
    for (const QVariant &v : list) if (v.toMap().value("id").toInt() == id) return v.toMap();
    return {};
}

}

class TestSkyGlowService : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_skyglowservice");
        QCoreApplication::setApplicationVersion("9.9");
        cleanupTestCase();
    }

    void cleanupTestCase()
    {
        QVERIFY(SkyGlowStore::resultsFolder().contains("tst_skyglowservice") && SkyGlowStore::settingsFolder().contains("tst_skyglowservice"));
        QDir(SkyGlowStore::resultsFolder()).removeRecursively();
        QDir(SkyGlowStore::settingsFolder()).removeRecursively();
    }

    void saysWhatCannotBeDone()
    {
        QTemporaryDir dir;
        SkyGlowService glow;
        QVERIFY(!glow.available() && !glow.whyNot().isEmpty());
        QCOMPARE(glow.mode(), "off");
        glow.setMode("strong");
        QCOMPARE(glow.mode(), "off");
        glow.setPath("/nowhere/picture.JPG");
        QVERIFY(!glow.available() && glow.whyNot().contains("JPEG"));
        glow.setMode("strong");
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.look(), "");
        glow.setPath("/nowhere/photo.fit");
        QTRY_VERIFY(!glow.busy());
        QVERIFY(!glow.available() && !glow.whyNot().isEmpty());
        const QString tiny = dir.filePath("tiny.fit"), broken = dir.filePath("broken.fit");
        QVERIFY(save(tiny, false, 40, 30));
        for (const char *mode : { "off", "auto" }) {
            glow.setPath(tiny);
            glow.setMode(mode);
            QTRY_VERIFY(!glow.busy());
            QVERIFY2(!glow.available() && glow.look().isEmpty() && glow.whyNot().contains("small"), mode);
            glow.setPath({});
        }
        QFile file(broken);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("not a photo") > 0);
        file.close();
        glow.setPath(broken);
        QTRY_VERIFY(!glow.busy());
        QVERIFY(!glow.available());
        glow.save(true, {});
        QVERIFY(!glow.saving());
    }

    void choosesAndExplains()
    {
        QTemporaryDir dir;
        const QString placed = dir.filePath("placed.fit"), lost = dir.filePath("lost.fit");
        QVERIFY(save(placed) && save(lost, false));
        SkyGlowService glow;
        glow.setPath(placed);
        QCOMPARE(glow.mode(), "off");
        QCOMPARE(glow.look(), "");
        QTRY_VERIFY(!glow.busy());
        QVERIFY(glow.available() && glow.points().isEmpty());
        glow.setMode("auto");
        QVERIFY(glow.busy() && glow.chosen().isEmpty());
        QVERIFY(glow.look().startsWith("gl=1&gk="));
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(glow.chosen(), "strong");
        QVERIFY(!glow.reason().isEmpty() && glow.warning().isEmpty());
        QCOMPARE(glow.settings().value("shape").toString(), "flexible");
        QVERIFY(!glow.changedByHand());
        QVERIFY(count(glow.points(), false) > 100 && count(glow.areas(), false) > 0);
        glow.setMode("gentle");
        QVERIFY(glow.chosen().isEmpty() && glow.reason().isEmpty());
        QVERIFY(glow.look().startsWith("gl=2&"));
        QCOMPARE(glow.settings().value("shape").toString(), "curve");
        glow.setPath(lost);
        QCOMPARE(glow.mode(), "off");
        glow.setMode("auto");
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(glow.chosen(), "gentle");
        QVERIFY(glow.reason().contains("where in the sky"));
        glow.setMode("nonsense");
        QCOMPARE(glow.mode(), "auto");
    }

    void settingsFollowTheContract()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("set.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setPath(path);
        glow.setMode("auto");
        QTRY_VERIFY(!glow.busy());
        QString look = glow.look();
        glow.set("count", 0.8);
        QCOMPARE(glow.mode(), "auto");
        QVERIFY(glow.look() != look && glow.changedByHand());
        look = glow.look();
        glow.set("count", 0.8);
        glow.set("count", "much");
        glow.set("count", std::nan(""));
        glow.set("nothing", 1);
        QCOMPARE(glow.look(), look);
        glow.set("tolerance", 7);
        QCOMPARE(glow.settings().value("tolerance").toDouble(), 1.0);
        glow.set("shape", "straight");
        QCOMPARE(glow.mode(), "gentle");
        QCOMPARE(glow.settings().value("shape").toString(), "straight");
        glow.set("shape", "flexible");
        QCOMPARE(glow.mode(), "strong");
        glow.set("shape", "curve");
        QCOMPARE(glow.mode(), "gentle");
        glow.set("shape", "round");
        QCOMPARE(glow.settings().value("shape").toString(), "curve");
        glow.set("shape", "straight");
        glow.setMode("auto");
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(glow.settings().value("shape").toString(), "flexible");
        glow.reset();
        QCOMPARE(glow.mode(), "auto");
        QVERIFY(!glow.changedByHand() && !glow.canUndo());
    }

    void onlyTheNewestCounts()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("newest.fit"), other = dir.filePath("other.fit");
        QVERIFY(save(path, true, 900, 1200) && save(other, false));
        SkyGlowService glow;
        glow.setPath(path);
        glow.setMode("strong");
        QTRY_VERIFY(!glow.busy());
        const auto points = [&] { return count(glow.points(), false); };
        for (int k = 0; k <= 60; ++k) {
            glow.set("count", k < 60 ? k / 60.0 : 0.1);
            if (k % 7 == 0) QTest::qWait(3);
        }
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(points(), 170);
        QTest::qWait(300);
        QCOMPARE(points(), 170);
        glow.set("count", 0.9);
        glow.setPath(other);
        QCOMPARE(glow.mode(), "off");
        QTest::qWait(500);
        QVERIFY(glow.points().isEmpty() && glow.chosen().isEmpty() && !glow.busy());
        glow.setPath(path);
        QCOMPARE(glow.settings().value("count").toDouble(), 0.9);
        glow.setMode("auto");
    }

    void nothingIsReadAgain()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("once.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setPath(path);
        glow.setMode("auto");
        QTRY_VERIFY(!glow.busy());
        QVERIFY(!PictureMaker::make(path, Look::from("f=1&" + glow.look())).isNull());
        QTest::qWait(700);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList { "once.fit" });
        QVERIFY(QFile::remove(path));
        PictureMaker::forget();
        glow.set("smoothness", 0.9);
        glow.addPoint(0.3, 0.3);
        glow.addCircle(0.7, 0.7, 0.1);
        glow.setMode("gentle");
        glow.setMode("strong");
        QTRY_VERIFY(!glow.busy());
        QVERIFY(glow.available());
        QCOMPARE(PictureMaker::make(path, Look::from(glow.look())).size(), QSize(300, 400));
        QCOMPARE(PictureMaker::make(path, Look::from("gv=1&f=1&" + glow.look())).size(), QSize(300, 400));
        glow.setPath({});
        QVERIFY(PictureMaker::make(path, Look::from("gl=3")).isNull());
    }

    void pointsCanBeChangedAndTakenBack()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("points.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setPath(path);
        glow.addPoint(0.5, 0.5);
        QVERIFY(!glow.canUndo());
        glow.setMode("strong");
        QTRY_VERIFY(!glow.busy());
        const int before = count(glow.points(), false);
        glow.addPoint(0.25, 1.5);
        QCOMPARE(count(glow.points(), true), 1);
        QTRY_VERIFY(!glow.busy());
        QVariantMap own = first(glow.points(), true);
        QCOMPARE(own.value("y").toDouble(), 1.0);
        QVERIFY(own.value("used").toBool());
        glow.movePoint(own.value("id").toInt(), 0.4, 0.6);
        QCOMPARE(withId(glow.points(), own.value("id").toInt()).value("x").toDouble(), 0.4);
        const int placed = first(glow.points(), false).value("id").toInt();
        glow.movePoint(placed, 0.1, 0.2);
        QCOMPARE(count(glow.points(), true), 2);
        QVERIFY(withId(glow.points(), placed).value("own").toBool());
        QTRY_VERIFY(!glow.busy());
        QVERIFY(withId(glow.points(), placed).value("own").toBool());
        const int another = first(glow.points(), false).value("id").toInt();
        glow.removePoint(another);
        QTRY_VERIFY(!glow.busy());
        QVERIFY(withId(glow.points(), another).isEmpty());
        glow.removePoint(123456);
        glow.movePoint(123456, 0.1, 0.1);
        for (int k = 0; k < 4; ++k) { QVERIFY(glow.canUndo()); glow.undo(); }
        QVERIFY(!glow.canUndo() && glow.canRedo() && !glow.changedByHand());
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.points(), false), before);
        QCOMPARE(count(glow.points(), true), 0);
        for (int k = 0; k < 4; ++k) glow.redo();
        QVERIFY(!glow.canRedo());
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.points(), true), 2);
        QVERIFY(withId(glow.points(), another).isEmpty());
        glow.set("tolerance", 0.3);
        QCOMPARE(count(glow.points(), true), 2);
        glow.placeAgain();
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.points(), true), 0);
        glow.undo();
        QCOMPARE(count(glow.points(), true), 2);
        QCOMPARE(glow.settings().value("tolerance").toDouble(), 0.3);
        glow.addPoint(0.9, 0.9);
        QVERIFY(!glow.canRedo());
    }

    void areasCanBeChangedAndTakenBack()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("areas.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setPath(path);
        glow.setMode("strong");
        QTRY_VERIFY(!glow.busy());
        const int before = count(glow.areas(), false);
        QVERIFY(before > 0);
        glow.addCircle(0.3, 0.4, 0.1);
        const int circle = first(glow.areas(), true).value("id").toInt();
        QCOMPARE(withId(glow.areas(), circle).value("kind").toString(), "circle");
        glow.moveArea(circle, 0.1, -0.1);
        glow.resizeArea(circle, 0.2);
        QCOMPARE(withId(glow.areas(), circle).value("x").toDouble(), 0.4);
        QCOMPARE(withId(glow.areas(), circle).value("y").toDouble(), 0.3);
        QCOMPARE(withId(glow.areas(), circle).value("r").toDouble(), 0.2);
        const auto at = [](double x, double y) { return QVariantMap { { "x", x }, { "y", y } }; };
        glow.addOutline({ at(0.2, 0.2), at(0.4, 0.2) });
        QCOMPARE(count(glow.areas(), true), 1);
        glow.addOutline({ at(0.2, 0.6), at(0.6, 0.6), at(0.6, 0.7), at(0.2, 0.7) });
        QVariantMap free = glow.areas().last().toMap();
        QCOMPARE(free.value("kind").toString(), "free");
        QVERIFY(std::abs(free.value("x").toDouble() - 0.4) < 1e-9 && std::abs(free.value("y").toDouble() - 0.65) < 1e-9 && std::abs(free.value("r").toDouble() - 0.2) < 1e-9);
        glow.resizeArea(free.value("id").toInt(), 0.1);
        free = withId(glow.areas(), free.value("id").toInt());
        QVERIFY(std::abs(free.value("outline").toList().first().toMap().value("x").toDouble() - 0.3) < 1e-9);
        glow.moveArea(free.value("id").toInt(), 0.1, 0.1);
        free = withId(glow.areas(), free.value("id").toInt());
        QVERIFY(std::abs(free.value("outline").toList().first().toMap().value("y").toDouble() - 0.725) < 1e-9);
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.areas(), true), 2);
        const QVariantMap known = first(glow.areas(), false);
        const int id = known.value("id").toInt();
        glow.moveArea(id, 0.05, 0.0);
        QVERIFY(withId(glow.areas(), id).value("own").toBool());
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.areas(), false), before - 1);
        QVERIFY(std::abs(withId(glow.areas(), id).value("x").toDouble() - known.value("x").toDouble() - 0.05) < 1e-9);
        glow.removeArea(id);
        QVERIFY(withId(glow.areas(), id).isEmpty());
        glow.undo();
        glow.undo();
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(count(glow.areas(), false), before);
        QCOMPARE(withId(glow.areas(), id), known);
        glow.removeArea(id);
        QTRY_VERIFY(!glow.busy());
        QVERIFY(withId(glow.areas(), id).isEmpty());
        while (glow.canUndo()) glow.undo();
        QVERIFY(!glow.changedByHand());
    }

    void finishBorrowsAutomatic()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("finish.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setPath(path);
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.mode(), "auto");
        QTRY_VERIFY(!glow.busy());
        QCOMPARE(glow.chosen(), "strong");
        glow.useAutomaticForFinish(false);
        QCOMPARE(glow.mode(), "off");
        glow.useAutomaticForFinish(true);
        QTest::qWait(600);
        QVERIFY(!SkyGlowStore::settings(path));
        glow.setMode("off");
        QCOMPARE(glow.mode(), "off");
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.mode(), "off");
        glow.useAutomaticForFinish(false);
        QCOMPARE(glow.mode(), "off");
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.mode(), "auto");
        glow.setMode("gentle");
        glow.useAutomaticForFinish(false);
        QCOMPARE(glow.mode(), "gentle");
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.mode(), "gentle");
        glow.useAutomaticForFinish(false);
        glow.setMode("off");
        glow.useAutomaticForFinish(true);
        glow.setMode("auto");
        glow.useAutomaticForFinish(false);
        QCOMPARE(glow.mode(), "auto");
        QTest::qWait(600);
        QCOMPARE(int(SkyGlowStore::settings(path)->mode), int(SkyGlow::Mode::Automatic));
    }

    void anotherPhotoEndsTheBorrowing()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("one.fit"), other = dir.filePath("two.fit");
        QVERIFY(save(path) && save(other, true, 300, 400, 3, 5));
        SkyGlowService glow;
        glow.setPath(path);
        glow.useAutomaticForFinish(true);
        QTRY_VERIFY(!glow.busy());
        glow.setPath(other);
        QCOMPARE(glow.mode(), "off");
        QCOMPARE(glow.look(), "");
        glow.setPath(path);
        QCOMPARE(glow.mode(), "off");
        glow.useAutomaticForFinish(true);
        QCOMPARE(glow.mode(), "auto");
        glow.setPath({});
        QTest::qWait(600);
        QVERIFY(!SkyGlowStore::settings(path) && !SkyGlowStore::settings(other));
    }

    void settingsComeBack()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("kept.fit"), other = dir.filePath("another.fit");
        QVERIFY(save(path) && save(other, true, 300, 400, 3, 9));
        {
            SkyGlowService glow;
            glow.setPath(path);
            glow.setMode("strong");
            QTRY_VERIFY(!glow.busy());
            glow.set("amount", 0.7);
            glow.set("divide", true);
            glow.addPoint(0.2, 0.3);
            glow.addCircle(0.8, 0.8, 0.1);
            QTRY_VERIFY(!glow.busy());
            glow.copySettings();
            QVERIFY(glow.hasCopied());
            glow.setPath(other);
            QCOMPARE(glow.mode(), "off");
            glow.useCopied();
            QCOMPARE(glow.mode(), "strong");
            QCOMPARE(glow.settings().value("amount").toDouble(), 0.7);
            QCOMPARE(count(glow.points(), true) + count(glow.areas(), true), 0);
            glow.reset();
            QCOMPARE(glow.mode(), "auto");
        }
        SkyGlowService glow;
        QElapsedTimer clock;
        clock.start();
        glow.setPath(path);
        QCOMPARE(glow.mode(), "strong");
        QTRY_VERIFY(!glow.busy());
        QVERIFY(glow.settings().value("divide").toBool() && !glow.canUndo());
        QCOMPARE(count(glow.points(), true), 1);
        QCOMPARE(count(glow.areas(), true), 1);
        glow.reset();
        glow.setMode("off");
        glow.setPath({});
        QVERIFY(!SkyGlowStore::settings(path));
    }

    void savesBesideThePhoto()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("mine.fit");
        QVERIFY(save(path));
        const QByteArray before = sumOf(path);
        SkyGlowService glow;
        glow.setPath(path);
        glow.save(true, {});
        QVERIFY(!glow.saving());
        glow.setMode("auto");
        QTRY_VERIFY(!glow.busy());
        glow.save(true, {});
        QVERIFY(glow.saving());
        QTRY_VERIFY(!glow.saving());
        QCOMPARE(glow.lastError(), "");
        QCOMPARE(glow.savedPath(), dir.filePath("mine_no-glow.fit"));
        QCOMPARE(glow.savedGlowPath(), dir.filePath("mine_glow.fit"));
        QCOMPARE(sumOf(path), before);
        const FitsColorData original = FitsPixelReader::readColor(path, true, true), flat = FitsPixelReader::readColor(glow.savedPath(), true, true), light = FitsPixelReader::readColor(glow.savedGlowPath(), true, true);
        QVERIFY(original.valid && flat.valid && light.valid);
        QCOMPARE(flat.width, 300);
        const auto mean = [](const std::vector<float> &v, int x0, int x1) {
            double sum = 0; int n = 0;
            for (int y = 0; y < 400; ++y) for (int x = x0; x < x1; ++x) { sum += v[size_t(y) * 300 + x]; ++n; }
            return sum / n;
        };
        QVERIFY(mean(original.b, 270, 300) - mean(original.b, 0, 30) > 20.0);
        QVERIFY(std::abs(mean(flat.b, 270, 300) - mean(flat.b, 0, 30)) < 2.0);
        QVERIFY(mean(light.b, 0, 300) > 900.0);
        const double shift = double(flat.b[500]) + light.b[500] - original.b[500];
        QVERIFY(std::abs(double(flat.b[90000]) + light.b[90000] - original.b[90000] - shift) < 0.01);
        QFile saved(glow.savedPath());
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const QByteArray header = saved.read(5760);
        QVERIFY(header.contains("HISTORY Meridian 9.9: light pollution removed, Strong (chosen") && header.contains("FILTER  = 'LP'"));
        QVERIFY(!header.contains(dir.path().toLatin1()));
        glow.save(false, {});
        QTRY_VERIFY(!glow.saving());
        QCOMPARE(glow.savedPath(), dir.filePath("mine_no-glow_1.fit"));
        QCOMPARE(glow.savedGlowPath(), "");
        glow.clearSaved();
        QCOMPARE(glow.savedPath(), "");
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 4);
    }

    void savingCanFailOrStop()
    {
        QTemporaryDir dir, elsewhere;
        const QString path = dir.filePath("mine.fit");
        QVERIFY(save(path));
        SkyGlowService glow;
        glow.setTelescope(dir.path());
        glow.setPath(path);
        glow.setMode("strong");
        QTRY_VERIFY(!glow.busy());
        glow.save(true, {});
        QTRY_VERIFY(!glow.saving());
        QVERIFY(glow.needsFolder() && glow.lastError().contains("telescope") && glow.savedPath().isEmpty());
        glow.save(true, dir.filePath("missing"));
        QTRY_VERIFY(!glow.saving());
        QVERIFY(glow.needsFolder());
        glow.save(true, elsewhere.path());
        QTRY_VERIFY(!glow.saving());
        QVERIFY2(!glow.needsFolder() && QFileInfo::exists(elsewhere.filePath("mine_glow.fit")), qPrintable(glow.lastError()));
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
        for (const int wait : { 0, 1, 3, 8 }) {
            QTemporaryDir fresh;
            glow.save(true, fresh.path());
            if (wait) QTest::qWait(wait);
            glow.cancelSave();
            QTRY_VERIFY(!glow.saving());
            const int files = int(QDir(fresh.path()).entryList(QDir::Files | QDir::Hidden).size());
            QCOMPARE(files, glow.savedPath().isEmpty() ? 0 : 2);
            QCOMPARE(glow.lastError().isEmpty(), !glow.savedPath().isEmpty());
        }
        glow.addCircle(0.5, 0.5, 2.0);
        QTRY_VERIFY(!glow.busy());
        QVERIFY(!glow.warning().isEmpty());
        QTemporaryDir none;
        glow.save(true, none.path());
        QTRY_VERIFY(!glow.saving());
        QVERIFY(!glow.lastError().isEmpty() && QDir(none.path()).isEmpty());
    }

    void closingWhileBusyIsSafe()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("busy.fit");
        QVERIFY(save(path, true, 900, 1200));
        for (int k = 0; k < 8; ++k) {
            SkyGlowService glow;
            glow.setPath(path);
            glow.setMode(k % 2 ? "auto" : "strong");
            glow.set("count", k / 8.0);
            if (k > 3) glow.save(true, {});
            QTest::qWait(k * 9);
        }
        QVERIFY(QDir(dir.path()).entryList({ ".meridian*" }, QDir::Files | QDir::Hidden).isEmpty());
    }
};

QTEST_MAIN(TestSkyGlowService)
#include "tst_skyglowservice.moc"
