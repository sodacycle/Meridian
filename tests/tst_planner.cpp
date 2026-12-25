#include "catalogservice.h"
#include "plannerservice.h"
#include "coarselocation.h"

#include <QDateTime>
#include <QTimeZone>
#include <QtTest>

class TestPlanner : public QObject
{
    Q_OBJECT

private slots:
    void objectsAreFilteredByKind_data();
    void objectsAreFilteredByKind();
    void allObjectsCanBeNarrowedAndSorted();
    void initTestCase();
    void includesFamousObjects_data();
    void includesFamousObjects();
    void leavesOutNonObjects();
    void knowsPolarisHeight();
    void transitIsDueSouth();
    void listedObjectsClearMinimumHeight();
    void southernObjectsHiddenFromNorth();
    void directionFilterOnlyRemoves();
    void searchAndSort();
    void sentLocationIsRounded();

private:
    CatalogService m_catalog;
    const CatalogEntry *find(const QString &name) const;
};

const CatalogEntry *TestPlanner::find(const QString &name) const
{
    for (const CatalogEntry &e : m_catalog.entries())
        if (e.name == name)
            return &e;
    return nullptr;
}

void TestPlanner::initTestCase()
{
    QVERIFY(m_catalog.ready());
    QVERIFY(m_catalog.entries().size() > 12000);
}

void TestPlanner::includesFamousObjects_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("Andromeda Galaxy") << "NGC224";
    QTest::newRow("Orion Nebula") << "NGC1976";
    QTest::newRow("Crab Nebula") << "NGC1952";
    QTest::newRow("Western Veil") << "NGC6960";
    QTest::newRow("Jellyfish Nebula") << "IC443";
    QTest::newRow("Running Man") << "NGC1977";
    QTest::newRow("Cocoon Nebula") << "IC5146";
    QTest::newRow("Christmas Tree") << "NGC2264";
    QTest::newRow("Sagittarius Star Cloud") << "IC4715";
    QTest::newRow("Mice Galaxies") << "NGC4676";
}

void TestPlanner::includesFamousObjects()
{
    QFETCH(QString, name);
    const CatalogEntry *e = find(name);
    QVERIFY2(e, qPrintable(name + " is missing from the planner catalog"));
    QVERIFY(e->raHours > 0.0);
}

void TestPlanner::leavesOutNonObjects()
{
    for (const CatalogEntry &e : m_catalog.entries())
        QVERIFY2(!e.type.contains("nonexistent", Qt::CaseInsensitive), qPrintable(e.name));
}

void TestPlanner::knowsPolarisHeight()
{
    PlannerService planner(&m_catalog);
    for (double lstDeg = 0; lstDeg < 360; lstDeg += 30)
        QVERIFY(std::abs(planner.altitudeDeg(2.53, 89.26, 51.5, lstDeg) - 51.5) < 0.8);
}

void TestPlanner::transitIsDueSouth()
{
    PlannerService planner(&m_catalog);
    const double raH = 5.588;
    const double decDeg = -5.39;
    QVERIFY(std::abs(planner.altitudeDeg(raH, decDeg, 40.0, raH * 15.0) - (90.0 - 45.39)) < 0.01);
    QVERIFY(std::abs(planner.azimuthDeg(raH, decDeg, 40.0, raH * 15.0) - 180.0) < 0.01);
    QVERIFY(planner.azimuthDeg(raH, decDeg, 40.0, raH * 15.0 - 45.0) < 180.0);
}

void TestPlanner::listedObjectsClearMinimumHeight()
{
    PlannerService planner(&m_catalog);
    for (int nightOffset : { 0, 60, 120, 180, 240, 300 }) {
        planner.compute(40.0, -75.0, nightOffset);
        const int count = planner.objects()->entryCount();
        QVERIFY(count > 3000);
        for (int i = 0; i < count; ++i) {
            const PlannerEntry e = planner.objects()->entryAt(i);
            QVERIFY(e.peakAlt >= 15.0);
            QVERIFY(e.peakAlt <= 90.0);
            const NightTimes night = planner.night();
            QVERIFY(e.windowH > 0.0 && e.windowH <= (night.dawnMs - night.duskMs) / 3600000.0 + 0.001);
            QVERIFY(e.fromMs >= night.duskMs && e.untilMs <= night.dawnMs);
            QVERIFY(e.bestMs >= e.fromMs && e.bestMs <= e.untilMs);
        }
    }
}

void TestPlanner::southernObjectsHiddenFromNorth()
{
    PlannerService planner(&m_catalog);
    planner.compute(55.0, 10.0, 0);
    for (int i = 0; i < planner.objects()->entryCount(); ++i)
        QVERIFY(planner.objects()->entryAt(i).decDeg > -20.0);
}

void TestPlanner::directionFilterOnlyRemoves()
{
    PlannerService planner(&m_catalog);
    planner.compute(40.0, -75.0, 0);
    const int everything = planner.objects()->entryCount();
    planner.setViewFilter({ false, true, true, true, true, false, false, false }, 30.0, true);
    const int eastOnly = planner.objects()->entryCount();
    QVERIFY(eastOnly > 0);
    QVERIFY(eastOnly < everything);
    planner.setViewFilter({ true, true, true, true, true, true, true, true }, 15.0, false);
    QCOMPARE(planner.objects()->entryCount(), everything);
}

void TestPlanner::searchAndSort()
{
    PlannerService planner(&m_catalog);
    planner.compute(40.0, -75.0, 0);
    VisibleObjectsModel *model = planner.objects();
    model->sortBy("Mag", true);
    for (int i = 1; i < model->entryCount(); ++i)
        QVERIFY(model->entryAt(i - 1).mag <= model->entryAt(i).mag);
    model->setFilter("ngc188");
    QVERIFY(model->entryCount() >= 1);
    QVERIFY(model->entryAt(0).name.startsWith("NGC188"));
    model->setFilter("no such object");
    QCOMPARE(model->entryCount(), 0);
}

void TestPlanner::sentLocationIsRounded()
{
    QCOMPARE(coarseCoordinate(51.476852), QString("51.48"));
    QCOMPARE(coarseCoordinate(-120.123456), QString("-120.12"));
    QCOMPARE(coarseCoordinate(0.0), QString("0.00"));
}

void TestPlanner::objectsAreFilteredByKind_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<bool>("galaxy");
    QTest::addColumn<bool>("nebula");
    QTest::addColumn<bool>("cluster");
    QTest::newRow("galaxy") << "Galaxy" << true << false << false;
    QTest::newRow("galaxy cluster") << "Galaxy Cluster" << true << false << false;
    QTest::newRow("open cluster") << "Open Cluster" << false << false << true;
    QTest::newRow("cluster and nebula") << "Star cluster + Nebula" << false << true << true;
    QTest::newRow("planetary nebula") << "Planetary Nebula" << false << true << false;
    QTest::newRow("supernova remnant") << "Supernova Remnant" << false << true << false;
}

void TestPlanner::objectsAreFilteredByKind()
{
    QFETCH(QString, type);
    QTEST(VisibleObjectsModel::isKind(type, "galaxy"), "galaxy");
    QTEST(VisibleObjectsModel::isKind(type, "nebula"), "nebula");
    QTEST(VisibleObjectsModel::isKind(type, "cluster"), "cluster");
    QVERIFY(VisibleObjectsModel::isKind(type, ""));
}

void TestPlanner::allObjectsCanBeNarrowedAndSorted()
{
    PlannerEntry faint;  faint.name = "NGC1";  faint.type = "Galaxy";       faint.mag = 14;
    PlannerEntry bright; bright.name = "NGC2"; bright.type = "Galaxy";      bright.mag = 4;
    PlannerEntry group;  group.name = "NGC3";  group.type = "Open Cluster"; group.mag = 2;
    VisibleObjectsModel model;
    model.sortBy("Mag", true);
    model.setEntries({ faint, bright, group });
    QCOMPARE(model.entryCount(), 3);
    QCOMPARE(model.entryAt(0).name, QString("NGC3"));
    model.setKind("galaxy");
    QCOMPARE(model.entryCount(), 2);
    QCOMPARE(model.entryAt(0).name, QString("NGC2"));
    model.setFilter("ngc1");
    QCOMPARE(model.entryCount(), 1);
    model.setKind("");
    model.setFilter("");
    QCOMPARE(model.entryCount(), 3);
}

QTEST_MAIN(TestPlanner)
#include "tst_planner.moc"
