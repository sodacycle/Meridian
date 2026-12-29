#include "syntheticfits.h"

#include "appsettings.h"
#include "fitsparser.h"
#include "fitspixelreader.h"
#include "fitsscanner.h"
#include "objectpictures.h"
#include "schedulerservice.h"
#include "sessionstore.h"
#include "skyplacement.h"
#include "solarsystem.h"
#include "weatherservice.h"
#include "webstore.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class TestOutside : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    static void photo(const QString &path, const QList<std::pair<QString, QString>> &extra = {}, const QString &bits = "16", int width = 32, int height = 32)
    {
        QByteArray h = SyntheticFits::numberCard("SIMPLE", "T") + SyntheticFits::numberCard("BITPIX", bits) + SyntheticFits::numberCard("NAXIS", "2")
            + SyntheticFits::numberCard("NAXIS1", QString::number(width)) + SyntheticFits::numberCard("NAXIS2", QString::number(height))
            + SyntheticFits::textCard("IMAGETYP", "Light") + SyntheticFits::textCard("OBJECT", "M 42") + SyntheticFits::textCard("DATE-OBS", "2026-01-10T03:00:00");
        for (const auto &[key, value] : extra) h += SyntheticFits::numberCard(key, value);
        h += SyntheticFits::card("END");
        SyntheticFits::padToBlock(h, ' ');
        h += QByteArray(qsizetype(width) * height * 2, '\x05');
        SyntheticFits::padToBlock(h, '\0');
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(h) == h.size());
    }

    static QVariantList scan(const QString &folder, bool *ended = nullptr)
    {
        FitsScanner scanner;
        QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
        scanner.addDirectory(folder);
        scanner.scanDirectories();
        const bool finished = done.wait(15000);
        if (ended) *ended = finished;
        if (!finished) {
            scanner.cancel();
            done.wait(5000);
            return {};
        }
        return done.last().at(0).toList();
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_outside");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    }
    void init() { QSettings().clear(); }

    void linkedFoldersEnd()
    {
#ifdef Q_OS_WIN
        QSKIP("Links need special rights on Windows");
#endif
        QTemporaryDir dir;
        const QString photos = dir.filePath("photos"), other = dir.filePath("other");
        photo(photos + "/one/a.fit");
        photo(other + "/b.fit");
        QVERIFY(QFile::link(photos, photos + "/one/back"));
        QVERIFY(QFile::link(photos + "/one", photos + "/one/here"));
        QVERIFY(QFile::link(other, photos + "/there"));
        QVERIFY(QFile::link(other, other + "/again"));
        QVERIFY(QFile::link(photos, other + "/round"));
        bool ended = false;
        const QVariantList found = scan(photos, &ended);
        QVERIFY(ended);
        QCOMPARE(found.size(), 2);
        FitsScanner scanner;
        scanner.addDirectory(photos);
        QCOMPARE(scanner.listFitsFiles().size(), 2);
        FitsScanner through;
        QVERIFY(QFile::link(photos, dir.filePath("door")));
        through.addDirectory(dir.filePath("door"));
        QCOMPARE(through.listFitsFiles().size(), 2);
    }

    void oddNumbersInAHeader()
    {
        QTemporaryDir dir;
        photo(dir.filePath("p/a.fit"), { { "EXPTIME", "1e300" }, { "TOTALEXP", "-inf" } });
        photo(dir.filePath("p/b.fit"), { { "EXPTIME", "nan" } });
        photo(dir.filePath("p/c.fit"), { { "EXPTIME", "20" } });
        double total = 0.0;
        const QVariantList found = scan(dir.filePath("p"));
        QCOMPARE(found.size(), 3);
        for (const QVariant &one : found) total += one.toMap().value("Total Exposure Time s").toDouble();
        QCOMPARE(total, 20.0);
        QCOMPARE(FitsScanner::formatHMS(3661), QString("1h 1m 1s"));
        QVERIFY(!FitsScanner::formatHMS(1e300).isEmpty());
        QVERIFY(!FitsScanner::formatHMS(qQNaN()).isEmpty());

        for (const char *bits : { "-2147483648", "24", "128", "0", "-16", "nan" }) {
            photo(dir.filePath("bits.fit"), {}, bits);
            QVERIFY2(!FitsPixelReader::read(dir.filePath("bits.fit")).valid, bits);
            QVERIFY2(!FitsPixelReader::readColor(dir.filePath("bits.fit"), true).valid, bits);
        }
        photo(dir.filePath("bits.fit"));
        QVERIFY(FitsPixelReader::read(dir.filePath("bits.fit")).valid);
        SkyPlacement::topRowFirst({ { "NAXIS1", "nan" }, { "NAXIS2", "1e300" } });
    }

    void photosTooLargeForTheMemory()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("large.fit");
        const auto make = [&](int side) {
            QByteArray h = SyntheticFits::numberCard("SIMPLE", "T") + SyntheticFits::numberCard("BITPIX", "8") + SyntheticFits::numberCard("NAXIS", "2")
                + SyntheticFits::numberCard("NAXIS1", QString::number(side)) + SyntheticFits::numberCard("NAXIS2", QString::number(side))
                + SyntheticFits::textCard("BAYERPAT", "GRBG") + SyntheticFits::card("END");
            SyntheticFits::padToBlock(h, ' ');
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(h) == h.size() && file.resize(h.size() + (qint64(side) * side / 2880 + 1) * 2880);
        };
        QVERIFY(make(4000));
        QVERIFY(!FitsPixelReader::tooBig(path));
        if (!make(22000)) QSKIP("this drive cannot hold sparse files");
        if (FitsPixelReader::freeMemory() > 17LL * 1024 * 1024 * 1024) QSKIP("this computer has room for it");
        QVERIFY(FitsPixelReader::tooBig(path));
        QVERIFY(!FitsPixelReader::readColor(path, true, true).valid);
    }

    void oddCometsAreLeftOut()
    {
        const QByteArray good = "0002P         2027 02 10.2272  0.338583  0.847330  187.2887  334.0197   11.3479  20261223  14.7  4.0  2P/Encke\n";
        QCOMPARE(SolarSystem::readComets(good).size(), 1);
        for (const char *year : { "1e15", "9e99", "-9e9", "nan " }) QVERIFY2(SolarSystem::readComets(QByteArray(good).replace(14, 4, year)).isEmpty(), year);
        QVERIFY(SolarSystem::readComets(QByteArray(good).replace(19, 2, "13")).isEmpty());
        QVERIFY(SolarSystem::readComets(QByteArray(good).replace(22, 7, "9999999")).isEmpty());
    }

    void damagedSettings()
    {
        {
            QSettings kept;
            kept.setValue("location/pinned", true);
            kept.setValue("location/latitude", "1e300");
            kept.setValue("location/longitude", "nan");
            kept.setValue("weather/latitude", "inf");
            kept.setValue("weather/longitude", 7);
            kept.setValue("scheduler_blocks/size", 2147483647);
            kept.setValue("scheduler_blocks/1/object", "M 42");
            kept.setValue("scheduler_blocks/1/date", "2026-12-29");
            kept.setValue("scheduler_blocks/1/start", 60);
            kept.setValue("scheduler_blocks/1/end", 120);
            kept.setValue("scheduler_blocks/2/object", "M 31");
            kept.setValue("scheduler_blocks/2/date", "2026-12-29");
            kept.setValue("scheduler_blocks/2/start", 1);
            kept.setValue("scheduler_blocks/2/end", 2147483647);
            kept.setValue("scheduler/size", 2147483647);
        }
        QElapsedTimer timer;
        timer.start();
        const AppSettings settings;
        QVERIFY(!settings.locationPinned());
        QCOMPARE(settings.pinnedLatitude(), 0.0);
        const WeatherService weather;
        QCOMPARE(weather.latitude(), 0.0);
        QCOMPARE(weather.longitude(), 0.0);
        const SchedulerService plan;
        QCOMPARE(plan.plannedForDate("2026-12-29"), QStringList("M 42"));
        QVERIFY(timer.elapsed() < 20000);
    }

    void keptWebPagesMustBeWebPages()
    {
        const WebStore store;
        QDir().mkpath(WebStore::picturesFolder());
        QFile list(WebStore::picturesFolder() + "/list.json");
        QVERIFY(list.open(QIODevice::WriteOnly));
        QImage picture(4, 4, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QJsonObject all;
        const QStringList pages { "file:///etc/passwd", "https://en.wikipedia.org/wiki/x", "smb://host/x" };
        for (int k = 0; k < pages.size(); ++k) {
            QVERIFY(picture.save(WebStore::picturesFolder() + QString("/%1.jpg").arg(k)));
            all[QString("M %1").arg(k + 1)] = QJsonObject { { "file", QString("%1.jpg").arg(k) }, { "credit", "x" }, { "page", pages.at(k) }, { "asked", double(QDateTime::currentSecsSinceEpoch()) } };
        }
        list.write(QJsonDocument(all).toJson());
        list.close();
        ObjectPictures pictures(nullptr);
        pictures.setChoice("web");
        pictures.want({ "M 1", "M 2", "M 3" });
        QCOMPARE(pictures.pictures().value("M 1").toMap().value("credit").toString(), QString("x"));
        QCOMPARE(pictures.pictures().value("M 1").toMap().value("page").toString(), QString());
        QCOMPARE(pictures.pictures().value("M 2").toMap().value("page").toString(), pages.at(1));
        QCOMPARE(pictures.pictures().value("M 3").toMap().value("page").toString(), QString());
    }
};

QTEST_MAIN(TestOutside)
#include "tst_outside.moc"
