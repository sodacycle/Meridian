#include "appsettings.h"
#include "catalogservice.h"
#include "fitsscanner.h"
#include "metadatamodel.h"
#include "movingobjectsmodel.h"
#include "objectorder.h"
#include "photogallerymodel.h"
#include "webstore.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QLocale>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <ctime>

class TestObjectOrder : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void startsNewestFirst();
    void mostPhotosFirst();
    void mostDiskSpaceFirst();
    void tiesKeepNewestFirst();
    void bestKnownFirst();
    void otherNamesCountAsTheSameObject();
    void brightestFirst();
    void bestTonightFirst();
    void bestTonightFollowsTheView();
    void bestTonightWithoutAPlace();
    void bestTonightWhereItNeverGetsDark();
    void starsUseThePlaceInTheirPhotos();
    void theSunIsNeverBestTonight();
    void newPhotosAreSorted();
    void theGalleryKeepsItsOwnOrder();
    void anUnknownChoiceIsNewestFirst();
    void theChoiceIsRemembered();
    void theFileSizeIsNoColumn();
    void aLargeLibraryIsFast();
    void changingTheOrderRecalculatesNothing();
    void changingTheOrderReadsNoFile();
    void theSkyFollowsPlaceViewAndNight();
    void theSkyFollowsTheObjects();
    void laterTonightCountsOnlyWhatIsLeft();
    void aCometIsReadOnce();

private:
    QTemporaryDir     m_dir;
    CatalogService    m_catalog;
    PhotoGalleryModel m_gallery;
};

namespace {

QVariantMap photo(const QString &target, const QString &start, qint64 size = 0, const QString &ra = "Unknown", const QString &dec = "Unknown")
{
    return { { "Frame Type", "LIGHT" }, { "Target", target }, { "Start Time UTC", start }, { "Path", "/a/" + target + start + ".fit" },
             { "Rejected", false }, { "File Size", size }, { "RA", ra }, { "DEC", dec } };
}

QVariantMap target(const QString &name, int count)
{
    return { { "Target", name }, { "FITS Count", count }, { "Total Integration Time s", count * 10.0 } };
}

qint64 utc(int year, int month, int day, int hour)
{
    return QDateTime(QDate(year, month, day), QTime(hour, 0), QTimeZone::utc()).toMSecsSinceEpoch();
}

void loadNames(PhotoGalleryModel &gallery, const QStringList &names)
{
    QVariantList files, targets;
    for (int i = 0; i < names.size(); ++i) {
        files << photo(names.at(i), QDateTime(QDate(2026, 1, 1).addDays(names.size() - i), QTime(3, 0)).toString("yyyy-MM-dd hh:mm:ss"));
        targets << target(names.at(i), 1);
    }
    gallery.load(files, targets);
}

QStringList names(const ObjectOrder &order)
{
    QStringList out;
    for (int i = 0; i < order.rowCount(); ++i) out << order.index(i, 0).data(PhotoGalleryModel::TargetNameRole).toString();
    return out;
}

QStringList facts(const ObjectOrder &order)
{
    QStringList out;
    for (int i = 0; i < order.rowCount(); ++i) out << order.index(i, 0).data(ObjectOrder::FactRole).toString();
    return out;
}

const QString kCometFile = QStringLiteral("https://www.minorplanetcenter.net/iau/Ephemerides/Comets/Soft00Cmt.txt");

qint64 readsSoFar()
{
    QFile io("/proc/self/io");
    if (!io.open(QIODevice::ReadOnly)) return -1;
    for (const QByteArray &line : io.readAll().split('\n'))
        if (line.startsWith("syscr:")) return line.mid(6).trimmed().toLongLong();
    return -1;
}

void everyOrder(ObjectOrder &order)
{
    for (int round = 0; round < 3; ++round)
        for (const QString &way : ObjectOrder::orders()) {
            order.setOrder(way);
            names(order);
            facts(order);
        }
}

const qint64 kJanuary = utc(2026, 1, 15, 20);

void place(ObjectOrder &order)
{
    order.setLatitude(35.2);
    order.setLongitude(-111.7);
    order.refreshAt(kJanuary);
}

}

void TestObjectOrder::initTestCase()
{
    qputenv("TZ", "America/Phoenix");
    tzset();
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_objectorder");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QVERIFY(m_catalog.ready());
}

void TestObjectOrder::init()
{
    QSettings().clear();
    m_gallery.load({}, {});
}

void TestObjectOrder::startsNewestFirst()
{
    ObjectOrder order;
    order.setGallery(&m_gallery);
    m_gallery.load({ photo("M 1", "2026-01-02 03:00:00"), photo("M 31", "2026-01-04 03:00:00"), photo("M 42", "2026-01-03 03:00:00") },
                   { target("M 1", 9), target("M 31", 1), target("M 42", 5), target("Bias", 3) });
    QCOMPARE(order.order(), QString("newest"));
    QCOMPARE(names(order), QStringList({ "M 31", "M 42", "M 1", "Bias" }));
    QCOMPARE(facts(order), QStringList({ "Last on 3 Jan 2026", "Last on 2 Jan 2026", "Last on 1 Jan 2026", "" }));
    QCOMPARE(order.roleNames().value(ObjectOrder::FactRole), QByteArray("fact"));
    QCOMPARE(order.roleNames().value(PhotoGalleryModel::TargetNameRole), QByteArray("targetName"));
}

void TestObjectOrder::mostPhotosFirst()
{
    m_gallery.load({ photo("M 1", "2026-01-02 03:00:00"), photo("M 31", "2026-01-04 03:00:00"), photo("M 42", "2026-01-03 03:00:00") },
                   { target("M 1", 9), target("M 31", 1), target("M 42", 5) });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setOrder("photos");
    QCOMPARE(names(order), QStringList({ "M 1", "M 42", "M 31" }));
    QCOMPARE(facts(order).constFirst(), QString("Last on 1 Jan 2026"));
}

void TestObjectOrder::mostDiskSpaceFirst()
{
    QVariantMap dark = photo("M 31", "2026-01-04 04:00:00", 90'000'000'000);
    dark["Frame Type"] = "DARK";
    m_gallery.load({ photo("M 1", "2026-01-02 03:00:00", 2'000'000), photo("M 31", "2026-01-04 03:00:00", 4'000'000), dark,
                     photo("M 42", "2026-01-03 03:00:00", 3'000'000'000), photo("M 42", "2026-01-03 03:01:00", 1'200'000'000),
                     photo("M 5", "2026-01-05 03:00:00") },
                   { target("M 1", 1), target("M 31", 1), target("M 42", 2), target("M 5", 1) });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setOrder("space");
    QCOMPARE(names(order), QStringList({ "M 42", "M 31", "M 1", "M 5" }));
    QCOMPARE(facts(order), QStringList({ "4.2 GB of photos", "4.0 MB of photos", "2.0 MB of photos", "Size not known" }));
}

void TestObjectOrder::tiesKeepNewestFirst()
{
    loadNames(m_gallery, { "Newest", "Newer", "Older", "Oldest" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    place(order);
    for (const QString &way : ObjectOrder::orders()) {
        order.setOrder(way);
        QVERIFY2(names(order) == QStringList({ "Newest", "Newer", "Older", "Oldest" }), qPrintable(way));
    }
}

void TestObjectOrder::bestKnownFirst()
{
    loadNames(m_gallery, { "HIP 12345", "NGC 2281", "M 108", "NGC 1501", "M 42", "Lunar", "M 31", "IC 434", "Jupiter", "NGC 7000", "M 45", "Solar" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("known");
    const QStringList sorted = names(order);
    QCOMPARE(sorted.first(9), QStringList({ "Lunar", "Solar", "Jupiter", "M 31", "M 42", "M 45", "IC 434", "NGC 7000", "M 108" }));
    QCOMPARE(sorted.constLast(), QString("HIP 12345"));
    QVERIFY(facts(order).constFirst().startsWith("Last on"));
}

void TestObjectOrder::otherNamesCountAsTheSameObject()
{
    loadNames(m_gallery, { "M 108", "NGC 224", "NGC_1976", "m51", "M 108 " });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("known");
    QCOMPARE(names(order), QStringList({ "NGC 224", "NGC_1976", "m51", "M 108", "M 108 " }));
}

void TestObjectOrder::brightestFirst()
{
    loadNames(m_gallery, { "HIP 12345", "NGC 253", "M 51", "M 45", "Lunar", "Solar", "M 31", "Jupiter" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("bright");
    order.refreshAt(kJanuary);
    QCOMPARE(names(order), QStringList({ "Solar", "Lunar", "Jupiter", "M 45", "M 31", "NGC 253", "M 51", "HIP 12345" }));
    const QStringList said = facts(order);
    QCOMPARE(said.at(0), QString("Magnitude -26.7"));
    QCOMPARE(said.at(3), QString("Magnitude 1.6"));
    QCOMPARE(said.at(5), QString("Magnitude 7.2"));
    QCOMPARE(said.at(7), QString("Brightness not known"));
}

void TestObjectOrder::bestTonightFirst()
{
    loadNames(m_gallery, { "HIP 12345", "M 8", "M 42", "NGC 5139", "M 81", "M 45" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    QCOMPARE(names(order), QStringList({ "M 45", "M 81", "M 42", "HIP 12345", "M 8", "NGC 5139" }));
    const QStringList said = facts(order);
    for (int i = 0; i < 3; ++i) QVERIFY2(said.at(i).startsWith("Best"), qPrintable(said.at(i)));
    for (int i = 3; i < 6; ++i) QCOMPARE(said.at(i), QString("Not high enough tonight"));
    order.refreshAt(utc(2026, 7, 15, 20));
    const QStringList july = names(order);
    QVERIFY(july.indexOf("M 8") < july.indexOf("M 42"));
    QVERIFY(facts(order).at(july.indexOf("M 8")).startsWith("Best"));
    QCOMPARE(facts(order).at(july.indexOf("M 42")), QString("Not high enough tonight"));
}

void TestObjectOrder::bestTonightFollowsTheView()
{
    loadNames(m_gallery, { "M 42", "M 81" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    order.setViewSectors({ true, true, false, false, false, false, false, true });
    QVERIFY(!facts(order).contains("Not in your view tonight"));
    order.setViewFilterEnabled(true);
    QCOMPARE(names(order), QStringList({ "M 81", "M 42" }));
    QCOMPARE(facts(order).at(1), QString("Not in your view tonight"));
    order.setViewSectors({ false, false, false, true, true, true, false, false });
    QCOMPARE(names(order), QStringList({ "M 42", "M 81" }));
    order.setViewMinAltitude(80);
    QCOMPARE(facts(order), QStringList({ "Not in your view tonight", "Not in your view tonight" }));
}

void TestObjectOrder::bestTonightWithoutAPlace()
{
    loadNames(m_gallery, { "M 8", "M 42" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    QCOMPARE(names(order), QStringList({ "M 8", "M 42" }));
    QVERIFY(facts(order).constFirst().startsWith("Last on"));
    place(order);
    QCOMPARE(names(order), QStringList({ "M 42", "M 8" }));
}

void TestObjectOrder::bestTonightWhereItNeverGetsDark()
{
    loadNames(m_gallery, { "M 8", "M 42" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    order.setLatitude(78.0);
    order.setLongitude(15.0);
    order.refreshAt(utc(2026, 6, 21, 12));
    QCOMPARE(names(order), QStringList({ "M 8", "M 42" }));
    QCOMPARE(facts(order).constFirst(), QString("Not high enough tonight"));
}

void TestObjectOrder::starsUseThePlaceInTheirPhotos()
{
    m_gallery.load({ photo("Unnamed", "2026-01-04 03:00:00"), photo("AE Aurigae", "2026-01-03 03:00:00", 0, "79.08", "34.31") },
                   { target("Unnamed", 1), target("AE Aurigae", 1) });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    QCOMPARE(names(order), QStringList({ "AE Aurigae", "Unnamed" }));
    QVERIFY(facts(order).constFirst().startsWith("Best"));
    order.setOrder("bright");
    QCOMPARE(facts(order), QStringList({ "Brightness not known", "Brightness not known" }));
}

void TestObjectOrder::theSunIsNeverBestTonight()
{
    m_gallery.load({ photo("Solar", "2026-01-04 18:00:00", 0, "100.0", "30.0"), photo("M 42", "2026-01-03 03:00:00") },
                   { target("Solar", 1), target("M 42", 1) });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    QCOMPARE(names(order), QStringList({ "M 42", "Solar" }));
}

void TestObjectOrder::newPhotosAreSorted()
{
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setOrder("photos");
    for (int round = 1; round < 4; ++round) {
        m_gallery.load({ photo("M 1", "2026-01-02 03:00:00"), photo("M 31", "2026-01-04 03:00:00") },
                       { target("M 1", round * 3), target("M 31", 5) });
        QCOMPARE(names(order).constFirst(), QString(round == 1 ? "M 31" : "M 1"));
    }
    m_gallery.load({}, {});
    QCOMPARE(order.rowCount(), 0);
}

void TestObjectOrder::theGalleryKeepsItsOwnOrder()
{
    loadNames(m_gallery, { "M 108", "M 31" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("known");
    QCOMPARE(names(order).constFirst(), QString("M 31"));
    QCOMPARE(m_gallery.nameAt(0), QString("M 108"));
}

void TestObjectOrder::anUnknownChoiceIsNewestFirst()
{
    ObjectOrder order;
    order.setOrder("photos");
    QSignalSpy changed(&order, &ObjectOrder::orderChanged);
    order.setOrder("something else");
    QCOMPARE(order.order(), QString("newest"));
    QCOMPARE(changed.count(), 1);
}

void TestObjectOrder::theChoiceIsRemembered()
{
    {
        AppSettings settings;
        QCOMPARE(settings.objectOrder(), QString("newest"));
        QSignalSpy changed(&settings, &AppSettings::objectOrderChanged);
        settings.setObjectOrder("space");
        settings.setObjectOrder("space");
        QCOMPARE(changed.count(), 1);
    }
    QCOMPARE(AppSettings().objectOrder(), QString("space"));
}

void TestObjectOrder::theFileSizeIsNoColumn()
{
    MetadataEntry entry;
    entry.fileSize = 4'200'000;
    entry.frameType = "LIGHT";
    entry.target = "M 31";
    const QVariantMap map = entry.toVariantMap();
    QCOMPARE(map.value("File Size").toLongLong(), 4'200'000);
    const QStringList columns { "Frame Type", "Target" };
    MetadataTableModel table;
    table.setData({ map }, columns);
    const auto roles = table.roleNames().values();
    QVERIFY(!roles.isEmpty());
    for (const QByteArray &role : roles) QVERIFY2(!role.toLower().contains("size"), role.constData());
}

void TestObjectOrder::aLargeLibraryIsFast()
{
    QVariantList files, targets;
    const auto &entries = m_catalog.entries();
    QVERIFY(entries.size() > 400);
    for (int i = 0; i < 400; ++i) {
        const QString name = entries.at(i * (entries.size() / 400)).name;
        targets << target(name, 125);
        for (int n = 0; n < 125; ++n)
            files << photo(name, QStringLiteral("2026-01-%1 03:%2:00").arg(i % 28 + 1, 2, 10, QLatin1Char('0')).arg(n % 60, 2, 10, QLatin1Char('0')), 4'000'000 + i, "79.08", "34.31");
    }
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    place(order);
    m_gallery.load(files, targets);
    QCOMPARE(order.rowCount(), 400);
    for (const QString &way : { "photos", "space", "tonight", "known", "bright", "newest" }) {
        QElapsedTimer clock;
        clock.start();
        order.setOrder(way);
        names(order);
        const qint64 took = clock.elapsed();
        qInfo("%s: %lld ms", qPrintable(way), took);
        QVERIFY2(took < 1000, qPrintable(way));
    }
}

void TestObjectOrder::changingTheOrderRecalculatesNothing()
{
    loadNames(m_gallery, { "M 8", "M 42", "Jupiter", "Lunar", "HIP 12345" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    place(order);
    everyOrder(order);
    const int runs = order.skyRuns();
    QCOMPARE(runs, 2);
    everyOrder(order);
    order.setOrder("tonight");
    const QStringList before = names(order);
    order.refreshAt(kJanuary + 600000);
    order.refreshAt(kJanuary + 1200000);
    QCOMPARE(names(order), before);
    QCOMPARE(order.skyRuns(), runs);
}

void TestObjectOrder::changingTheOrderReadsNoFile()
{
    if (readsSoFar() < 0) QSKIP("This system does not count reads");
    WebStore store;
    loadNames(m_gallery, { "M 8", "M 42", "Jupiter", "Some comet", "HIP 12345" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    place(order);
    QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat);
    facts(order);
    const int comets = order.cometReads();
    QVERIFY(comets >= 1);
    const qint64 first = readsSoFar();
    const qint64 itself = readsSoFar() - first;
    const qint64 start = readsSoFar();
    everyOrder(order);
    QCOMPARE(readsSoFar() - start, itself);
    QFile seen(QCoreApplication::applicationFilePath());
    QVERIFY(seen.open(QIODevice::ReadOnly) && !seen.read(10).isEmpty());
    QVERIFY(readsSoFar() - start > 2 * itself);
    QCOMPARE(order.cometReads(), comets);
}

void TestObjectOrder::theSkyFollowsPlaceViewAndNight()
{
    loadNames(m_gallery, { "M 8", "M 42" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    int runs = order.skyRuns();
    const auto again = [&] { const bool more = order.skyRuns() > runs; runs = order.skyRuns(); return more; };

    order.setLatitude(-35.2);
    QVERIFY(again());
    order.setOrder("photos");
    order.setLongitude(150.0);
    QVERIFY(!again());
    order.setOrder("tonight");
    QVERIFY(again());
    order.setViewSectors({ true, false, true, true, true, true, true, true });
    order.setViewMinAltitude(30);
    QVERIFY(!again());
    order.setViewFilterEnabled(true);
    QVERIFY(again());
    order.setViewMinAltitude(40);
    QVERIFY(again());
    order.setViewSectors({ true, true, true, true, true, true, true, true });
    QVERIFY(again());
    order.refreshAt(kJanuary + 24 * 3600000LL);
    QVERIFY(again());
    order.refreshAt(kJanuary + 24 * 3600000LL + 60000);
    QVERIFY(!again());
}

void TestObjectOrder::theSkyFollowsTheObjects()
{
    loadNames(m_gallery, { "M 8", "M 42" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    const int runs = order.skyRuns();
    loadNames(m_gallery, { "M 8", "M 42" });
    names(order);
    QCOMPARE(order.skyRuns(), runs);
    loadNames(m_gallery, { "M 8", "M 45", "M 42" });
    QCOMPARE(names(order), QStringList({ "M 45", "M 42", "M 8" }));
    QCOMPARE(order.skyRuns(), runs + 1);

    order.setOrder("space");
    m_gallery.load({ photo("M 8", "2026-01-02 03:00:00", 1000), photo("M 42", "2026-01-01 03:00:00", 5000) }, { target("M 8", 1), target("M 42", 1) });
    QCOMPARE(names(order).constFirst(), QString("M 42"));
    m_gallery.load({ photo("M 8", "2026-01-02 03:00:00", 9000), photo("M 42", "2026-01-01 03:00:00", 5000) }, { target("M 8", 1), target("M 42", 1) });
    QCOMPARE(names(order).constFirst(), QString("M 8"));
}

void TestObjectOrder::laterTonightCountsOnlyWhatIsLeft()
{
    loadNames(m_gallery, { "M 31", "M 13" });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    order.setOrder("tonight");
    place(order);
    QCOMPARE(names(order).constFirst(), QString("M 31"));
    const int runs = order.skyRuns();
    order.refreshAt(utc(2026, 1, 16, 12));
    QCOMPARE(names(order), QStringList({ "M 13", "M 31" }));
    QCOMPARE(facts(order).at(1), QString("Not high enough tonight"));
    QCOMPARE(order.skyRuns(), runs);

    ObjectOrder fresh;
    fresh.setGallery(&m_gallery);
    fresh.setCatalog(&m_catalog);
    fresh.setOrder("tonight");
    fresh.setLatitude(35.2);
    fresh.setLongitude(-111.7);
    fresh.refreshAt(utc(2026, 1, 16, 12));
    QCOMPARE(facts(order), facts(fresh));
}

void TestObjectOrder::aCometIsReadOnce()
{
    WebStore store;
    WebStore::keep(kCometFile, "0002P         2027 02 10.2272  0.338583  0.847330  187.2887  334.0197   11.3479  20261223  14.7  4.0  2P/Encke\n");
    QVERIFY(!MovingObjectsModel::keptComets().isEmpty());
    const QString comet = MovingObjectsModel::keptComets().constFirst().name;
    loadNames(m_gallery, { "HIP 12345", comet });
    ObjectOrder order;
    order.setGallery(&m_gallery);
    order.setCatalog(&m_catalog);
    place(order);
    store.clear();
    QVERIFY(MovingObjectsModel::keptComets().isEmpty());
    order.setOrder("bright");
    QCOMPARE(names(order), QStringList({ comet, "HIP 12345" }));
    QVERIFY(facts(order).constFirst().startsWith("Magnitude"));
    QCOMPARE(order.cometReads(), 1);
}

QTEST_MAIN(TestObjectOrder)
#include "tst_objectorder.moc"
