#include "lightpollutionservice.h"
#include "objectpictures.h"
#include "weatherservice.h"
#include "webstore.h"
#include "wikiservice.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

namespace {

const QString kWiki = QStringLiteral("https://en.wikipedia.org/w/api.php?action=query&titles=NGC 7000&prop=extracts&exintro=1&explaintext=1&redirects=1&format=json");
const QString kPlace = QStringLiteral("https://api.open-meteo.com/v1/forecast?latitude=52.00&longitude=5.00");

QByteArray article(const QString &text)
{
    const QJsonObject page { { "title", "NGC 7000" }, { "extract", text } };
    return QJsonDocument(QJsonObject { { "query", QJsonObject { { "pages", QJsonObject { { "1", page } } } } } }).toJson();
}

QByteArray weather(const QDate &day, double cloud)
{
    QJsonArray times, clouds, temperatures;
    for (int hour = 0; hour < 48; ++hour) {
        times << day.addDays(hour / 24).toString(Qt::ISODate) + QStringLiteral("T%1:00").arg(hour % 24, 2, 10, QLatin1Char('0'));
        clouds << cloud;
        temperatures << 4.0;
    }
    return QJsonDocument(QJsonObject { { "hourly", QJsonObject { { "time", times }, { "cloud_cover", clouds }, { "temperature_2m", temperatures } } } }).toJson();
}

QString weatherKey(const QDate &from, const QDate &to)
{
    return QStringLiteral("https://archive-api.open-meteo.com/v1/archive?latitude=52.00&longitude=5.00"
                          "&hourly=weather_code,cloud_cover,relative_humidity_2m,temperature_2m,wind_speed_10m,wind_direction_10m"
                          "&daily=weather_code,sunrise,sunset&timezone=auto&start_date=%1&end_date=%2")
        .arg(from.toString(Qt::ISODate), to.addDays(1).toString(Qt::ISODate));
}

QString cache() { return QStandardPaths::writableLocation(QStandardPaths::CacheLocation); }

QStringList kept()
{
    QStringList files;
    QDirIterator it(cache(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) files << it.next();
    return files;
}

void makeOld(qint64 seconds)
{
    for (const QString &path : kept()) {
        QFile file(path);
        if (!file.open(QIODevice::ReadWrite)) qFatal("cannot open the kept file");
        file.setFileTime(QDateTime::currentDateTime().addSecs(-seconds), QFileDevice::FileModificationTime);
    }
}

void put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) qFatal("cannot write");
}

}

class TestWebStore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void answersComeBackUntilTheyAreOld();
    void sizeIsMeasured();
    void clearingLeavesEverythingElse();
    void offMeansNothingIsKept();
    void leftoversGoWhenItOpensSwitchedOff();
    void withoutAStoreNothingIsKept();
    void fileNamesSayNothing();
    void veryOldFilesAreRemoved();
    void descriptionsWorkOffline();
    void brokenDescriptionIsAskedAgain();
    void skyDarknessIsChosenForEachPlace();
    void skyDarknessIsEstimatedFromLights_data();
    void skyDarknessIsEstimatedFromLights();
    void skyEstimateCrossesTheDateLine();
    void brokenSkyDarknessIsLeftOut();
    void weatherWorksOffline_data();
    void weatherWorksOffline();
    void brokenWeatherIsNotUsed();
    void clearingForgetsPictures();
    void pictureChoiceIsRemembered();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<WebStore> m_store;
};

void TestWebStore::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_webstore");
    QVERIFY(cache().contains("tst_webstore"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
}

void TestWebStore::init()
{
    QSettings().clear();
    QDir(cache()).removeRecursively();
    m_store = std::make_unique<WebStore>();
}

void TestWebStore::cleanup()
{
    m_store.reset();
    QDir(cache()).removeRecursively();
}

void TestWebStore::answersComeBackUntilTheyAreOld()
{
    QVERIFY(!WebStore::find("one", 60));
    QVERIFY(!WebStore::findAny("one"));
    WebStore::keep("one", "first");
    WebStore::keep("two", "other");
    QCOMPARE(WebStore::find("one", 60).value_or(""), QByteArray("first"));
    WebStore::keep("one", "second");
    QCOMPARE(WebStore::find("one", 60).value_or(""), QByteArray("second"));
    WebStore::keep("one", "");
    QCOMPARE(WebStore::find("one", 60).value_or(""), QByteArray("second"));
    makeOld(3600);
    QVERIFY(!WebStore::find("one", 60));
    QCOMPARE(WebStore::findAny("one").value_or(""), QByteArray("second"));
    makeOld(-3600);
    QVERIFY(!WebStore::find("one", 60));
}

void TestWebStore::sizeIsMeasured()
{
    QCOMPARE(m_store->bytes(), 0.0);
    QSignalSpy changed(m_store.get(), &WebStore::bytesChanged);
    WebStore::keep("one", QByteArray(1000, 'x'));
    put(WebStore::picturesFolder() + "/web-1.jpg", QByteArray(500, 'x'));
    m_store->measure();
    QCOMPARE(m_store->bytes(), 1500.0);
    QCOMPARE(changed.count(), 1);
}

void TestWebStore::clearingLeavesEverythingElse()
{
    const QString other = cache() + "/other.txt";
    put(other, "stay");
    WebStore::keep("one", "first");
    put(WebStore::picturesFolder() + "/web-1.jpg", "picture");
    m_store->measure();
    QSignalSpy cleared(m_store.get(), &WebStore::cleared);
    m_store->clear();
    QCOMPARE(cleared.count(), 1);
    QCOMPARE(m_store->bytes(), 0.0);
    QCOMPARE(kept(), QStringList { other });
    QVERIFY(m_store->enabled());
    WebStore::keep("one", "again");
    QVERIFY(WebStore::findAny("one"));
}

void TestWebStore::offMeansNothingIsKept()
{
    WebStore::keep("one", "first");
    put(WebStore::picturesFolder() + "/list.json", "{}");
    m_store->setEnabled(false);
    QVERIFY(!WebStore::keeps());
    QVERIFY(kept().isEmpty());
    WebStore::keep("one", "again");
    QVERIFY(kept().isEmpty());
    put(cache() + "/web/leftover", "x");
    QVERIFY(!WebStore::findAny("one"));

    m_store.reset();
    m_store = std::make_unique<WebStore>();
    QVERIFY(!m_store->enabled());
    m_store->setEnabled(true);
    WebStore::keep("one", "back");
    QCOMPARE(WebStore::findAny("one").value_or(""), QByteArray("back"));
}

void TestWebStore::leftoversGoWhenItOpensSwitchedOff()
{
    m_store->setEnabled(false);
    m_store.reset();
    put(WebStore::picturesFolder() + "/mine-1.jpg", "late");
    m_store = std::make_unique<WebStore>();
    QVERIFY(kept().isEmpty());
}

void TestWebStore::withoutAStoreNothingIsKept()
{
    m_store.reset();
    WebStore::keep("one", "first");
    QVERIFY(!WebStore::keeps());
    QVERIFY(kept().isEmpty());
}

void TestWebStore::fileNamesSayNothing()
{
    WebStore::keep(kPlace, "x");
    WebStore::keep(kWiki, "x");
    QCOMPARE(kept().size(), 2);
    static const QRegularExpression plain("^[0-9a-f]{40}$");
    for (const QString &path : kept()) QVERIFY2(QFileInfo(path).fileName().contains(plain), qPrintable(path));
}

void TestWebStore::veryOldFilesAreRemoved()
{
    WebStore::keep("one", "first");
    put(WebStore::picturesFolder() + "/list.json", "{}");
    makeOld(401LL * 24 * 3600);
    WebStore::keep("two", "second");
    m_store.reset();
    m_store = std::make_unique<WebStore>();
    QVERIFY(!WebStore::findAny("one"));
    QVERIFY(WebStore::findAny("two"));
    QCOMPARE(kept().size(), 2);
}

void TestWebStore::descriptionsWorkOffline()
{
    WikiService wiki;
    QSignalSpy ready(&wiki, &WikiService::infoboxReady), failed(&wiki, &WikiService::lookupFailed);
    wiki.lookup("NGC7000");
    QVERIFY(failed.wait());

    WebStore::keep(kWiki, article("A nebula in Cygnus."));
    wiki.lookup("NGC7000");
    QVERIFY(ready.wait());
    QCOMPARE(ready.last().at(0).toMap().value("extract").toString(), QString("A nebula in Cygnus."));

    makeOld(90LL * 24 * 3600);
    wiki.lookup("NGC7000");
    QVERIFY(ready.wait());
    QCOMPARE(ready.count(), 2);
    QCOMPARE(failed.count(), 1);

    m_store->setEnabled(false);
    wiki.lookup("NGC7000");
    QVERIFY(failed.wait());
    QCOMPARE(ready.count(), 2);
}

void TestWebStore::brokenDescriptionIsAskedAgain()
{
    WikiService wiki;
    QSignalSpy ready(&wiki, &WikiService::infoboxReady), failed(&wiki, &WikiService::lookupFailed);
    for (const QByteArray &broken : { QByteArray("<html>Log in to this network</html>"), QByteArray("{\"query\":{}}"), article("Cut off").left(40) }) {
        WebStore::keep(kWiki, broken);
        wiki.lookup("NGC7000");
        QVERIFY(failed.wait());
        QVERIFY(failed.last().at(1).toString() != QLatin1String("Invalid JSON"));
        QCOMPARE(ready.count(), 0);
    }
}

void TestWebStore::skyDarknessIsChosenForEachPlace()
{
    LightPollutionService sky;
    QSignalSpy changed(&sky, &LightPollutionService::dataChanged);
    sky.choose(5);
    QVERIFY(!sky.available());
    sky.setPlace(52.123456, 5.123456);
    QVERIFY(sky.available() && sky.estimated());
    QVERIFY(!sky.bortleLabel().isEmpty());
    sky.choose(8);
    QCOMPARE(sky.bortleLabel(), QString("City"));
    QVERIFY(!sky.estimated());
    sky.setPlace(-34, 18.5);
    QVERIFY(sky.estimated());
    sky.choose(2);
    sky.choose(10);
    sky.choose(-1);
    QCOMPARE(sky.bortleClass(), 2);
    QCOMPARE(changed.count(), 4);

    LightPollutionService later;
    QCOMPARE(later.bortleClass(), 0);
    later.setPlace(52.13, 5.13);
    QCOMPARE(later.bortleClass(), 8);
    later.setPlace(52.3, 5.12);
    QVERIFY(later.estimated());
    later.setPlace(-34, 18.5);
    QCOMPARE(later.bortleClass(), 2);
    later.choose(3);
    later.setPlace(52.13, 5.13);
    later.choose(0);
    QVERIFY(later.available() && later.estimated());

    LightPollutionService again;
    again.setPlace(52.123456, 5.123456);
    QVERIFY(again.estimated());
    again.setPlace(-34, 18.5);
    QCOMPARE(again.bortleClass(), 3);
    for (const QString &name : QSettings().allKeys())
        QVERIFY2(!QSettings().value(name).toString().contains("123456"), qPrintable(name));
}

void TestWebStore::skyDarknessIsEstimatedFromLights_data()
{
    QTest::addColumn<double>("latitude");
    QTest::addColumn<double>("longitude");
    QTest::addColumn<int>("lowest");
    QTest::addColumn<int>("highest");
    QTest::newRow("New York")        <<  40.758 <<  -73.985 << 9 << 9;
    QTest::newRow("Tokyo")           <<  35.68  <<  139.76  << 9 << 9;
    QTest::newRow("Sydney")          << -33.87  <<  151.21  << 8 << 9;
    QTest::newRow("Cape Town")       << -33.92  <<   18.42  << 8 << 9;
    QTest::newRow("Oxford")          <<  51.752 <<   -1.258 << 6 << 8;
    QTest::newRow("Palomar")         <<  33.356 << -116.865 << 4 << 6;
    QTest::newRow("Exmoor")          <<  51.15  <<   -3.7   << 3 << 5;
    QTest::newRow("Cherry Springs")  <<  41.66  <<  -77.82  << 2 << 3;
    QTest::newRow("Death Valley")    <<  36.46  << -116.87  << 1 << 3;
    QTest::newRow("Australia")       << -25.0   <<  130.0   << 1 << 1;
    QTest::newRow("Pacific")         << -20.0   << -130.0   << 1 << 1;
    QTest::newRow("South Pole")      << -90.0   <<    0.0   << 1 << 1;
    QTest::newRow("North Pole")      <<  90.0   <<    0.0   << 1 << 1;
}

void TestWebStore::skyDarknessIsEstimatedFromLights()
{
    QFETCH(double, latitude);
    QFETCH(double, longitude);
    QFETCH(int, lowest);
    QFETCH(int, highest);
    LightPollutionService sky;
    sky.setPlace(latitude, longitude);
    QVERIFY(sky.available() && sky.estimated());
    QVERIFY2(sky.bortleClass() >= lowest && sky.bortleClass() <= highest, qPrintable(QString::number(sky.bortleClass())));
}

void TestWebStore::skyEstimateCrossesTheDateLine()
{
    const double fiji = LightPollutionService::skyBrightness(-16.8, 179.99), across = LightPollutionService::skyBrightness(-16.8, -179.99);
    QVERIFY(fiji < 22.0);
    QVERIFY(qAbs(fiji - across) < 0.1);
}

void TestWebStore::brokenSkyDarknessIsLeftOut()
{
    QSettings settings;
    settings.beginWriteArray("skyDarkness", 2);
    settings.setArrayIndex(0);
    settings.setValue("latitude", 52.0);
    settings.setValue("longitude", 179.99);
    settings.setValue("bortle", 12);
    settings.setArrayIndex(1);
    settings.setValue("latitude", 52.0);
    settings.setValue("longitude", 179.99);
    settings.setValue("bortle", 4);
    settings.endArray();
    settings.sync();
    LightPollutionService sky;
    sky.setPlace(52.0, -179.99);
    QCOMPARE(sky.bortleClass(), 4);
}

void TestWebStore::weatherWorksOffline_data()
{
    QTest::addColumn<int>("daysAgo");
    QTest::addColumn<int>("savedDaysAgo");
    QTest::newRow("long past") << 200 << 100;
    QTest::newRow("saved before the numbers were final") << 20 << 18;
    QTest::newRow("last week") << 8 << 6;
}

void TestWebStore::weatherWorksOffline()
{
    QFETCH(int, daysAgo);
    QFETCH(int, savedDaysAgo);
    const QDate day = QDate::currentDate().addDays(-daysAgo);
    WebStore::keep(weatherKey(day, day), weather(day, 37));
    QCOMPARE(kept().size(), 1);
    makeOld(savedDaysAgo * 24LL * 3600);
    WeatherService service;
    service.setLocation(52, 5);
    service.fetchWeatherForDateRange(day.toString(Qt::ISODate), day.toString(Qt::ISODate));
    QTRY_VERIFY(service.weatherForDate(day.toString(Qt::ISODate)).valid);
    QCOMPARE(service.weatherForDate(day.toString(Qt::ISODate)).avgCloud, 37.0);
}

void TestWebStore::brokenWeatherIsNotUsed()
{
    const QDate day = QDate::currentDate().addDays(-200);
    const QString date = day.toString(Qt::ISODate);
    WeatherService service;
    service.setLocation(52, 5);
    QSignalSpy updated(&service, &WeatherService::weatherUpdated);
    for (const QByteArray &broken : { QByteArray("{\"error\":true}"), QByteArray("{\"hourly\":{}}"), weather(day, 37).left(300) }) {
        WebStore::keep(weatherKey(day, day), broken);
        service.fetchWeatherForDateRange(date, date);
        QVERIFY(updated.wait());
        QVERIFY(!service.weatherForDate(date).valid);
    }
}

void TestWebStore::clearingForgetsPictures()
{
    const QByteArray list = "{\"M 31\":{\"file\":\"web-1.jpg\",\"credit\":\"Someone, CC BY 4.0\",\"page\":\"\",\"asked\":" + QByteArray::number(QDateTime::currentSecsSinceEpoch()) + "}}";
    put(WebStore::picturesFolder() + "/web-1.jpg", "picture");
    put(WebStore::picturesFolder() + "/list.json", list);
    ObjectPictures pictures(nullptr);
    connect(m_store.get(), &WebStore::cleared, &pictures, &ObjectPictures::forget);
    pictures.setChoice("web");
    pictures.want({ "M 31" });
    QCOMPARE(pictures.pictures().value("M 31").toMap().value("credit").toString(), QString("Someone, CC BY 4.0"));
    pictures.setChoice("none");
    QVERIFY(pictures.pictures().isEmpty());
    pictures.setChoice("web");
    QCOMPARE(pictures.pictures().size(), 1);
    m_store->setEnabled(false);
    QVERIFY(pictures.pictures().isEmpty());
    QVERIFY(kept().isEmpty());
}

void TestWebStore::pictureChoiceIsRemembered()
{
    QCOMPARE(ObjectPictures(nullptr).choice(), QString("mine"));
    ObjectPictures(nullptr).setChoice("none");
    QCOMPARE(ObjectPictures(nullptr).choice(), QString("none"));
    ObjectPictures(nullptr).setChoice("something");
    QCOMPARE(ObjectPictures(nullptr).choice(), QString("none"));
}

QTEST_MAIN(TestWebStore)
#include "tst_webstore.moc"
