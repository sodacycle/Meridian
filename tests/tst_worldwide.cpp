#include "catalogservice.h"
#include "fabricated.h"
#include "fitsscanner.h"
#include "photointake.h"
#include "plannerservice.h"
#include "tonightpicksmodel.h"
#include "worldclock.h"

#include <QDateTime>
#include <QLocale>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QtTest>
#include <cmath>
#include <algorithm>

namespace {
constexpr double pi = 3.14159265358979323846;
constexpr qint64 dayMs = 86400000;
double radians(double v) { return v * pi / 180.0; }
double wrap(double v) { return std::fmod(std::fmod(v, 360.0) + 360.0, 360.0); }

double independentSunAltitude(qint64 ms, double lat, double lon)
{
    const double jd = ms / 86400000.0 + 2440587.5;
    const double t = (jd - 2451545.0) / 36525.0;
    const double geomLong = wrap(280.46646 + t * (36000.76983 + 0.0003032 * t));
    const double geomAnom = 357.52911 + t * (35999.05029 - 0.0001537 * t);
    const double ecc = 0.016708634 - t * (0.000042037 + 0.0000001267 * t);
    const double center = std::sin(radians(geomAnom)) * (1.914602 - t * (0.004817 + 0.000014 * t))
        + std::sin(radians(2 * geomAnom)) * (0.019993 - 0.000101 * t)
        + std::sin(radians(3 * geomAnom)) * 0.000289;
    const double omega = 125.04 - 1934.136 * t;
    const double apparent = geomLong + center - 0.00569 - 0.00478 * std::sin(radians(omega));
    const double meanObliq = 23.0 + (26.0 + (21.448 - t * (46.815 + t * (0.00059 - t * 0.001813))) / 60.0) / 60.0;
    const double obliq = meanObliq + 0.00256 * std::cos(radians(omega));
    const double dec = std::asin(std::sin(radians(obliq)) * std::sin(radians(apparent)));
    const double y = std::tan(radians(obliq) / 2.0) * std::tan(radians(obliq) / 2.0);
    const double eot = 4.0 * 180.0 / pi * (y * std::sin(2 * radians(geomLong))
        - 2 * ecc * std::sin(radians(geomAnom)) + 4 * ecc * y * std::sin(radians(geomAnom)) * std::cos(2 * radians(geomLong))
        - 0.5 * y * y * std::sin(4 * radians(geomLong)) - 1.25 * ecc * ecc * std::sin(2 * radians(geomAnom)));
    const QDateTime utc = QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc());
    const double minutes = utc.time().hour() * 60.0 + utc.time().minute() + utc.time().second() / 60.0 + utc.time().msec() / 60000.0;
    const double trueSolar = std::fmod(minutes + eot + 4 * lon + 1440, 1440);
    const double ha = radians(trueSolar / 4.0 - 180.0);
    const double sinAlt = std::sin(radians(lat)) * std::sin(dec) + std::cos(radians(lat)) * std::cos(dec) * std::cos(ha);
    return std::asin(std::clamp(sinAlt, -1.0, 1.0)) / radians(1.0);
}

QByteArray checksum(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex();
}

QMap<QString, QByteArray> fileSet(const QString &root)
{
    QMap<QString, QByteArray> out;
    QDirIterator it(root, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    const QDir base(root);
    while (it.hasNext()) { const QString p = it.next(); out.insert(base.relativeFilePath(p), checksum(p)); }
    return out;
}

QDateTime utc(int y, int m, int d, int h = 12) { return QDateTime(QDate(y, m, d), QTime(h, 0), QTimeZone::utc()); }
}

class TestWorldwide : public QObject
{
    Q_OBJECT
private slots:
    void nightBoundariesAgainstNoaa();
    void objectWindowsAtWorldPlaces();
    void directionFilterAcrossHemisphere();
    void zonesAndExtremeTimes();
    void fabricatedIntakeScanAndLocales();
    void tonightPicksAtPolarPlaces();
private:
    CatalogService catalog;
};

void TestWorldwide::nightBoundariesAgainstNoaa()
{
    QRandomGenerator rng(0x51a7);
    const qint64 base = utc(2025, 1, 1).toMSecsSinceEpoch();
    QString boundaryProblem;
    for (int i = 0; i < 2000; ++i) {
        const double lat = -89.8 + rng.generateDouble() * 179.6;
        const double lon = -180 + rng.generateDouble() * 360;
        const qint64 now = base + qint64(rng.bounded(6 * 365)) * dayMs + qint64(rng.bounded(86400)) * 1000;
        const int offset = int(rng.bounded(31));
        const NightTimes n = PlannerService::nightTimes(lat, lon, now, offset);
        if (n.dark) {
            const double limit = n.twilight ? -0.833 : -6.0;
            const double duskAlt = independentSunAltitude(qint64(n.duskMs), lat, lon);
            const double dawnAlt = independentSunAltitude(qint64(n.dawnMs), lat, lon);
            const bool duskEdge = std::abs((n.duskMs - n.midnightMs) + 12 * 3600000.0) < 1.0;
            const bool dawnEdge = std::abs((n.dawnMs - n.midnightMs) - 12 * 3600000.0) < 1.0;
            bool continuousBelow = true;
            for (qint64 t = qint64(n.duskMs); t <= qint64(n.dawnMs); t += 5 * 60000)
                continuousBelow = continuousBelow && independentSunAltitude(t, lat, lon) < limit + 0.05;
            if (boundaryProblem.isEmpty() && ((!duskEdge && std::abs(duskAlt - limit) >= 0.3)
                || (!dawnEdge && std::abs(dawnAlt - limit) >= 0.3) || ((duskEdge || dawnEdge) && !continuousBelow)))
                boundaryProblem = QString("lat=%1 lon=%2 utc=%3 expected=%4 got=%5/%6")
                    .arg(lat).arg(lon).arg(now).arg(limit).arg(duskAlt).arg(dawnAlt)
                    + QString(" edges=%1/%2 below=%3 midnight=%4").arg(duskEdge).arg(dawnEdge).arg(continuousBelow).arg(n.midnightMs);
        }
        if (offset == 0) QVERIFY(n.dawnMs > now || !n.dark);
        const NightTimes next = PlannerService::nightTimes(lat, lon, now, offset + 1);
        QVERIFY2(std::abs((next.midnightMs - n.midnightMs) - dayMs) < 1.0,
                 qPrintable(QString("offset gap lat=%1 lon=%2 offset=%3 now=%4 dusk=%5 next=%6 dark=%7/%8")
                            .arg(lat).arg(lon).arg(offset).arg(now).arg(n.duskMs).arg(next.duskMs).arg(n.dark).arg(next.dark)));
    }
    const qint64 now = utc(2026, 6, 1).toMSecsSinceEpoch();
    const NightTimes east = PlannerService::nightTimes(30, 179.9, now, 0);
    const NightTimes west = PlannerService::nightTimes(30, -179.9, now, 0);
    if (east.dark && west.dark) QVERIFY(std::abs(east.duskMs - west.duskMs) < 5 * 60000);
    if (!boundaryProblem.isEmpty()) {
        qInfo().noquote() << boundaryProblem;
        QVERIFY2(boundaryProblem.isEmpty(), qPrintable(boundaryProblem));
    }
    for (int i = 0; i < 5000; ++i) {
        const double lat = -90 + rng.generateDouble() * 180;
        const double lon = -180 + rng.generateDouble() * 360;
        const qint64 ms = base + qint64(rng.bounded(6 * 365)) * dayMs + qint64(rng.bounded(86400)) * 1000;
        const double a = PlannerService::sunAltitude(ms, lat, lon);
        const double b = independentSunAltitude(ms, lat, lon);
        QVERIFY2(std::abs(a - b) <= 0.05, qPrintable(QString("sun altitude lat=%1 lon=%2 ms=%3 planner=%4 NOAA=%5")
            .arg(lat).arg(lon).arg(ms).arg(a,0,'f',5).arg(b,0,'f',5)));
    }
}

void TestWorldwide::objectWindowsAtWorldPlaces()
{
    QVERIFY(catalog.ready());
    struct Place { double lat; double lon; int month; };
    QList<Place> places = {{90,0,6},{-90,0,12},{0,0.01,1},{-0.18,-78.47,6},{1.35,103.8,12},
        {-1.29,36.82,3},{-33.87,151.21,6},{-54.8,-68.3,12},{64.15,-21.94,6},{64.15,-21.94,12},
        {69.65,18.96,6},{69.65,18.96,12},{-77.85,166.67,6},{-77.85,166.67,12},{-13.83,-171.75,1},
        {1.87,-157.4,6},{-18.14,178.44,12},{61.22,-149.9,3},{27.72,85.32,9},{51.5,-0.12,1},
        {0,0,6},{0,0,12},{-0.18,-78.47,12},{1.35,103.8,6},{-1.29,36.82,9},{-33.87,151.21,12},
        {-54.8,-68.3,6},{-77.85,166.67,3},{-13.83,-171.75,7},{1.87,-157.4,12},{-18.14,178.44,6},
        {61.22,-149.9,12},{27.72,85.32,3},{51.5,-0.12,7},{69.65,18.96,3}};
    QRandomGenerator rng(0x239a);
    for (int i = 0; i < 60; ++i) places.append({-89.5 + 179 * rng.generateDouble(), -180 + 360 * rng.generateDouble(), 1 + int(rng.bounded(12))});
    PlannerService planner(&catalog);
    QString problem;
    for (int i = 0; i < places.size(); ++i) {
        const Place p = places.at(i);
        const int year = 2025 + int(rng.bounded(6));
        const qint64 now = utc(year, p.month, 15).toMSecsSinceEpoch();
        planner.computeAt(p.lat, p.lon, 0, now);
        const NightTimes night = planner.night();
        if (!night.dark) { QCOMPARE(planner.objects()->entryCount(), 0); continue; }
        QHash<QString, PlannerEntry> listed;
        for (int j = 0; j < planner.objects()->entryCount(); ++j) listed.insert(planner.objects()->entryAt(j).name, planner.objects()->entryAt(j));
        const int count = int(std::ceil((night.dawnMs - night.duskMs) / 120000.0));
        QVector<QPair<double, double>> sidereal; sidereal.reserve(count + 1);
        for (int k = 0; k <= count; ++k) {
            const qint64 t = qint64(night.duskMs) + qint64(k) * 120000;
            const double lst = radians(planner.lst(planner.toJD(std::min<double>(t, night.dawnMs)), p.lon));
            sidereal.append(qMakePair(std::sin(lst), std::cos(lst)));
        }
        for (const CatalogEntry &ce : catalog.entries()) {
            const double sl = std::sin(radians(p.lat)), cl = std::cos(radians(p.lat));
            const double sd = std::sin(radians(ce.decDeg)), cd = std::cos(radians(ce.decDeg));
            const double base = sl * sd, swing = cl * cd;
            const double ra = radians(ce.raHours * 15.0), sinRa = std::sin(ra), cosRa = std::cos(ra);
            QVector<double> altitudes; altitudes.reserve(count + 1);
            double peak = -90, peakMs = night.duskMs;
            int longest = 0, run = 0; bool allNight = true, above15_3 = false; int highRun = 0, highLongest = 0;
            for (int k = 0; k <= count; ++k) {
                const qint64 t = std::min<double>(night.duskMs + qint64(k) * 120000, night.dawnMs);
                const double alt = std::asin(std::clamp(base + swing * (sidereal.at(k).second * cosRa + sidereal.at(k).first * sinRa), -1.0, 1.0)) / radians(1.0);
                altitudes.append(alt);
                if (alt > peak) { peak = alt; peakMs = t; }
                if (alt >= 15.0) { ++run; longest = std::max(longest, run); } else run = 0;
                allNight = allNight && alt >= 15.0;
                if (alt >= 15.3) { ++highRun; highLongest = std::max(highLongest, highRun); } else highRun = 0;
            }
            const bool shouldList = peak >= 15.0;
            const bool isListed = listed.contains(ce.name);
            if (problem.isEmpty() && shouldList != isListed && std::abs(peak - 15.0) > 0.3)
                problem = QString("%1 lat=%2 lon=%3 peak=%4 listed=%5").arg(ce.name).arg(p.lat).arg(p.lon).arg(peak).arg(isListed);
            if (isListed) {
                const PlannerEntry e = listed.value(ce.name);
                bool intervalAbove = true;
                for (int k = 0; k <= count; ++k) {
                    const qint64 t = std::min<double>(night.duskMs + qint64(k) * 120000, night.dawnMs);
                    if (t >= e.fromMs && t <= e.untilMs && altitudes.at(k) < 14.7) intervalAbove = false;
                }
                const double bestAltitude = planner.altitudeDeg(e.raHours, e.decDeg, p.lat,
                    planner.lst(planner.toJD(e.bestMs), p.lon));
                if (problem.isEmpty() && (std::abs(e.peakAlt - peak) > 0.3 || (std::abs(e.bestMs - peakMs) > 6 * 60000 && std::abs(bestAltitude - peak) > 0.02)
                    || std::abs((e.untilMs-e.fromMs) / 120000.0 - longest) > 3 || e.allNight != allNight
                    || std::abs(e.windowH * 3600000.0 - (e.untilMs-e.fromMs)) > 1.0
                    || e.fromMs < night.duskMs - 1 || e.untilMs > night.dawnMs + 1
                    || !intervalAbove || peak - bestAltitude > 0.3))
                    problem = QString("%1 lat=%2 lon=%3 alt=%4/%5 best=%6/%7 longest2m=%8 window=%9 allNight=%10/%11")
                        .arg(e.name).arg(p.lat).arg(p.lon).arg(e.peakAlt).arg(peak).arg(e.bestMs).arg(peakMs).arg(longest).arg(e.windowH).arg(e.allNight).arg(allNight);
            } else if (highLongest > 6 && problem.isEmpty()) {
                problem = QString("unlisted %1 lat=%2 lon=%3 15.3-degree run=%4 minutes").arg(ce.name).arg(p.lat).arg(p.lon).arg(highLongest * 2);
            }
        }
    }
    if (!problem.isEmpty()) {
        qInfo().noquote() << problem;
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
    }
}

void TestWorldwide::directionFilterAcrossHemisphere()
{
    QVERIFY(catalog.ready());
    PlannerService planner(&catalog);
    QRandomGenerator rng(123456);
    QString problem;
    for (double lat : {-55.0, 55.0}) {
        planner.computeAt(lat, 20.0, 0, utc(2026, 3, 20).toMSecsSinceEpoch());
        const NightTimes n = planner.night();
        for (int i = 0; i < 15; ++i) {
            QVariantList sectors; bool chosen[8];
            for (int k = 0; k < 8; ++k) { chosen[k] = rng.bounded(2); sectors.append(chosen[k]); }
            const double minAlt = 15 + rng.bounded(31);
            planner.setViewFilter(sectors, minAlt, true);
            QSet<QString> got;
            for (int j = 0; j < planner.objects()->entryCount(); ++j) got.insert(planner.objects()->entryAt(j).name);
            QSet<QString> expected, certain;
            if (n.dark) for (const CatalogEntry &ce : catalog.entries()) {
                double best = -90; bool sectorReached = false; int inside = 0, longestInside = 0;
                for (qint64 t = qint64(n.duskMs); t <= qint64(n.dawnMs); t += 120000) {
                    const double jd = planner.toJD(t), lst = planner.lst(jd, 20.0);
                    const double alt = planner.altitudeDeg(ce.raHours, ce.decDeg, lat, lst);
                    if (alt < minAlt - 0.3) { inside = 0; continue; }
                    best = std::max(best, alt);
                    const double az = planner.azimuthDeg(ce.raHours, ce.decDeg, lat, lst);
                    const int sector = int(std::lround(az / 45.0)) % 8;
                    const double centerDistance = std::abs(std::remainder(az - sector * 45.0, 360.0));
                    const double edgeDistance = 22.5 - centerDistance;
                    const int clockwise = (sector + 1) % 8, counterClockwise = (sector + 7) % 8;
                    if (chosen[sector] || (edgeDistance <= 1.0 && (chosen[clockwise] || chosen[counterClockwise]))) sectorReached = true;
                    inside = chosen[sector] && edgeDistance > 1.0 && alt >= minAlt + 0.3 ? inside + 1 : 0;
                    longestInside = std::max(longestInside, inside);
                }
                if (best >= minAlt - 0.3 && sectorReached) expected.insert(ce.name);
                if (longestInside > 6) certain.insert(ce.name);
            }
            if (problem.isEmpty() && (!expected.contains(got) || !got.contains(certain))) {
                QStringList missing = QSet<QString>(certain).subtract(got).values();
                QStringList extra = QSet<QString>(got).subtract(expected).values();
                problem = QString("lat=%1 filter=%2 min=%3 expectedCount=%4 actualCount=%5 missing=%6 extra=%7")
                    .arg(lat).arg(i).arg(minAlt).arg(expected.size()).arg(got.size())
                    .arg(missing.mid(0, 3).join(',')).arg(extra.mid(0, 3).join(','));
            }
        }
    }
    if (!problem.isEmpty()) {
        qInfo().noquote() << problem.left(1000);
        QVERIFY2(problem.isEmpty(), qPrintable(problem.left(1000)));
    }
}

void TestWorldwide::zonesAndExtremeTimes()
{
    const QTimeZone ny("America/New_York");
    const QTimeZone madrid("Europe/Madrid"), shanghai("Asia/Shanghai"), kathmandu("Asia/Kathmandu");
    QVERIFY(ny.isValid());
    QCOMPARE(WorldClock::zoneFor("", true, -71.06, ny, utc(2026, 1, 1).toMSecsSinceEpoch()), ny);
    QCOMPARE(WorldClock::zoneFor("computer", true, 151.21, ny, utc(2026, 1, 1).toMSecsSinceEpoch()), ny);
    QCOMPARE(WorldClock::zoneFor("Europe/Madrid", true, -3.7, ny, utc(2026, 1, 1).toMSecsSinceEpoch()), madrid);
    QCOMPARE(WorldClock::zoneFor("Asia/Shanghai", true, 87.6, ny, utc(2026, 1, 1).toMSecsSinceEpoch()), shanghai);
    QCOMPARE(WorldClock::zoneFor("Asia/Kathmandu", true, 85.32, ny, utc(2026, 1, 1).toMSecsSinceEpoch()), kathmandu);
    QCOMPARE(WorldClock::zoneFor("", true, 151.21, ny, utc(2026, 1, 1).toMSecsSinceEpoch()).offsetFromUtc(utc(2026,1,1)), 10 * 3600);
    QCOMPARE(WorldClock::zoneFor("", true, 139.69, ny, utc(2026, 1, 1).toMSecsSinceEpoch()).offsetFromUtc(utc(2026,1,1)), 9 * 3600);
    QCOMPARE(WorldClock::zoneFor("", true, -171.75, ny, utc(2026, 1, 1).toMSecsSinceEpoch()).offsetFromUtc(utc(2026,1,1)), -11 * 3600);
    QCOMPARE(WorldClock::zoneFor("", true, -157.4, ny, utc(2026, 1, 1).toMSecsSinceEpoch()).offsetFromUtc(utc(2026,1,1)), -10 * 3600);
    const QTimeZone auckland("Pacific/Auckland");
    QCOMPARE(WorldClock::zoneFor("", true, -171.75, auckland, utc(2026, 1, 1).toMSecsSinceEpoch()), auckland);
    const QTimeZone sydney("Australia/Sydney");
    const qint64 jan = utc(2026,1,15).toMSecsSinceEpoch(), jul = utc(2026,7,15).toMSecsSinceEpoch();
    QCOMPARE(WorldClock::zoneFor("Australia/Sydney", true, 151.21, ny, jan), sydney);
    QCOMPARE(WorldClock::zoneFor("Australia/Sydney", true, 151.21, ny, jul), sydney);
    QCOMPARE(sydney.offsetFromUtc(QDateTime::fromMSecsSinceEpoch(jan, QTimeZone::utc())), 11 * 3600);
    QCOMPARE(sydney.offsetFromUtc(QDateTime::fromMSecsSinceEpoch(jul, QTimeZone::utc())), 10 * 3600);
    QCOMPARE(WorldClock::zoneFor("Missing/Zone", true, 179, ny, utc(2026, 1, 1).toMSecsSinceEpoch()).standardTimeOffset(utc(2026,1,1)), 12 * 3600);
    WorldClock clock;
    for (double t : {0.0, -1.0, 1e100, 9e18}) QVERIFY(!clock.time(t).isNull());
}

void TestWorldwide::fabricatedIntakeScanAndLocales()
{
    QVERIFY(catalog.ready());
    for (quint32 seed : {1u, 7u, 0xabcdefu, 17u, 2026u, 0x7654321u}) {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString source = QDir(root.path()).filePath(QStringLiteral("telescope"));
        QVERIFY(QDir().mkpath(source));
        QList<Fabricated::Observer> observers;
        QVERIFY(Fabricated::makeLibrary(source, seed, &catalog, &observers));
        QVERIFY(observers.size() >= 4 && observers.size() <= 16);
        QVERIFY(Fabricated::bytes(QDir(source).filePath(QStringLiteral("Keep's_$(script).sh")), QByteArray("#!/bin/sh\ntrue\n")));
        QVERIFY(Fabricated::bytes(QDir(source).filePath(QStringLiteral("Don't_$(run).sh")), QByteArray("#!/bin/sh\ntrue\n")));
        QVERIFY(Fabricated::bytes(QDir(source).filePath(QStringLiteral("name with $value and 'quote'.sh")), QByteArray("#!/bin/sh\ntrue\n")));
        const QMap<QString, QByteArray> original = fileSet(source);
        QList<QVariantList> canonical;
        QList<QMap<QString, QByteArray>> outputs;
        for (bool sorting : {false, true}) {
            const QString photos = QDir(root.path()).filePath(sorting ? QStringLiteral("PhotosSorted") : QStringLiteral("PhotosPlain"));
            const QString jpegs = QStringLiteral("separate");
            QVERIFY(QDir().mkpath(QDir(photos).filePath(QStringLiteral("Calibration"))));
            const QString clash = QDir(photos).filePath(QStringLiteral("Calibration/Dark.fit"));
            QFile srcDark(QDir(source).filePath(QStringLiteral("Calibration/Dark.fit")));
            QVERIFY(srcDark.open(QIODevice::ReadOnly));
            const QByteArray sentinel(srcDark.size(), 'x');
            QVERIFY(Fabricated::bytes(clash, sentinel));
            const QByteArray clashHash = checksum(clash);
            QAtomicInt canceled(0);
            const QVariantMap intake = PhotoIntake::run(source, photos, jpegs, true, canceled,
                [](const QString &, const QString &, int, int) {}, sorting);
            QVERIFY2(intake.value(QStringLiteral("problem")).toString().isEmpty(), qPrintable(intake.value(QStringLiteral("problem")).toString()));
            bool clashPreserved = false;
            const auto copiedFiles = fileSet(photos);
            for (auto it = copiedFiles.cbegin(); it != copiedFiles.cend(); ++it) clashPreserved = clashPreserved || it.value() == clashHash;
            QVERIFY(clashPreserved);
            QCOMPARE(fileSet(source), original);
            QVERIFY(QFileInfo::exists(QDir(photos).filePath(QStringLiteral("Keep's_$(script).sh"))));
            QVERIFY(QFileInfo::exists(QDir(photos).filePath(QStringLiteral("Don't_$(run).sh"))));
            QVERIFY(QFileInfo::exists(QDir(photos).filePath(QStringLiteral("name with $value and 'quote'.sh"))));
            QVERIFY(QFileInfo::exists(QDir(photos).filePath(QStringLiteral("M 42_sub/broken.fit"))));
            QVERIFY(intake.value(QStringLiteral("failed")).toInt() == 0);
            FitsScanner scanner;
            QSignalSpy spy(&scanner, &FitsScanner::scanCompleted);
            scanner.scanDirectory(photos);
            QTRY_VERIFY_WITH_TIMEOUT(!spy.isEmpty(), 10000);
            const QVariantList metadata = spy.first().at(0).toList();
            const QVariantList targets = spy.first().at(1).toList();
            QVERIFY(!metadata.isEmpty());
            QHash<QString, int> expectedByObject, foundByObject;
            QHash<QString, double> expectedExposure;
            QHash<QString, Fabricated::Observer> expectedByFile;
            QSet<QString> foundFiles;
            for (const Fabricated::Observer &o : observers) { ++expectedByObject[o.object]; expectedExposure[o.object] += 10.0; }
            QDirIterator sourceFits(source, {QStringLiteral("Light_*.fit")}, QDir::Files, QDirIterator::Subdirectories);
            while (sourceFits.hasNext()) {
                const QString path = sourceFits.next();
                const QString name = QFileInfo(path).fileName();
                for (const Fabricated::Observer &o : observers) if (name.startsWith(QStringLiteral("Light_") + o.object + QLatin1Char('_')) && !expectedByFile.contains(name)) expectedByFile.insert(name, o);
            }
            for (const QVariant &row : metadata) {
                const QVariantMap m = row.toMap();
                if (m.value(QStringLiteral("File")).toString().startsWith(QStringLiteral("Light_"))
                    && m.value(QStringLiteral("Frame Type")).toString() == QStringLiteral("LIGHT")) {
                    foundFiles.insert(m.value(QStringLiteral("File")).toString());
                    ++foundByObject[m.value(QStringLiteral("Target")).toString()];
                    const QString latText = m.value(QStringLiteral("Latitude")).toString();
                    const QString lonText = m.value(QStringLiteral("Longitude")).toString();
                    QVERIFY(!latText.isEmpty() && !lonText.isEmpty());
                    const Fabricated::Observer o = expectedByFile.value(m.value(QStringLiteral("File")).toString());
                    QVERIFY(std::abs(latText.toDouble() - o.latitude) < 0.00001);
                    QVERIFY(std::abs(lonText.toDouble() - o.longitude) < 0.00001);
                }
            }
            QCOMPARE(foundByObject, expectedByObject);
            QSet<QString> expectedFiles;
            for (auto it = expectedByFile.cbegin(); it != expectedByFile.cend(); ++it) expectedFiles.insert(it.key());
            QCOMPARE(foundFiles, expectedFiles);
            for (const QVariant &row : targets) {
                const QVariantMap m = row.toMap();
                const QString name = m.value(QStringLiteral("Target")).toString();
                if (expectedExposure.contains(name)) QVERIFY(std::abs(m.value(QStringLiteral("Total Integration Time s")).toDouble() - expectedExposure.value(name)) < 0.01);
            }
            for (const QString &locale : {QStringLiteral("de_DE"), QStringLiteral("fr_FR"), QStringLiteral("ar_EG"), QStringLiteral("hi_IN"), QStringLiteral("tr_TR"), QStringLiteral("C")}) {
                QLocale::setDefault(QLocale(locale));
                FitsScanner again;
                QSignalSpy scan(&again, &FitsScanner::scanCompleted);
                again.scanDirectory(photos);
                QTRY_VERIFY_WITH_TIMEOUT(!scan.isEmpty(), 10000);
                QCOMPARE(scan.first().at(0).toList(), metadata);
                QCOMPARE(scan.first().at(1).toList(), targets);
                QCOMPARE(scan.first().at(2).toList(), spy.first().at(2).toList());
            }
            QVERIFY(expectedByFile.size() == observers.size());
            QMap<QString, QByteArray> sorted = fileSet(photos);
            QVERIFY(sorted.remove(QStringLiteral("meridian-sort-log.txt")) == 1);
            outputs.append(sorted);
            QVariantList normalized;
            for (const QVariant &row : metadata) {
                QVariantMap m = row.toMap();
                m[QStringLiteral("Path")] = QDir(photos).relativeFilePath(m.value(QStringLiteral("Path")).toString());
                normalized.append(m);
            }
            std::sort(normalized.begin(), normalized.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("Path")).toString() < b.toMap().value(QStringLiteral("Path")).toString();
            });
            canonical.append(normalized);
            QLocale::setDefault(QLocale::c());
        }
        QCOMPARE(canonical.at(0), canonical.at(1));
        if (outputs.at(0) != outputs.at(1)) {
            QString detail;
            for (auto it = outputs.at(0).cbegin(); it != outputs.at(0).cend(); ++it)
                if (outputs.at(1).value(it.key()) != it.value()) { detail = QString("%1 left=%2 right=%3").arg(it.key(), QString::fromLatin1(it.value()), QString::fromLatin1(outputs.at(1).value(it.key()))); break; }
            qInfo().noquote() << detail;
            QCOMPARE(outputs.at(0), outputs.at(1));
        }
    }
}

void TestWorldwide::tonightPicksAtPolarPlaces()
{
    QVERIFY(catalog.ready());
    TonightPicksModel picks;
    picks.setCatalog(&catalog);
    for (const auto place : {QPointF(90, 0), QPointF(-90, 0), QPointF(69.65, 18.96), QPointF(-33.87, 151.21), QPointF(0, 0.01)}) {
        picks.setLatitude(place.x());
        picks.setLongitude(place.y());
        QCoreApplication::processEvents();
        for (int i = 0; i < picks.rowCount(); ++i) QVERIFY(picks.entryAt(i).peakAlt >= 24.7);
    }
}

QTEST_MAIN(TestWorldwide)
#include "tst_worldwide.moc"
