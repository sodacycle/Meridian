#include "movingobjectsmodel.h"
#include "plannerservice.h"
#include "solarsystem.h"
#include "webstore.h"

#include <QNetworkProxy>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>

using SolarSystem::Comet;
using SolarSystem::Spot;

namespace {

struct Known { const char *name; double jd, ra, dec, distance; };

const Known kPlanets[] = {
    { "Mercury", 2460384.5, 7.8397, 3.8132, 1.1565 },
    { "Mercury", 2461398.5, 266.5412, -24.4719, 1.4383 },
    { "Mercury", 2461954.0, 77.6316, 20.4629, 0.9325 },
    { "Mercury", 2464610.5, 178.9046, 1.9075, 0.9192 },
    { "Venus", 2460384.5, 335.8424, -11.3126, 1.5618 },
    { "Venus", 2461398.5, 223.8864, -13.3414, 0.5928 },
    { "Venus", 2461954.0, 62.9205, 16.9368, 0.4052 },
    { "Venus", 2464610.5, 210.4481, -11.8073, 1.6252 },
    { "Mars", 2460384.5, 326.1709, -14.7838, 2.1558 },
    { "Mars", 2461398.5, 161.0254, 11.265, 0.979 },
    { "Mars", 2461954.0, 75.1445, 22.9627, 2.374 },
    { "Mars", 2464610.5, 350.0072, -8.5928, 0.438 },
    { "Jupiter", 2460384.5, 41.3543, 15.0727, 5.5964 },
    { "Jupiter", 2461398.5, 148.9914, 13.5437, 4.7036 },
    { "Jupiter", 2461954.0, 171.7117, 4.9108, 5.6973 },
    { "Jupiter", 2464610.5, 46.6371, 16.1024, 4.1098 },
    { "Saturn", 2460384.5, 343.3605, -8.8475, 10.6815 },
    { "Saturn", 2461398.5, 8.0593, 0.7688, 9.257 },
    { "Saturn", 2461954.0, 37.0117, 12.1581, 9.6977 },
    { "Saturn", 2464610.5, 139.0995, 16.5916, 9.5855 },
    { "Uranus", 2460384.5, 47.3463, 17.3942, 20.1528 },
    { "Uranus", 2461398.5, 60.1249, 20.4545, 18.5649 },
    { "Uranus", 2461954.0, 69.8996, 22.1011, 20.2119 },
    { "Uranus", 2464610.5, 105.8085, 23.0028, 18.7877 },
    { "Neptune", 2460384.5, 357.6707, -2.3352, 30.8953 },
    { "Neptune", 2461398.5, 1.7142, -0.7645, 29.8689 },
    { "Neptune", 2461954.0, 8.3507, 2.0281, 29.8239 },
    { "Neptune", 2464610.5, 21.8173, 7.2919, 28.8429 },
};

const Known kMoon[] = {
    { "Moon", 2460384.5, 54.6666, 23.1258, 0.002507 },
    { "Moon", 2461398.5, 91.0207, 27.3775, 0.002385 },
    { "Moon", 2461954.0, 211.5547, -18.2421, 0.002517 },
    { "Moon", 2464610.5, 293.6518, -18.1618, 0.002697 },
};

const QByteArray kCometLines =
    "0002P         2027 02 10.2272  0.338583  0.847330  187.2887  334.0197   11.3479  20261223  14.7  4.0  2P/Encke\n"
    "0067P         2028 04  9.5799  1.212602  0.649433   22.2432   36.2813    3.8659  20261223  12.3  4.0  67P/Churyumov-Gerasimenko\n"
    "0029P         2034 03 12.9739  5.798158  0.042898   51.1074  312.3985    9.3548  20261223   4.0  4.0  29P/Schwassmann-Wachmann\n"
    "0012P         2024 04 21.2229  0.782056  0.954755  199.0393  255.8698   74.1360  20261223   5.0  6.0  12P/Pons-Brooks\n"
    "0001P         2061 07 29.8012  0.570743  0.968042  112.0977   59.1964  162.2001  20261223   5.5  3.2  1P/Halley\n"
    "    CK17K020  2022 12 17.5047  1.800848  0.998217  236.1390   88.2256   87.6613  20261223   1.5  4.0  C/2017 K2 (PANSTARRS)\n"
    "    CK23A030  2024 09 27.8640  0.391207  1.000187  308.5984   21.6979  139.0954  20261223   6.5  3.2  C/2023 A3 (Tsuchinshan-ATLAS)\n"
    "    CK25A060  2025 11  8.5128  0.529776  0.995593  132.9541  108.1005  143.6634  20261223   8.6  4.0  C/2025 A6 (Lemmon)\n"
    "    CK24E010  2026 01 20.8180  0.565510  1.000346  243.6074  108.0560   75.1698  20261223   7.0  4.0  C/2024 E1 (Wierzchos)\n"
    "0003I         2025 10 29.4825  1.356507  6.139884  128.0055  322.1535  175.1129  20251121   8.0  4.0  3I/ATLAS\n";

const Known kComets[] = {
    { "C/2023 A3", 2461368.5, 269.1831, 12.679, 9.6885 },
    { "C/2023 A3", 2461398.5, 271.9273, 12.2873, 10.0259 },
    { "C/2023 A3", 2461458.5, 276.4137, 14.0021, 10.1224 },
    { "12P", 2461368.5, 249.0678, -30.9283, 10.1606 },
    { "12P", 2461398.5, 252.5766, -31.001, 10.3231 },
    { "12P", 2461458.5, 257.3024, -31.3053, 10.0039 },
    { "2P", 2461368.5, 342.8127, 8.9345, 0.9304 },
    { "2P", 2461398.5, 338.2605, 4.3142, 0.9184 },
    { "2P", 2461458.5, 309.8161, -23.706, 0.9612 },
    { "1P", 2461368.5, 124.9503, 2.5676, 34.5974 },
    { "1P", 2461398.5, 124.3358, 2.5271, 34.2127 },
    { "1P", 2461458.5, 122.6485, 2.9032, 34.1438 },
    { "C/2024 E1", 2461368.5, 136.4458, 41.7591, 4.0384 },
    { "C/2024 E1", 2461398.5, 131.0816, 46.7882, 4.0258 },
    { "C/2024 E1", 2461458.5, 113.7538, 50.8272, 4.7779 },
    { "67P", 2461368.5, 267.142, -26.1116, 5.1495 },
    { "67P", 2461398.5, 275.4254, -26.0365, 5.1273 },
    { "67P", 2461458.5, 292.9688, -24.7661, 4.5211 },
    { "29P", 2461368.5, 189.5269, -11.6468, 6.93 },
    { "29P", 2461398.5, 192.8459, -13.7074, 6.5033 },
    { "29P", 2461458.5, 193.5878, -15.7421, 5.5937 },
    { "C/2017 K2", 2461368.5, 91.2047, 35.8242, 11.5928 },
    { "C/2017 K2", 2461398.5, 88.1272, 36.3105, 11.6726 },
    { "C/2017 K2", 2461458.5, 83.4686, 36.2836, 12.6169 },
    { "3I", 2461368.5, 105.2569, 19.3446, 12.9197 },
    { "3I", 2461398.5, 102.4832, 19.5219, 13.7052 },
    { "3I", 2461458.5, 98.0401, 19.8816, 16.1217 },
    { "C/2025 A6", 2461368.5, 183.1146, -36.7774, 5.8328 },
    { "C/2025 A6", 2461398.5, 183.1575, -39.6743, 5.7465 },
    { "C/2025 A6", 2461458.5, 173.3343, -42.1809, 5.5154 },
};

const QString kOrbits = QStringLiteral("https://www.minorplanetcenter.net/iau/Ephemerides/Comets/Soft00Cmt.txt");

double apart(const Spot &spot, const Known &known)
{
    const double rad = std::acos(-1.0) / 180.0;
    const double d1 = spot.decDeg * rad, d2 = known.dec * rad, ra = (spot.raHours * 15 - known.ra) * rad;
    const double a = std::pow(std::sin((d1 - d2) / 2), 2) + std::cos(d1) * std::cos(d2) * std::pow(std::sin(ra / 2), 2);
    return 2 * std::asin(std::sqrt(a)) / rad;
}

qint64 at(int year, int month, int day, int hour = 12)
{
    return QDateTime(QDate(year, month, day), QTime(hour, 0), QTimeZone::utc()).toMSecsSinceEpoch();
}

bool anywhere(double, double) { return true; }

using Pick = MovingObjectsModel::Pick;

const Pick *named(const QList<Pick> &picks, const QString &name)
{
    for (const Pick &pick : picks)
        if (pick.entry.name == name) return &pick;
    return nullptr;
}

}

class TestMoving : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void planetsAreWhereNasaSays();
    void moonIsWhereNasaSays();
    void moonShowsTheRightPhase();
    void unknownPlanetHasNoPlace();
    void cometsAreWhereNasaSays();
    void allKindsOfOrbitAreCovered();
    void daysAreCountedRight();
    void brokenCometLinesAreLeftOut_data();
    void brokenCometLinesAreLeftOut();
    void oneBrokenLineDoesNotSpoilTheFile();
    void northAndSouthLookOppositeWays();
    void nothingShowsInThePolarDay();
    void polarNightLastsAllDay();
    void onlyTheChosenDirectionsCount();
    void faintCometsAreLeftOut();
    void noLocationGivesNoPicks();
    void keptCometsWorkWithoutInternet();

private:
    QTemporaryDir m_dir;
};

void TestMoving::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_moving");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
}

void TestMoving::init()
{
    QSettings().clear();
    WebStore().clear();
}

void TestMoving::planetsAreWhereNasaSays()
{
    for (const Known &known : kPlanets) {
        const auto spot = SolarSystem::planet(known.name, known.jd);
        QVERIFY(spot);
        const double off = apart(*spot, known);
        QVERIFY2(off < 0.15, qPrintable(QStringLiteral("%1 on %2 is %3 degrees off").arg(known.name).arg(known.jd, 0, 'f', 1).arg(off)));
        QVERIFY(std::abs(spot->earthAu - known.distance) < 0.01 * known.distance);
        QVERIFY(spot->litPercent >= 0 && spot->litPercent <= 100);
    }
}

void TestMoving::moonIsWhereNasaSays()
{
    for (const Known &known : kMoon) {
        const Spot spot = SolarSystem::moon(known.jd);
        const double off = apart(spot, known);
        QVERIFY2(off < 0.5, qPrintable(QStringLiteral("%1 is %2 degrees off").arg(known.jd, 0, 'f', 1).arg(off)));
        QVERIFY(std::abs(spot.earthAu - known.distance) < 0.01 * known.distance);
        QVERIFY(spot.sizeArcmin > 29 && spot.sizeArcmin < 34);
    }
}

void TestMoving::moonShowsTheRightPhase()
{
    QVERIFY(SolarSystem::moon(SolarSystem::julianDay(2026, 12, 24.06)).litPercent > 99);
    QVERIFY(SolarSystem::moon(SolarSystem::julianDay(2026, 8, 12.73)).litPercent < 1);
    const double half = SolarSystem::moon(SolarSystem::julianDay(2026, 12, 17.24)).litPercent;
    QVERIFY2(std::abs(half - 50) < 4, qPrintable(QString::number(half)));
}

void TestMoving::unknownPlanetHasNoPlace()
{
    QCOMPARE(SolarSystem::planets().size(), 7);
    QVERIFY(!SolarSystem::planet("Earth", 2461398.5));
    QVERIFY(!SolarSystem::planet("", 2461398.5));
}

void TestMoving::cometsAreWhereNasaSays()
{
    const QList<Comet> comets = SolarSystem::readComets(kCometLines);
    for (const Known &known : kComets) {
        const QString name = QString::fromLatin1(known.name);
        const auto comet = std::find_if(comets.cbegin(), comets.cend(), [&](const Comet &one) { return one.name.startsWith(name + ' ') || one.name.startsWith(name + '/'); });
        QVERIFY2(comet != comets.cend(), known.name);
        const Spot spot = SolarSystem::comet(*comet, known.jd);
        const double off = apart(spot, known);
        QVERIFY2(off < 0.15, qPrintable(QStringLiteral("%1 on %2 is %3 degrees off").arg(name).arg(known.jd, 0, 'f', 1).arg(off)));
        QVERIFY2(std::abs(spot.earthAu - known.distance) < 0.01 * known.distance, known.name);
    }
}

void TestMoving::allKindsOfOrbitAreCovered()
{
    int closed = 0, nearlyOpen = 0, open = 0;
    for (const Comet &one : SolarSystem::readComets(kCometLines)) {
        if (one.e < 0.97) ++closed;
        else if (one.e < 1) ++nearlyOpen;
        else ++open;
    }
    QCOMPARE(closed, 5);
    QCOMPARE(nearlyOpen, 2);
    QCOMPARE(open, 3);

    Comet exact = SolarSystem::readComets(kCometLines).at(6);
    const Spot before = SolarSystem::comet(exact, 2461398.5);
    exact.e = 1.0;
    const Spot after = SolarSystem::comet(exact, 2461398.5);
    QVERIFY(std::isfinite(after.raHours) && std::isfinite(after.decDeg) && std::isfinite(after.mag));
    QVERIFY(std::abs(after.decDeg - before.decDeg) < 1.0);
}

void TestMoving::daysAreCountedRight()
{
    QCOMPARE(SolarSystem::julianDay(2000, 1, 1.5), 2451545.0);
    QCOMPARE(SolarSystem::julianDay(2026, 12, 24.0), 2461398.5);
    QCOMPARE(SolarSystem::julianDay(2024, 2, 29.0), 2460369.5);
}

void TestMoving::brokenCometLinesAreLeftOut_data()
{
    QTest::addColumn<QString>("line");
    const QString good = QString::fromLatin1(kCometLines.left(kCometLines.indexOf('\n')));
    const auto with = [&good](int from, const QString &text) { return QString(good).replace(from, text.size(), text); };
    QTest::newRow("empty") << QString();
    QTest::newRow("cut short") << good.left(90);
    QTest::newRow("no name") << good.left(102) + QString(56, ' ');
    QTest::newRow("web page") << QStringLiteral("<html><head><title>Sorry, this page is not available at the moment</title></head><body>Please try again later on, thank you very much.</body></html>");
    QTest::newRow("no year") << with(14, "****");
    QTest::newRow("month 13") << with(19, "13");
    QTest::newRow("month 0") << with(19, "00");
    QTest::newRow("no distance") << with(30, "         ");
    QTest::newRow("distance zero") << with(30, " 0.000000");
    QTest::newRow("distance below zero") << with(30, "-1.000000");
    QTest::newRow("shape below zero") << with(41, "-0.50000");
    QTest::newRow("shape not a number") << with(41, "     nan");
    QTest::newRow("distance not a number") << with(30, "      nan");
    QTest::newRow("angle not a number") << with(51, "     nan");
    QTest::newRow("angle endless") << with(61, "     inf");
    QTest::newRow("angle in words") << with(51, "unknown ");
}

void TestMoving::brokenCometLinesAreLeftOut()
{
    QFETCH(QString, line);
    QVERIFY(!SolarSystem::readComet(line));
}

void TestMoving::oneBrokenLineDoesNotSpoilTheFile()
{
    QCOMPARE(SolarSystem::readComets(kCometLines).size(), 10);
    QCOMPARE(SolarSystem::readComets("rubbish\n\n" + kCometLines + "    CK23A030  2024 09 27.8").size(), 10);
    QByteArray windows = kCometLines;
    windows.replace("\n", "\r\n");
    QCOMPARE(SolarSystem::readComets(windows).size(), 10);
    QCOMPARE(SolarSystem::readComets(windows).first().name, QString("2P/Encke"));
    QVERIFY(SolarSystem::readComets({}).isEmpty());
}

void TestMoving::northAndSouthLookOppositeWays()
{
    bool dark = false;
    const auto north = MovingObjectsModel::choose({}, 52, 5, at(2026, 12, 23), 0, 12, anywhere, &dark);
    QVERIFY(dark);
    const auto south = MovingObjectsModel::choose({}, -34, 18.5, at(2026, 12, 23), 0, 12, anywhere, &dark);
    QVERIFY(dark);
    const Pick *jupiterNorth = named(north, "Jupiter"), *jupiterSouth = named(south, "Jupiter");
    QVERIFY(jupiterNorth && jupiterSouth);
    QVERIFY(std::abs(jupiterNorth->entry.peakAlt - 51.5) < 1);
    QVERIFY(std::abs(jupiterNorth->azimuth - 180) < 5);
    QVERIFY(std::abs(jupiterSouth->entry.peakAlt - 42.5) < 1);
    QVERIFY(jupiterSouth->azimuth < 5 || jupiterSouth->azimuth > 355);
    const Pick *moon = named(north, "Moon");
    QVERIFY(moon);
    QVERIFY(moon->litPercent > 99);
    QCOMPARE(north.first().entry.name, QString("Moon"));
}

void TestMoving::nothingShowsInThePolarDay()
{
    const auto comets = SolarSystem::readComets(kCometLines);
    bool dark = true;
    QVERIFY(MovingObjectsModel::choose(comets, 78.2, 15.6, at(2026, 6, 21), 0, 30, anywhere, &dark).isEmpty());
    QVERIFY(!dark);
    dark = true;
    QVERIFY(MovingObjectsModel::choose(comets, -78, 166, at(2026, 12, 23), 0, 30, anywhere, &dark).isEmpty());
    QVERIFY(!dark);
}

void TestMoving::polarNightLastsAllDay()
{
    bool dark = false;
    const auto picks = MovingObjectsModel::choose({}, 78.2, 15.6, at(2026, 12, 23), 1, 12, anywhere, &dark);
    QVERIFY(dark);
    const Pick *moon = named(picks, "Moon");
    QVERIFY(moon);
    QVERIFY(moon->entry.windowH > 12);
    for (const Pick &pick : picks) QVERIFY(pick.entry.peakAlt >= 10 && pick.entry.peakAlt <= 90);
}

void TestMoving::onlyTheChosenDirectionsCount()
{
    const auto east = [](double, double azimuth) { return azimuth > 45 && azimuth < 135; };
    const auto picks = MovingObjectsModel::choose({}, 52, 5, at(2026, 12, 23), 0, 12, east);
    QVERIFY(!picks.isEmpty());
    for (const Pick &pick : picks) QVERIFY(east(0, pick.azimuth));
    QVERIFY(!named(picks, "Saturn"));
    QVERIFY(MovingObjectsModel::choose({}, 52, 5, at(2026, 12, 23), 0, 12, [](double, double) { return false; }).isEmpty());
}

void TestMoving::faintCometsAreLeftOut()
{
    const auto comets = SolarSystem::readComets(kCometLines);
    const auto count = [&](double faintest) {
        const auto picks = MovingObjectsModel::choose(comets, 30, 0, at(2026, 12, 23), 0, faintest, anywhere);
        return std::count_if(picks.cbegin(), picks.cend(), [](const Pick &pick) { return pick.entry.type == QLatin1String("Comet"); });
    };
    QCOMPARE(count(-5), 0);
    QVERIFY(count(40) > 5);
    QVERIFY(count(15) < count(40));
}

void TestMoving::noLocationGivesNoPicks()
{
    MovingObjectsModel model;
    QSignalSpy changed(&model, &MovingObjectsModel::picksChanged);
    model.setActive(true);
    QVERIFY(changed.wait());
    QCOMPARE(model.count(), 0);
    QCOMPARE(model.entryAt(0).name, QString());
    QTRY_VERIFY(model.noComets());
}

void TestMoving::keptCometsWorkWithoutInternet()
{
    WebStore store;
    WebStore::keep(kOrbits, kCometLines);
    MovingObjectsModel model;
    model.setLatitude(30);
    model.setLongitude(0);
    model.setNightOffset(1);
    model.setFaintest(40);
    model.setActive(true);
    QTRY_VERIFY(model.count() > 8);
    QVERIFY(!model.noComets());
}

QTEST_MAIN(TestMoving)
#include "tst_moving.moc"
