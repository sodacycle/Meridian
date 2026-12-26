#include "appsettings.h"
#include "catalogservice.h"
#include "fitsscanner.h"
#include "photogallerymodel.h"
#include "plannerservice.h"
#include "tonightpicksmodel.h"

#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>
#include <ctime>
#include <limits>

class TestFrontDoor : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void settingsStartSimple();
    void settingsAreRemembered();
    void settingsAnnounceRealChangesOnly();
    void theJpegChoiceIsRemembered();
    void jpegsAreOfferedOnceUntilThereAreMore();
    void placeIsCheckedAndRemembered();
    void earlierConsentIsKept();

    void sunIsWhereItShouldBe();
    void nightStartsNow();
    void nightAfterSunriseIsTheNextOne();
    void picksAreSensible_data();
    void picksAreSensible();
    void picksFollowTheHemisphere();
    void noPicksWhenItNeverGetsDark_data();
    void noPicksWhenItNeverGetsDark();
    void polarWinterHasPicks_data();
    void polarWinterHasPicks();
    void picksRespectTheView();
    void picksNeedAPlaceAndACatalog();
    void picksUpdateThemselvesOnce();
    void picksAreReadableEverywhere();
    void plainNamesAndPlaces();

    void galleryStartsEmpty();
    void galleryGroupsByObject();
    void galleryHandlesOddPhotos();
    void galleryFollowsItsScanner();
    void durationsReadNaturally_data();
    void durationsReadNaturally();
    void nightsBelongToTheEvening_data();
    void nightsBelongToTheEvening();

private:
    QTemporaryDir  m_dir;
    CatalogService m_catalog;

    void place(TonightPicksModel &model, double latitude, double longitude, int nightOffset = 0);
    int daysUntil(int month, int day) const;
};

namespace {

QVariantMap photo(const QString &target, const QString &start, const QString &path,
                  bool rejected = false, const QString &frameType = QStringLiteral("LIGHT"))
{
    return { { "Frame Type", frameType }, { "Target", target }, { "Start Time UTC", start },
             { "Path", path }, { "Rejected", rejected } };
}

QVariantMap target(const QString &name, int count, double seconds)
{
    return { { "Target", name }, { "FITS Count", count }, { "Total Integration Time s", seconds } };
}

qint64 utc(int year, int month, int day, int hour, int minute = 0)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone::utc()).toMSecsSinceEpoch();
}

}

void TestFrontDoor::initTestCase()
{
    qputenv("TZ", "America/New_York");
    tzset();
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_frontdoor");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_dir.filePath("system"));
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QVERIFY(m_catalog.ready());
}

void TestFrontDoor::init()
{
    QSettings().clear();
}

void TestFrontDoor::settingsStartSimple()
{
    const AppSettings settings;
    QVERIFY(!settings.advanced());
    QVERIFY(settings.lastScreen().isEmpty());
    QVERIFY(!settings.welcomePending());
    QVERIFY(!settings.locationPinned());
}

void TestFrontDoor::settingsAreRemembered()
{
    {
        AppSettings settings;
        settings.setLastScreen("photos");
        settings.setWelcomePending(true);
        QVERIFY(settings.pinLocation(-33.87, 151.21));
    }
    QVERIFY(QFileInfo::exists(QSettings().fileName()));
    {
        AppSettings settings;
        QVERIFY(!settings.advanced());
        QCOMPARE(settings.lastScreen(), QString("photos"));
        QVERIFY(settings.welcomePending());
        QVERIFY(settings.locationPinned());
        QCOMPARE(settings.pinnedLatitude(), -33.87);
        QCOMPARE(settings.pinnedLongitude(), 151.21);
        settings.setWelcomePending(false);
        settings.setAdvanced(true);
        settings.unpinLocation();
    }
    const AppSettings settings;
    QVERIFY(settings.advanced());
    QVERIFY(!settings.welcomePending());
    QVERIFY(!settings.locationPinned());
}

void TestFrontDoor::settingsAnnounceRealChangesOnly()
{
    AppSettings settings;
    QSignalSpy advanced(&settings, &AppSettings::advancedChanged);
    QSignalSpy welcome(&settings, &AppSettings::welcomePendingChanged);
    QSignalSpy screen(&settings, &AppSettings::lastScreenChanged);
    settings.setAdvanced(false);
    settings.setWelcomePending(false);
    settings.setLastScreen(QString());
    QCOMPARE(advanced.count() + welcome.count() + screen.count(), 0);
    settings.setAdvanced(true);
    settings.setAdvanced(true);
    settings.setWelcomePending(true);
    settings.setLastScreen("tools");
    QCOMPARE(advanced.count(), 1);
    QCOMPARE(welcome.count(), 1);
    QCOMPARE(screen.count(), 1);
}

void TestFrontDoor::theJpegChoiceIsRemembered()
{
    QCOMPARE(AppSettings().jpegChoice(), QString("separate"));
    for (const char *choice : { "trash", "keep", "separate" }) {
        AppSettings settings;
        QSignalSpy changed(&settings, &AppSettings::jpegChoiceChanged);
        settings.setJpegChoice(choice);
        settings.setJpegChoice(choice);
        settings.setJpegChoice("burn");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(AppSettings().jpegChoice(), QString(choice));
    }
    QSettings().setValue("app/jpegChoice", "burn");
    QCOMPARE(AppSettings().jpegChoice(), QString("separate"));
}

void TestFrontDoor::jpegsAreOfferedOnceUntilThereAreMore()
{
    AppSettings settings;
    QVERIFY(!settings.offersJpegs("/a", 0));
    QVERIFY(settings.offersJpegs("/a", 5));
    settings.declineJpegs("/a", 5);
    QVERIFY(!settings.offersJpegs("/a", 5));
    QVERIFY(!AppSettings().offersJpegs("/a", 5));
    QVERIFY(settings.offersJpegs("/a", 6));
    QVERIFY(settings.offersJpegs("/b", 1));
    QVERIFY(!settings.offersJpegs("/a", 2));
    QVERIFY(settings.offersJpegs("/a", 3));
}

void TestFrontDoor::placeIsCheckedAndRemembered()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    AppSettings settings;
    QSignalSpy moved(&settings, &AppSettings::pinnedLocationChanged);
    QVERIFY(!settings.pinLocation(90.1, 0.0));
    QVERIFY(!settings.pinLocation(-91.0, 0.0));
    QVERIFY(!settings.pinLocation(10.0, 180.5));
    QVERIFY(!settings.pinLocation(nan, 10.0));
    QVERIFY(!settings.pinLocation(10.0, nan));
    QVERIFY(!settings.locationPinned());
    QCOMPARE(moved.count(), 0);
    QVERIFY(settings.pinLocation(-90.0, 180.0));
    QVERIFY(settings.locationPinned());
    settings.unpinLocation();
    settings.unpinLocation();
    QVERIFY(!settings.locationPinned());
    QCOMPARE(moved.count(), 2);
}

void TestFrontDoor::earlierConsentIsKept()
{
    QSettings().setValue("firstRun/consentAccepted", true);
    {
        AppSettings settings;
        settings.setWelcomePending(true);
        settings.setWelcomePending(false);
        settings.setAdvanced(true);
        settings.resetViewerDefaults();
    }
    QVERIFY(QSettings().value("firstRun/consentAccepted").toBool());
}

void TestFrontDoor::place(TonightPicksModel &model, double latitude, double longitude, int nightOffset)
{
    model.setCatalog(&m_catalog);
    model.setLatitude(latitude);
    model.setLongitude(longitude);
    model.setNightOffset(nightOffset);
    model.refresh();
}

int TestFrontDoor::daysUntil(int month, int day) const
{
    const QDate today = QDateTime::currentDateTimeUtc().date();
    QDate date(today.year(), month, day);
    if (date <= today)
        date = date.addYears(1);
    return static_cast<int>(today.daysTo(date));
}

void TestFrontDoor::sunIsWhereItShouldBe()
{
    const PlannerService sky(&m_catalog);
    const auto sun = [&](qint64 ms, double lat, double lon) {
        return TonightPicksModel::sunAltitude(sky, ms, lat, lon);
    };
    QVERIFY(std::abs(sun(utc(2026, 6, 21, 12), 23.44, 0.0) - 90.0) < 1.0);
    QVERIFY(std::abs(sun(utc(2026, 12, 21, 12), 51.5, 0.0) - 15.1) < 0.5);
    QVERIFY(std::abs(sun(utc(2026, 6, 21, 0), 60.0, 0.0) + 6.6) < 0.5);
    QVERIFY(std::abs(sun(utc(2026, 3, 20, 18, 7), 0.0, 0.0)) < 1.0);
    QVERIFY(sun(utc(2026, 3, 20, 12), 0.0, 180.0) < -85.0);
}

void TestFrontDoor::nightStartsNow()
{
    const PlannerService sky(&m_catalog);
    const qint64 now = utc(2026, 1, 15, 7);
    const auto night = TonightPicksModel::nightFor(sky, now, 40.0, -75.0, 0);
    QVERIFY(!night.darkMs.isEmpty());
    QVERIFY(night.darkMs.first() >= now);
    QVERIFY(night.darkMs.first() - now <= 10 * 60000);
    QVERIFY(night.darkMs.last() < utc(2026, 1, 15, 12));
    for (const qint64 ms : night.darkMs)
        QVERIFY(TonightPicksModel::sunAltitude(sky, ms, 40.0, -75.0) < -12.0);

    const auto tomorrow = TonightPicksModel::nightFor(sky, now, 40.0, -75.0, 1);
    QVERIFY(tomorrow.darkMs.first() > utc(2026, 1, 15, 21));
    QVERIFY(tomorrow.darkMs.last() < utc(2026, 1, 16, 12));
}

void TestFrontDoor::nightAfterSunriseIsTheNextOne()
{
    const PlannerService sky(&m_catalog);
    for (const double longitude : { -179.0, -75.0, 0.0, 139.7, 179.0 }) {
        const qint64 noon = utc(2026, 1, 15, 12) - static_cast<qint64>(longitude / 15.0 * 3600000.0);
        for (const int hour : { -3, 0, 5 }) {
            const qint64 now = noon + hour * 3600000;
            const auto night = TonightPicksModel::nightFor(sky, now, 40.0, longitude, 0);
            QVERIFY(!night.darkMs.isEmpty());
            QVERIFY(night.darkMs.first() > noon);
            QVERIFY(night.darkMs.last() < noon + 24 * 3600000);
        }
    }
}

void TestFrontDoor::picksAreSensible_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("longitude");
    QTest::newRow("Philadelphia") << 40.0 << -75.2;
    QTest::newRow("London") << 51.5 << -0.1;
    QTest::newRow("Tokyo") << 35.7 << 139.7;
    QTest::newRow("Singapore") << 1.35 << 103.8;
    QTest::newRow("Sydney") << -33.9 << 151.2;
    QTest::newRow("Punta Arenas") << -53.2 << -70.9;
}

void TestFrontDoor::picksAreSensible()
{
    QFETCH(double, latitude);
    QFETCH(double, longitude);
    const PlannerService sky(&m_catalog);
    TonightPicksModel model;
    for (int offset = 0; offset < 365; offset += 45) {
        place(model, latitude, longitude, offset);
        QVERIFY(model.getsDark());
        const int fewest = offset == 0 ? 1 : 6;
        QVERIFY2(model.count() >= fewest, qPrintable(QString("only %1 picks %2 days ahead").arg(model.count()).arg(offset)));
        QVERIFY(model.count() <= 12);

        const auto night = TonightPicksModel::nightFor(sky, QDateTime::currentMSecsSinceEpoch(),
                                                       latitude, longitude, offset);
        const QList<TonightPick> picks = model.choose(night, 12);
        QCOMPARE(picks.size(), model.count());
        QSet<QString> titles;
        for (const TonightPick &pick : picks) {
            const double lst = sky.lst(sky.toJD(static_cast<double>(pick.bestMs)), longitude);
            QVERIFY(!pick.entry.commonName.isEmpty());
            QVERIFY(pick.entry.mag <= 8.0);
            QVERIFY(pick.altitude >= 25.0);
            QVERIFY(std::abs(sky.altitudeDeg(pick.entry.raHours, pick.entry.decDeg, latitude, lst) - pick.altitude) < 0.01);
            QVERIFY(TonightPicksModel::sunAltitude(sky, pick.bestMs, latitude, longitude) < -6.0);
            titles.insert(TonightPicksModel::titleFor(pick.entry.name, pick.entry.commonName));
        }
        QCOMPARE(titles.size(), picks.size());
    }
}

void TestFrontDoor::picksFollowTheHemisphere()
{
    const auto yearOfPicks = [this](double latitude) {
        QSet<QString> names;
        TonightPicksModel model;
        for (int offset = 0; offset < 365; offset += 30) {
            place(model, latitude, 10.0, offset);
            for (int row = 0; row < model.count(); ++row)
                names.insert(model.entryAt(row).name);
        }
        return names;
    };
    const QSet<QString> north = yearOfPicks(52.0);
    const QSet<QString> south = yearOfPicks(-34.0);
    for (const char *name : { "NGC224", "NGC1976", "NGC6205" })
        QVERIFY2(north.contains(name), name);
    for (const char *name : { "NGC5139", "NGC104", "NGC3372" }) {
        QVERIFY2(south.contains(name), name);
        QVERIFY2(!north.contains(name), name);
    }
    QVERIFY(!south.contains("NGC3031"));
}

void TestFrontDoor::noPicksWhenItNeverGetsDark_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<int>("month");
    QTest::newRow("Svalbard in June") << 78.2 << 6;
    QTest::newRow("North Pole in June") << 90.0 << 6;
    QTest::newRow("McMurdo in December") << -77.8 << 12;
    QTest::newRow("South Pole in December") << -90.0 << 12;
}

void TestFrontDoor::noPicksWhenItNeverGetsDark()
{
    QFETCH(double, latitude);
    QFETCH(int, month);
    TonightPicksModel model;
    place(model, latitude, 15.6, daysUntil(month, 21));
    QVERIFY(!model.getsDark());
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.rowCount(), 0);
    QVERIFY(model.entryAt(0).name.isEmpty());

    place(model, latitude > 0 ? 40.0 : -40.0, 15.6, 0);
    QVERIFY(model.getsDark());
    QVERIFY(model.count() > 0);
}

void TestFrontDoor::polarWinterHasPicks_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<int>("month");
    QTest::newRow("Svalbard in December") << 78.2 << 12;
    QTest::newRow("North Pole in December") << 90.0 << 12;
    QTest::newRow("McMurdo in June") << -77.8 << 6;
    QTest::newRow("South Pole in June") << -90.0 << 6;
}

void TestFrontDoor::polarWinterHasPicks()
{
    QFETCH(double, latitude);
    QFETCH(int, month);
    TonightPicksModel model;
    place(model, latitude, 15.6, daysUntil(month, 21));
    QVERIFY(model.getsDark());
    QVERIFY(model.count() >= 5);
    for (int row = 0; row < model.count(); ++row)
        QVERIFY(latitude > 0 ? model.entryAt(row).decDeg > 0.0 : model.entryAt(row).decDeg < 0.0);
}

void TestFrontDoor::picksRespectTheView()
{
    const PlannerService sky(&m_catalog);
    TonightPicksModel model;
    place(model, 45.0, 10.0, 1);
    const auto night = TonightPicksModel::nightFor(sky, QDateTime::currentMSecsSinceEpoch(), 45.0, 10.0, 1);
    const QVariantList southOnly { false, false, false, false, true, false, false, false };

    model.setViewSectors(southOnly);
    model.setViewMinAltitude(30.0);
    const auto unlimited = model.choose(night, 1000);
    model.setViewFilterEnabled(true);
    const auto limited = model.choose(night, 1000);
    QVERIFY(!limited.isEmpty());
    QVERIFY(limited.size() < unlimited.size());
    for (const TonightPick &pick : limited) {
        QVERIFY(pick.altitude >= 30.0);
        QVERIFY(std::abs(pick.azimuth - 180.0) <= 22.6);
    }

    model.setViewSectors({ false, false, false, false, false, false, false, false });
    QVERIFY(model.choose(night, 1000).isEmpty());
}

void TestFrontDoor::picksNeedAPlaceAndACatalog()
{
    TonightPicksModel model;
    model.refresh();
    QCOMPARE(model.count(), 0);
    QVERIFY(model.getsDark());

    model.setCatalog(&m_catalog);
    model.refresh();
    QCOMPARE(model.count(), 0);

    model.setCatalog(nullptr);
    model.setLatitude(45.0);
    model.setLongitude(10.0);
    model.refresh();
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.rowOf("NGC224"), -1);
    QVERIFY(model.entryAt(-1).name.isEmpty());
    QVERIFY(!model.data(QModelIndex(), Qt::DisplayRole).isValid());

}

void TestFrontDoor::picksUpdateThemselvesOnce()
{
    TonightPicksModel model;
    QSignalSpy changed(&model, &TonightPicksModel::picksChanged);
    model.setCatalog(&m_catalog);
    model.setLatitude(45.0);
    model.setLongitude(10.0);
    model.setNightOffset(3);
    QTRY_COMPARE(changed.count(), 1);
    QVERIFY(model.count() > 0);
    model.setNightOffset(3);
    QTest::qWait(20);
    QCOMPARE(changed.count(), 1);
}

void TestFrontDoor::picksAreReadableEverywhere()
{
    TonightPicksModel model;
    place(model, 45.0, 10.0);
    QVERIFY(model.count() > 0);
    const QHash<int, QByteArray> roles = model.roleNames();
    for (int row = 0; row < model.count(); ++row) {
        for (auto it = roles.cbegin(); it != roles.cend(); ++it)
            QVERIFY2(!model.data(model.index(row), it.key()).toString().isEmpty(), it.value().constData());
        QCOMPARE(model.rowOf(model.entryAt(row).name), row);
    }
    for (const CatalogEntry &entry : m_catalog.entries()) {
        const QString text = TonightPicksModel::kindTextFor(entry.type);
        QVERIFY(!text.isEmpty());
        QVERIFY2(text != entry.type || text == QLatin1String("Galaxy"), qPrintable(entry.type));
    }
}

void TestFrontDoor::plainNamesAndPlaces()
{
    QCOMPARE(TonightPicksModel::titleFor("NGC7000", "the North America Nebula,Other"), QString("North America Nebula"));
    QCOMPARE(TonightPicksModel::titleFor("NGC1", ""), QString("NGC1"));
    QCOMPARE(TonightPicksModel::titleFor("NGC1", " , "), QString("NGC1"));
    QCOMPARE(TonightPicksModel::kindFor("Planetary Nebula"), QString("shell"));
    QCOMPARE(TonightPicksModel::kindFor("Globular Cluster"), QString("globular"));
    QCOMPARE(TonightPicksModel::whereText(80.0, 10.0), QString("almost overhead"));
    QCOMPARE(TonightPicksModel::whereText(60.0, 180.0), QString("high in the south"));
    QCOMPARE(TonightPicksModel::whereText(40.0, 359.0), QString("halfway up in the north"));
    QCOMPARE(TonightPicksModel::whereText(26.0, 314.0), QString("fairly low in the north-west"));
}

void TestFrontDoor::galleryStartsEmpty()
{
    PhotoGalleryModel model;
    QCOMPARE(model.count(), 0);
    QVERIFY(!model.hasResult());
    QCOMPARE(model.rowOf("M31"), -1);
    QVERIFY(model.get(0).isEmpty());
    QVERIFY(model.get(-1).isEmpty());
    model.setScanner(nullptr);

    QSignalSpy changed(&model, &PhotoGalleryModel::countChanged);
    model.load({}, {});
    QVERIFY(model.hasResult());
    QCOMPARE(model.count(), 0);
    QCOMPARE(changed.count(), 1);
}

void TestFrontDoor::galleryGroupsByObject()
{
    PhotoGalleryModel model;
    model.load({ photo("M31", "2026-09-01 03:00:00", "/a/1.fit"),
                 photo("M31", "2026-09-02 03:00:00", "/a/2.fit"),
                 photo("M31", "2026-09-03 03:00:00", "/a/3.fit", true),
                 photo("M42", "2026-11-20 05:00:00", "/b/1.fit"),
                 photo("M42", "2026-12-01 05:00:00", "/b/dark.fit", false, "DARK") },
               { target("M31", 3, 5400.0), target("M42", 1, 30.0) });
    QCOMPARE(model.count(), 2);
    QCOMPARE(model.rowOf("M42"), 0);

    const QVariantMap orion = model.get(0);
    QCOMPARE(orion.value("previewPath").toString(), QString("/b/1.fit"));
    QCOMPARE(orion.value("lastNight").toString(), QString("19 Nov 2026"));

    const QVariantMap andromeda = model.get(1);
    QCOMPARE(andromeda.value("targetName").toString(), QString("M31"));
    QCOMPARE(andromeda.value("photoCount").toInt(), 3);
    QCOMPARE(andromeda.value("totalTime").toString(), QString("1 h 30 min"));
    QCOMPARE(andromeda.value("previewPath").toString(), QString("/a/2.fit"));
    QCOMPARE(andromeda.value("lastNight").toString(), QString("2 Sep 2026"));

    model.load({}, {});
    QCOMPARE(model.count(), 0);
}

void TestFrontDoor::galleryHandlesOddPhotos()
{
    PhotoGalleryModel model;
    model.load({ photo("No date", "Unknown", "/a/1.fit"),
                 photo("No date", "", "/a/2.fit"),
                 photo("All rejected", "2026-09-02 03:00:00", "/b/1.fit", true),
                 photo("Not listed", "2026-09-02 03:00:00", "/c/1.fit"),
                 QVariantMap(), QVariant(42) },
               { target("No date", 2, 0.0), target("No photos", 0, 0.0), target("All rejected", 1, 10.0), QVariantMap() });
    QCOMPARE(model.count(), 4);
    QCOMPARE(model.rowOf("All rejected"), 0);
    QVERIFY(model.get(0).value("previewPath").toString().isEmpty());

    const QVariantMap undated = model.get(model.rowOf("No date"));
    QCOMPARE(undated.value("previewPath").toString(), QString("/a/1.fit"));
    QVERIFY(undated.value("lastNight").toString().isEmpty());
    QVERIFY(undated.value("totalTime").toString().isEmpty());
    QVERIFY(model.get(model.rowOf("No photos")).value("previewPath").toString().isEmpty());
    QCOMPARE(model.rowOf("Not listed"), -1);
}

void TestFrontDoor::galleryFollowsItsScanner()
{
    FitsScanner first;
    FitsScanner second;
    PhotoGalleryModel model;
    model.setScanner(&first);
    emit first.partialScanCompleted({}, { target("M31", 1, 10.0) }, {});
    QCOMPARE(model.count(), 1);
    emit first.scanCompleted({}, { target("M31", 1, 10.0), target("M42", 1, 10.0) }, {});
    QCOMPARE(model.count(), 2);

    model.setScanner(&second);
    emit first.scanCompleted({}, {}, {});
    QCOMPARE(model.count(), 2);
    emit second.scanCompleted({}, {}, {});
    QCOMPARE(model.count(), 0);
}

void TestFrontDoor::durationsReadNaturally_data()
{
    QTest::addColumn<double>("seconds");
    QTest::addColumn<QString>("text");
    QTest::newRow("nothing") << 0.0 << "";
    QTest::newRow("negative") << -5.0 << "";
    QTest::newRow("not a number") << std::numeric_limits<double>::quiet_NaN() << "";
    QTest::newRow("one second") << 1.0 << "1 sec";
    QTest::newRow("seconds") << 45.0 << "45 sec";
    QTest::newRow("almost a minute") << 59.7 << "1 min";
    QTest::newRow("minutes") << 754.0 << "13 min";
    QTest::newRow("almost an hour") << 3590.0 << "1 h";
    QTest::newRow("hours") << 9240.0 << "2 h 34 min";
    QTest::newRow("many hours") << 360000.0 << "100 h";
}

void TestFrontDoor::durationsReadNaturally()
{
    QFETCH(double, seconds);
    QFETCH(QString, text);
    QCOMPARE(PhotoGalleryModel::plainDuration(seconds), text);
}

void TestFrontDoor::nightsBelongToTheEvening_data()
{
    QTest::addColumn<QString>("start");
    QTest::addColumn<QString>("night");
    QTest::newRow("evening") << "2026-03-02 02:00:00" << "1 Mar 2026";
    QTest::newRow("after midnight") << "2026-03-02 08:00:00" << "1 Mar 2026";
    QTest::newRow("clocks go forward") << "2026-03-08 02:30:00" << "7 Mar 2026";
    QTest::newRow("clocks go back") << "2026-11-01 05:30:00" << "31 Oct 2026";
    QTest::newRow("new year") << "2027-01-01 06:00:00" << "31 Dec 2026";
    QTest::newRow("unknown") << "Unknown" << "";
    QTest::newRow("empty") << "" << "";
}

void TestFrontDoor::nightsBelongToTheEvening()
{
    QFETCH(QString, start);
    QFETCH(QString, night);
    QCOMPARE(PhotoGalleryModel::plainNight(start), night);
}

QTEST_MAIN(TestFrontDoor)
#include "tst_frontdoor.moc"
