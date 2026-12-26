#include "catalogservice.h"
#include "knownfacts.h"
#include "knownpaths.h"
#include "plannerservice.h"
#include "solarsystem.h"
#include "tonightpicksmodel.h"
#include "worldclock.h"

#include <QDateTime>
#include <QDir>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>

namespace {

const char kEncke[] = "0002P         2027 02 10.2272  0.338583  0.847330  187.2887  334.0197   11.3479  20261223  14.7  4.0  2P/Encke";

const QVariantList kEverywhere { true, true, true, true, true, true, true, true };

PlannerEntry object(const QString &name, double raHours = 0.0, double decDeg = 0.0)
{
    PlannerEntry e;
    e.name = name;
    e.raHours = raHours;
    e.decDeg = decDeg;
    if (name == QLatin1String("Moon")) e.type = name;
    else if (SolarSystem::planets().contains(name)) e.type = QStringLiteral("Planet");
    else if (name == QLatin1String("Encke")) {
        e.type = QStringLiteral("Comet");
        e.orbit = std::make_shared<const SolarSystem::Comet>(*SolarSystem::readComet(QString::fromLatin1(kEncke)));
    }
    return e;
}

SkyPath pathOn(const PlannerEntry &e, double lat, double lon, QDate evening, const QVariantList &sectors = kEverywhere)
{
    const qint64 noon = QDateTime(evening, QTime(12, 0), QTimeZone::utc()).toMSecsSinceEpoch() - qint64(lon / 15.0 * 3600000.0);
    return PlannerService::skyPath(e, lat, lon, sectors, noon + 60000, 0);
}

}

class Clock : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE SkyPath skyPathFor(const PlannerEntry &e, double lat, double lon, const QVariantList &sectors, int offset) const
    {
        return PlannerService::skyPath(e, lat, lon, sectors, now, offset);
    }
    qint64 now = 0;
};

class TestSkyPath : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init() { QTest::failOnWarning(QRegularExpression(".*\\.qml.*")); }
    void timesAgainstReference_data();
    void timesAgainstReference();
    void specialNights();
    void directionsTurnedOff();
    void marksLieOnThePath();
    void clockChangesAndZones_data();
    void clockChangesAndZones();
    void wordsForSpecialNights_data();
    void wordsForSpecialNights();
    void labelsNeverOverlap_data();
    void labelsNeverOverlap();
    void drawsQuickly();
    void factsAgainstReference();
    void factsFollowTheNight_data();
    void factsFollowTheNight();
    void plannedObjectsAreFoundByName();

private:
    QTemporaryDir m_settings;

    std::unique_ptr<QQuickView> show(Clock &clock, const PlannerEntry &e, double lat, double lon, QDate evening,
                                     const QVariantList &sectors, QSize size, int labelSize, const QString &longer);
};

void TestSkyPath::initTestCase()
{
    QVERIFY(m_settings.isValid());
    QStandardPaths::setTestModeEnabled(true);
    qRegisterMetaType<PlannerEntry>();
    qRegisterMetaType<SkyPath>();
    qmlRegisterType<TonightPicksModel>("Meridian", 1, 0, "TonightPicksModel");
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_skypath");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    QVERIFY(QSettings().fileName().startsWith(m_settings.path()));
}

void TestSkyPath::timesAgainstReference_data()
{
    QTest::addColumn<int>("row");
    for (int i = 0; i < int(std::size(kKnownPaths)); ++i)
        QTest::addRow("%s %s %s", kKnownPaths[i].place, kKnownPaths[i].object,
                      qPrintable(QDateTime::fromMSecsSinceEpoch(kKnownPaths[i].midnight, QTimeZone::utc()).date().toString(Qt::ISODate))) << i;
}

void TestSkyPath::timesAgainstReference()
{
    QFETCH(int, row);
    const KnownPath &k = kKnownPaths[row];
    const SkyPath path = PlannerService::skyPath(object(k.object, k.raHours, k.decDeg), k.lat, k.lon, kEverywhere, k.midnight - 11 * 3600000, 0);
    QVERIFY(std::abs(path.night.midnightMs - k.midnight) < 1000);
    QCOMPARE(path.night.dark, k.sunset != 0);
    QCOMPARE(path.fullyDark, k.darkFrom != 0);
    const auto near = [&](const char *what, double mine, qint64 known, double minutes) {
        if (qEnvironmentVariableIsSet("MERIDIAN_APART") && known > 0 && mine > 0)
            fprintf(stderr, "APART %s %s %.1f\n", what, k.object, std::abs(mine - known) / 1000.0);
        return known > 0 ? mine > 0.0 && std::abs(mine - known) < minutes * 60000 : known < 0 || mine == 0.0;
    };
    QVERIFY(near("sunset", path.night.sunsetMs, k.sunset, 1));
    QVERIFY(near("sunrise", path.night.sunriseMs, k.sunrise, 1));
    QVERIFY(near("dark", path.darkFromMs, k.darkFrom, 1));
    QVERIFY(near("light", path.darkUntilMs, k.darkUntil, 1));
    if (!path.night.dark) return;
    const double minutes = QLatin1String(k.object) == QLatin1String("Moon") ? 4 : 2;
    QVERIFY(near("rise", path.riseMs, k.rise, minutes));
    QVERIFY(near("set", path.setMs, k.set, minutes));
    QCOMPARE(path.up, !k.never);
    QCOMPARE(path.upAllNight, k.allNight);
}

void TestSkyPath::specialNights()
{
    const PlannerEntry m81 = object("M81", 9.9259, 69.0653), m42 = object("M42", 5.5881, -5.3911);

    const SkyPath sun = pathOn(m81, 69.65, 18.96, QDate(2026, 6, 20));
    QVERIFY(!sun.night.dark && !sun.fullyDark && sun.marks.isEmpty());

    const SkyPath bright = pathOn(m81, 60.17, 24.94, QDate(2026, 6, 20));
    QVERIFY(bright.night.dark && !bright.fullyDark && bright.dark.isEmpty() && !bright.evening.isEmpty());
    QVERIFY(bright.neverSets && bright.upAllNight);

    const SkyPath polar = pathOn(m81, 89.9, 0.0, QDate(2026, 12, 21));
    QVERIFY(polar.fullyDark && polar.darkAllDay && polar.neverSets && polar.upInDark);
    QVERIFY(polar.evening.isEmpty() && polar.morning.isEmpty());
    for (const QVariant &mark : polar.marks) QCOMPARE(mark.toMap().value("kind").toString(), QStringLiteral("best"));

    const SkyPath early = pathOn(m42, 35.2, -111.65, QDate(2026, 5, 12));
    QVERIFY(early.up && early.fullyDark && !early.upInDark && early.setMs > 0 && early.setMs < early.darkFromMs);
    QVERIFY(early.bestMs > 0);

    const SkyPath gone = pathOn(object("NGC104", 0.4014, -72.0814), 35.2, -111.65, QDate(2026, 12, 21));
    QVERIFY(!gone.up && !gone.inView && gone.marks.isEmpty());

    PlannerEntry still = object("Moon");
    const SkyPath moving = pathOn(still, 35.2, -111.65, QDate(2026, 12, 25));
    const double middle = moving.night.midnightMs / 86400000.0 + 2440587.5;
    still.type = QStringLiteral("Star");
    still.raHours = SolarSystem::moon(middle - 0.4).raHours;
    still.decDeg = SolarSystem::moon(middle - 0.4).decDeg;
    const SkyPath fixed = pathOn(still, 35.2, -111.65, QDate(2026, 12, 25));
    qInfo("Moon rise %.0f / %.0f, set %.0f / %.0f minutes from midnight, moving / standing still",
          (moving.riseMs - moving.night.midnightMs) / 60000, (fixed.riseMs - moving.night.midnightMs) / 60000,
          (moving.setMs - moving.night.midnightMs) / 60000, (fixed.setMs - moving.night.midnightMs) / 60000);
}

void TestSkyPath::directionsTurnedOff()
{
    const PlannerEntry m42 = object("M42", 5.5881, -5.3911);
    QVariantList north { true, false, false, false, false, false, false, true };
    const SkyPath hidden = pathOn(m42, 35.2, -111.65, QDate(2026, 12, 21), north);
    QVERIFY(hidden.up && hidden.upInDark && !hidden.inView && hidden.marks.isEmpty());

    QVariantList west { false, false, false, false, false, true, true, true };
    const SkyPath late = pathOn(m42, 35.2, -111.65, QDate(2026, 12, 21), west);
    QVERIFY(late.inView && late.inViewInDark && late.bestMs > 0);
    for (const QVariant &mark : late.marks)
        QVERIFY(west.at(int(std::lround(mark.toMap().value("az").toDouble() / 45.0)) % 8).toBool());

    QVariantList east { false, true, true, false, false, false, false, false };
    const SkyPath twilight = pathOn(object("M8", 18.0628, -24.3867), -33.87, 151.21, QDate(2026, 5, 20), east);
    QVERIFY(twilight.upInDark);
    QCOMPARE(twilight.inViewInDark, twilight.inView);
}

void TestSkyPath::marksLieOnThePath()
{
    for (const KnownPath &k : kKnownPaths) {
        const SkyPath path = PlannerService::skyPath(object(k.object, k.raHours, k.decDeg), k.lat, k.lon, kEverywhere, k.midnight - 11 * 3600000, 0);
        for (const QVariant &one : path.marks) {
            const QVariantMap mark = one.toMap();
            const double ms = mark.value("ms").toDouble(), alt = mark.value("alt").toDouble();
            QVERIFY2(ms >= path.night.sunsetMs - 1000 && ms <= path.night.sunriseMs + 1000, k.object);
            QVERIFY2(alt >= 0.0 && alt <= 90.0, k.object);
            const QString kind = mark.value("kind").toString();
            if (kind == "rise" || kind == "set") QVERIFY2(alt < 0.6, k.object);
        }
        if (path.inView) QVERIFY(path.bestMs > 0);
    }
}

void TestSkyPath::clockChangesAndZones_data()
{
    QTest::addColumn<QString>("zone");
    QTest::addColumn<double>("lat");
    QTest::addColumn<double>("lon");
    QTest::addColumn<QDate>("evening");
    QTest::addColumn<QString>("from");
    QTest::addColumn<QString>("until");
#include "knownclocks.inc"
}

void TestSkyPath::clockChangesAndZones()
{
    QFETCH(QString, zone); QFETCH(double, lat); QFETCH(double, lon); QFETCH(QDate, evening); QFETCH(QString, from); QFETCH(QString, until);
    const SkyPath path = pathOn(object("M45", 3.7833, 24.1167), lat, lon, evening);
    QLocale::setDefault(QLocale(QLocale::German));
    WorldClock clock;
    clock.setPlace(lat, lon);
    clock.setChoice(zone);
    const QString begins = clock.time(path.darkFromMs), ends = clock.time(path.darkUntilMs);
    clock.setChoice(QString());
    QLocale::setDefault(QLocale::c());
    const auto apart = [](const QString &a, const QString &b) {
        return std::abs(std::remainder(QTime::fromString(a, "HH:mm").secsTo(QTime::fromString(b, "HH:mm")), 86400.0));
    };
    QVERIFY2(apart(begins, from) <= 60, qPrintable(begins + " / " + from));
    QVERIFY2(apart(ends, until) <= 60, qPrintable(ends + " / " + until));
}

std::unique_ptr<QQuickView> TestSkyPath::show(Clock &clock, const PlannerEntry &e, double lat, double lon, QDate evening,
                                              const QVariantList &sectors, QSize size, int labelSize, const QString &longer)
{
    auto view = std::make_unique<QQuickView>();
    clock.now = QDateTime(evening, QTime(12, 0), QTimeZone::utc()).toMSecsSinceEpoch() - qint64(lon / 15.0 * 3600000.0) + 60000;
    view->rootContext()->setContextProperty("plannerService", &clock);
    view->rootContext()->setContextProperty("chosen", QVariant::fromValue(e));
    view->rootContext()->setContextProperty("testLat", lat);
    view->rootContext()->setContextProperty("testLon", lon);
    view->rootContext()->setContextProperty("testSectors", sectors);
    view->rootContext()->setContextProperty("testLabels", labelSize);
    view->rootContext()->setContextProperty("testLonger", longer);
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->resize(size);
    view->loadFromModule("Meridian", "SkyArcStage");
    view->show();
    return view;
}

void TestSkyPath::wordsForSpecialNights_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<double>("raHours");
    QTest::addColumn<double>("decDeg");
    QTest::addColumn<double>("lat");
    QTest::addColumn<double>("lon");
    QTest::addColumn<QDate>("evening");
    QTest::addColumn<QVariantList>("sectors");
    QTest::addColumn<QString>("words");
    const QVariantList north { true, true, false, false, false, false, false, true };
    const QVariantList west { false, false, false, false, false, true, true, false };
    const QVariantList east { false, false, true, false, false, false, false, false };
    const QVariantList none { false, false, false, false, false, false, false, false };
    QTest::newRow("sun-stays-up") << "M81" << 9.9259 << 69.0653 << 69.65 << 18.96 << QDate(2026, 6, 20) << kEverywhere << "It does not get dark there";
    QTest::newRow("never-fully-dark") << "M81" << 9.9259 << 69.0653 << 60.17 << 24.94 << QDate(2026, 6, 20) << kEverywhere << "It never gets fully dark that night. M81 never sets";
    QTest::newRow("dark-all-day") << "M81" << 9.9259 << 69.0653 << 89.9 << 0.0 << QDate(2026, 12, 21) << kEverywhere << "It stays fully dark all day.";
    QTest::newRow("only-in-twilight") << "M42" << 5.5881 << -5.3911 << 35.2 << -111.65 << QDate(2026, 5, 12) << kEverywhere << "up only in twilight";
    QTest::newRow("below-the-horizon") << "NGC104" << 0.4014 << -72.0814 << 35.2 << -111.65 << QDate(2026, 12, 21) << kEverywhere << "stays below the horizon";
    QTest::newRow("directions-off-all-night") << "M42" << 5.5881 << -5.3911 << 35.2 << -111.65 << QDate(2026, 12, 21) << north << "not in the directions you can see";
    QTest::newRow("directions-off-in-darkness") << "M42" << 5.5881 << -5.3911 << 35.2 << -111.65 << QDate(2026, 1, 10) << east << "During full darkness, this object is only in directions you turned off in My view.";
    QTest::newRow("no-directions") << "M42" << 5.5881 << -5.3911 << 35.2 << -111.65 << QDate(2026, 12, 21) << none << "No directions are turned on";
    QTest::newRow("part-of-the-sky") << "M42" << 5.5881 << -5.3911 << 35.2 << -111.65 << QDate(2026, 12, 21) << west << "M42 rises at";
}

void TestSkyPath::wordsForSpecialNights()
{
    QFETCH(QString, name); QFETCH(double, raHours); QFETCH(double, decDeg); QFETCH(double, lat); QFETCH(double, lon);
    QFETCH(QDate, evening); QFETCH(QVariantList, sectors); QFETCH(QString, words);
    Clock clock;
    const auto view = show(clock, object(name, raHours, decDeg), lat, lon, evening, sectors, QSize(312, 340), 11, QString());
    QCOMPARE(view->status(), QQuickView::Ready);
    QTest::qWait(150);
    const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS");
    if (!folder.isEmpty()) QVERIFY(view->grabWindow().save(QDir(folder).filePath(QString("words-%1.png").arg(QTest::currentDataTag()))));
    const QString shown = view->rootObject()->property("words").toString();
    QVERIFY2(shown.contains(words), qPrintable(shown));
}

void TestSkyPath::labelsNeverOverlap_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<int>("labelSize");
    QTest::addColumn<QString>("longer");
    QTest::newRow("normal") << QSize(312, 340) << 11 << QString();
    QTest::newRow("narrow") << QSize(220, 400) << 11 << QString();
    QTest::newRow("wide") << QSize(640, 340) << 11 << QString();
    QTest::newRow("large text") << QSize(312, 400) << 18 << QString();
    QTest::newRow("long words") << QSize(312, 400) << 11 << QStringLiteral("Vollständige ");
    QTest::newRow("long words, large text") << QSize(312, 400) << 16 << QStringLiteral("Vollständige ");
}

void TestSkyPath::labelsNeverOverlap()
{
    QFETCH(QSize, size); QFETCH(int, labelSize); QFETCH(QString, longer);
    const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS");
    int pictures = 0, labels = 0, marks = 0, bests = 0;
    for (int i = 0; i < int(std::size(kKnownPaths)); i += 5) {
        const KnownPath &k = kKnownPaths[i];
        const QDate evening = QDateTime::fromMSecsSinceEpoch(k.midnight, QTimeZone::utc()).addMSecs(qint64(k.lon / 15 * 3600000) - 43200000).date();
        Clock clock;
        const auto view = show(clock, object(k.object, k.raHours, k.decDeg), k.lat, k.lon, evening, kEverywhere, size, labelSize, longer);
        QCOMPARE(view->status(), QQuickView::Ready);
        QQuickItem *arc = view->rootObject()->findChild<QQuickItem *>("arc");
        QVERIFY(arc);
        QTRY_VERIFY(arc->property("painted").toInt() > 0 || !arc->isVisible());
        const QVariantList shown = arc->property("labels").value<QJSValue>().toVariant().toList();
        QList<QRectF> boxes;
        for (const QVariant &one : shown) {
            const QVariantMap m = one.toMap();
            const QRectF box(m["x"].toDouble(), m["y"].toDouble(), m["w"].toDouble(), m["h"].toDouble());
            QVERIFY2(QRectF(0, 0, arc->width(), arc->height()).contains(box), qPrintable(m["text"].toString()));
            for (const QRectF &other : boxes) QVERIFY2(!other.intersects(box), qPrintable(m["text"].toString()));
            boxes << box;
            if (m["kind"] == "best") ++bests;
            if (m["kind"] != "height") ++labels;
        }
        marks += int(clock.skyPathFor(object(k.object, k.raHours, k.decDeg), k.lat, k.lon, kEverywhere, 0).marks.size());
        QVERIFY(!view->rootObject()->property("words").toString().isEmpty());
        QVERIFY(!view->rootObject()->property("words").toString().contains('%'));
        if (!folder.isEmpty()) {
            QTest::qWait(60);
            view->grabWindow().save(QDir(folder).filePath(QString("%1-%2-%3-%4.png").arg(QTest::currentDataTag()).arg(k.place, k.object).arg(i)));
        }
        ++pictures;
    }
    qInfo("%d pictures, %d of %d marks have a label, %d highest points", pictures, labels, marks, bests);
}

void TestSkyPath::drawsQuickly()
{
    for (const char *name : { "M42", "Moon", "Jupiter", "Encke" }) {
        const PlannerEntry e = object(name, 5.5881, -5.3911);
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 50; ++i) pathOn(e, 35.2, -111.65, QDate(2026, 12, 1).addDays(i));
        qInfo("%s: %.2f ms for one path", name, timer.nsecsElapsed() / 50e6);
        QVERIFY(timer.elapsed() / 50 < 100);
    }
}

void TestSkyPath::factsAgainstReference()
{
    CatalogService catalog;
    PlannerService planner(&catalog);
    double worst = 0, height = 0;
    int gone = 0;
    for (const KnownFacts &k : kKnownFacts) {
        const qint64 now = QDateTime(QDate(2026, 12, 25), QTime(12, 1), QTimeZone::utc()).toMSecsSinceEpoch() - qint64(k.lon / 15 * 3600000);
        planner.computeAt(k.lat, k.lon, k.night, now);
        PlannerEntry old = object(k.object);
        old.fromMs = old.untilMs = old.bestMs = 1000;
        const PlannerEntry facts = planner.entryFor(old);
        const QByteArray where = QByteArray(k.place) + ' ' + k.object + ' ' + QByteArray::number(k.night);
        if (k.best == 0) {
            ++gone;
            QVERIFY2(facts.bestMs == 0 && facts.fromMs == 0 && facts.untilMs == 0 && !facts.allNight && facts.windowH == 0, where);
            QCOMPARE(planner.whyNotUp(facts), QStringLiteral("low"));
            continue;
        }
        QVERIFY2(planner.whyNotUp(facts).isEmpty(), where);
        const double apart = std::max(std::abs(facts.fromMs - k.from), std::abs(facts.untilMs - k.until));
        worst = std::max(worst, apart);
        height = std::max(height, std::abs(facts.peakAlt - k.peak));
        QVERIFY2(apart < 4 * 60000, where + ' ' + QByteArray::number(apart / 60000));
        QVERIFY2(std::abs(facts.peakAlt - k.peak) < 0.3, where);
        QVERIFY2(std::abs(facts.bestMs - k.best) < 5 * 60000, where + ' ' + QByteArray::number((facts.bestMs - k.best) / 60000));
        const SkyPath path = PlannerService::skyPath(facts, k.lat, k.lon, kEverywhere, now, k.night);
        QVERIFY2(std::abs(path.bestMs - facts.bestMs) < 30000, where);
    }
    qInfo("%d nights, not up on %d, window at most %.0f s off, height at most %.2f degrees", int(std::size(kKnownFacts)), gone, worst / 1000, height);
}

void TestSkyPath::factsFollowTheNight_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name : { "Moon", "Venus", "Jupiter", "Encke", "NGC1976", "NGC224" }) QTest::newRow(name) << name;
}

void TestSkyPath::factsFollowTheNight()
{
    QFETCH(QString, name);
    CatalogService catalog;
    PlannerService planner(&catalog);
    WorldClock clock;
    QQmlEngine engine;
    QQmlComponent stand(&engine);
    stand.setData(R"(import QtQuick
        QtObject {
            property QtObject weather: QtObject { property real latitude: 35.2; property real longitude: -111.65
                signal locationChanged(); signal weatherUpdated(); function fetchWeather(y, m) {} }
            property QtObject wiki: QtObject { signal infoboxReady(var data, string objectName); signal lookupFailed(string objectName, string error); function lookup(n) {} }
            property QtObject plans: QtObject { signal scheduleChanged(); function isScheduled(d, n) { return false } function titleOf(n) { return n } }
            property QtObject words: QtObject { signal changed() }
        })", QUrl());
    const std::unique_ptr<QObject> stubs(stand.create());
    QVERIFY2(stubs, qPrintable(stand.errorString()));
    QQmlContext *root = engine.rootContext();
    root->setContextProperty("plannerService", &planner);
    root->setContextProperty("catalogService", &catalog);
    root->setContextProperty("worldClock", &clock);
    root->setContextProperty("weatherService", stubs->property("weather").value<QObject *>());
    root->setContextProperty("wikiService", stubs->property("wiki").value<QObject *>());
    root->setContextProperty("schedulerService", stubs->property("plans").value<QObject *>());
    root->setContextProperty("language", stubs->property("words").value<QObject *>());
    QQmlComponent component(&engine);
    component.loadFromModule("Meridian", "SkyPlan");
    const std::unique_ptr<QObject> plan(component.create());
    QVERIFY2(plan, qPrintable(component.errorString()));

    PlannerEntry first = object(name);
    if (first.type.isEmpty()) first = planner.entryNamed(name);
    QVERIFY(!first.name.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(plan.get(), "choose", Q_ARG(QVariant, QVariant::fromValue(first))));

    int up = 0, missing = 0;
    QSet<qint64> bests;
    const auto check = [&](const char *when) {
        const PlannerEntry shown = plan->property("selectedObj").value<PlannerEntry>();
        const NightTimes night = planner.night();
        const QString note = plan->property("selectedNote").toString();
        QCOMPARE(shown.name, first.name);
        QCOMPARE(note.isEmpty(), shown.bestMs > 0);
        if (shown.bestMs > 0) {
            ++up;
            bests << qint64(shown.bestMs);
            QVERIFY2(shown.fromMs >= night.sunsetMs && shown.untilMs <= night.sunriseMs, when);
            QVERIFY2(shown.bestMs >= shown.fromMs && shown.bestMs <= shown.untilMs, when);
            const QPointF place = planner.placeAt(shown, shown.bestMs);
            const double lst = planner.lst(planner.toJD(shown.bestMs), plan->property("longitude").toDouble());
            QVERIFY2(std::abs(planner.altitudeDeg(place.x(), place.y(), plan->property("latitude").toDouble(), lst) - shown.peakAlt) < 0.05, when);
        } else {
            ++missing;
            QVERIFY2(shown.fromMs == 0 && shown.untilMs == 0 && shown.windowH == 0 && !shown.allNight, when);
        }
    };
    check("chosen");
    for (int night : { 1, 2, 9, 16, 40, 120, 200, 300, 0 }) {
        plan->setProperty("nightOffset", night);
        check("another night");
    }
    QVERIFY(bests.size() >= 3);
    for (const auto &[lat, lon] : { std::pair(-33.87, 151.21), std::pair(69.65, 18.96), std::pair(-77.85, 166.67), std::pair(-0.18, -78.47) }) {
        plan->setProperty("latitude", lat);
        plan->setProperty("longitude", lon);
        for (int night : { 0, 30, 180 }) {
            plan->setProperty("nightOffset", night);
            check("another place");
        }
    }
    plan->setProperty("viewSectors", QVariantList { false, false, false, false, false, false, false, false });
    plan->setProperty("viewFilterEnabled", true);
    QCOMPARE(plan->property("selectedObj").value<PlannerEntry>().bestMs, 0.0);
    check("no directions");
    plan->setProperty("viewFilterEnabled", false);
    check("all directions");

    plan->setProperty("nightOffset", 0);
    const double before = planner.night().midnightMs;
    planner.computeAt(-0.18, -78.47, 0, QDateTime::currentMSecsSinceEpoch() + 24 * 3600000);
    QVERIFY(planner.night().midnightMs > before + 23 * 3600000);
    check("the next day");
    QVERIFY(up > 0 && missing > 0);
}

void TestSkyPath::plannedObjectsAreFoundByName()
{
    CatalogService catalog;
    PlannerService planner(&catalog);
    planner.computeAt(35.2, -111.65, 0, QDateTime(QDate(2026, 12, 25), QTime(20, 0), QTimeZone::utc()).toMSecsSinceEpoch());
    QVERIFY(planner.entryNamed("Moon").bestMs > 0);
    QCOMPARE(planner.entryNamed("Mars").type, QStringLiteral("Planet"));
    const PlannerEntry south = planner.entryNamed("NGC104");
    QCOMPARE(south.name, QStringLiteral("NGC104"));
    QVERIFY(south.bestMs == 0 && !south.type.isEmpty());
    QVERIFY(planner.entryNamed("no such thing").name.isEmpty());
    QVERIFY(planner.entryNamed("").name.isEmpty());
}

QTEST_MAIN(TestSkyPath)
#include "tst_skypath.moc"
