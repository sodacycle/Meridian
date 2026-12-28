#include "lightcurves.h"
#include "lightcurveview.h"
#include "madeupstars.h"
#include "worldclock.h"

#include <QImage>
#include <QPainter>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

using namespace LightCurve;
using Shape = Verdict::Shape;

static QList<Point> pointsOf(const MadeUpStars::Night &night)
{
    QList<Point> out;
    for (const Row &row : parse(MadeUpStars::file(night)).rows) out << row.point;
    return out;
}

static bool put(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

static void load(LightCurves &curves, const QStringList &files)
{
    QSignalSpy done(&curves, &LightCurves::changed);
    curves.setFiles(files);
    QVERIFY(done.wait(20000));
}

class TestLightCurves : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); QLocale::setDefault(QLocale::c()); }

    void readsASeestarFile()
    {
        const Contents found = parse(MadeUpStars::file({}));
        QCOMPARE(found.kind, Contents::Kind::Log);
        QCOMPARE(found.rows.size(), 720);
        QCOMPARE(found.unusable, 0);
        const Row &first = found.rows.first();
        QCOMPARE(first.name, QStringLiteral("Test Star"));
        QVERIFY(std::abs(first.point.jd - 2461365.375) < 1e-7);
        QVERIFY(std::abs(first.ra - 83.8221) < 1e-6 && std::abs(first.dec + 5.3911) < 1e-6);
        QVERIFY(!first.reference && !first.variable);
        QVERIFY(first.point.signal > 50.0);
    }

    void otherWaysToWriteIt_data()
    {
        QTest::addColumn<QByteArray>("text");
        const QByteArray usual = "Name,RA,DEC,Mag(obs),Mag(err),EXP start(JD),SNR,Is Variable,Type\nRR Lyr,/,/,7.500,0.010,2461365.5,100,true,Reference star\n";
        QTest::newRow("plain") << usual;
        QTest::newRow("quoted") << QByteArray("\"Name\",\"RA\",\"DEC\",\"Mag(obs)\",\"Mag(err)\",\"EXP start(JD)\",\"SNR\",\"Is Variable\",\"Type\"\n\"RR Lyr\",\"/\",\"/\",\"7.500\",\"0.010\",\"2461365.5\",\"100\",\"true\",\"Reference star\"");
        QTest::newRow("mark at the start") << QByteArray("\xef\xbb\xbf") + usual;
        QTest::newRow("Windows lines") << QByteArray(usual).replace("\n", "\r\n");
        QTest::newRow("old Mac lines") << QByteArray(usual).replace("\n", "\r");
        QTest::newRow("semicolons") << QByteArray(usual).replace(",", ";").replace("7.500", "7,500").replace("0.010", "0,010").replace("2461365.5", "2461365,5");
        QTest::newRow("tabs") << QByteArray(usual).replace(",", "\t");
        QTest::newRow("only MJD") << QByteArray(usual).replace("EXP start(JD)", "EXP start(MJD)").replace("2461365.5", "61365.0");
        QTest::newRow("empty lines") << usual + "\n\n";
        const QString wide = QString::fromLatin1(usual);
        QTest::newRow("UTF-16") << QByteArray("\xff\xfe") + QByteArray(reinterpret_cast<const char *>(wide.utf16()), wide.size() * 2);
    }
    void otherWaysToWriteIt()
    {
        QFETCH(QByteArray, text);
        const Contents found = parse(text);
        QCOMPARE(found.kind, Contents::Kind::Log);
        QCOMPARE(found.rows.size(), 1);
        const Row row = found.rows.first();
        QCOMPARE(row.name, QStringLiteral("RR Lyr"));
        QCOMPARE(row.point.magnitude, 7.5);
        QCOMPARE(row.point.error, 0.01);
        QCOMPARE(row.point.jd, 2461365.5);
        QVERIFY(row.variable && row.reference);
        QVERIFY(std::isnan(row.ra));
    }

    void anglesInHours()
    {
        const Contents found = parse("Name,RA,DEC,Mag(obs),EXP start(JD)\nA,05h 35m 17.3s,-05:23:28,8,2461365.5\n");
        QCOMPARE(found.rows.size(), 1);
        QVERIFY(std::abs(found.rows.first().ra - 83.8221) < 0.001);
        QVERIFY(std::abs(found.rows.first().dec + 5.3911) < 0.001);
    }

    void brokenFiles()
    {
        QCOMPARE(parse({}).kind, Contents::Kind::SomethingElse);
        QCOMPARE(parse("Target,FITS Count\nM 42,3\n").kind, Contents::Kind::SomethingElse);
        const QByteArray whole = MadeUpStars::file({});
        for (int cut = 0; cut < 4000; cut += 7) parse(whole.left(cut));
        QCOMPARE(parse(whole.left(whole.size() - 40)).unusable, 1);
        QByteArray noise(200000, '\0');
        std::mt19937 dice(3);
        for (char &c : noise) c = char(dice());
        parse(noise);
        parse(MadeUpStars::heading() + noise);
        const Contents odd = parse("Name,Mag(obs),EXP start(JD)\nA,nan,2461365.5\nA,inf,2461365.5\nA,99,2461365.5\nA,/,2461365.5\nA,8,0\nA,8,/\nA,8,2461365.5\n");
        QCOMPARE(odd.rows.size(), 1);
        QCOMPARE(odd.unusable, 6);
        parse(MadeUpStars::heading() + "\"never closed" + QByteArray(100000, 'x'));
    }

    void wholePhotosAreSetApart()
    {
        QByteArray text = MadeUpStars::heading();
        for (int i = 0; i < 30; ++i) {
            MadeUpStars::Night one;
            one.name = QStringLiteral("Star %1").arg(i);
            one.hours = 0.006;
            text += MadeUpStars::rows(one);
        }
        const Contents found = parse(text);
        QCOMPARE(found.kind, Contents::Kind::WholePhoto);
        QVERIFY(found.rows.isEmpty());
    }

    void weakPoints()
    {
        Point point { 2461365.5, 10.0, 0.02, 50.0 };
        QCOMPARE(weakness(point), Weakness::None);
        point.signal = 9.0;
        QCOMPARE(weakness(point), Weakness::LowSignal);
        point.signal = kUnknown;
        QCOMPARE(weakness(point), Weakness::None);
        point.error = 0.2;
        QCOMPARE(weakness(point), Weakness::LargeError);
        point.error = kUnknown;
        QCOMPARE(weakness(point), Weakness::NothingKnown);
    }

    void averaging()
    {
        QList<Point> points;
        for (int i = 0; i < 30; ++i) points << Point { 2461365.5 + i / 1440.0, i < 10 ? 10.0 : 11.0, 0.01, 100.0 };
        const auto five = averages(points, 5);
        QCOMPARE(five.size(), 6);
        QCOMPARE(five.first().count, 5);
        QCOMPARE(five.first().magnitude, 10.0);
        QCOMPARE(five.last().magnitude, 11.0);
        QVERIFY(averages(points, 0).isEmpty());
        QVERIFY(averages({}, 5).isEmpty());
        QCOMPARE(median({ 3.0, 1.0, 2.0 }), 2.0);
        QCOMPARE(median({ 4.0, 1.0, 2.0, 3.0 }), 2.5);
    }

    void aQuietStarStaysQuiet()
    {
        int wrong = 0;
        for (unsigned seed = 1; seed <= 400; ++seed) {
            MadeUpStars::Night night;
            night.seed = seed;
            night.noise = seed % 4 == 0 ? 0.005 : seed % 4 == 1 ? 0.02 : seed % 4 == 2 ? 0.05 : 0.09;
            night.every = seed % 3 == 0 ? 60.0 : 20.0;
            night.hours = seed % 5 == 0 ? 0.4 : 1.0 + seed % 7;
            if (judge(pointsOf(night)).shape != Shape::Steady) ++wrong;
        }
        QCOMPARE(wrong, 0);
    }

    void changesAreFound_data()
    {
        QTest::addColumn<int>("shape");
        QTest::addColumn<double>("size");
        QTest::newRow("dip") << int(Shape::Dip) << 0.65;
        QTest::newRow("peak") << int(Shape::Peak) << 0.4;
        QTest::newRow("fainter") << int(Shape::Fainter) << 0.5;
        QTest::newRow("brighter") << int(Shape::Brighter) << 0.5;
        QTest::newRow("sawtooth") << int(Shape::UpAndDown) << 0.8;
        QTest::newRow("small dip") << int(Shape::Dip) << 0.12;
    }
    void changesAreFound()
    {
        QFETCH(int, shape);
        QFETCH(double, size);
        QList<double> sizes;
        for (unsigned seed = 1; seed <= 40; ++seed) {
            MadeUpStars::Night night;
            night.seed = seed;
            night.noise = 0.02;
            const Shape wanted = Shape(shape);
            night.level = [wanted, size](double hour) {
                switch (wanted) {
                case Shape::Dip:      return 10.0 + MadeUpStars::dip(hour, 2.0, 1.4, size);
                case Shape::Peak:     return 10.0 - MadeUpStars::dip(hour, 2.0, 1.4, size);
                case Shape::Fainter:  return 10.0 + size * hour / 4.0;
                case Shape::Brighter: return 10.0 - size * hour / 4.0;
                default:              return 10.0 + MadeUpStars::sawtooth(hour, 1.7, size);
                }
            };
            const Verdict verdict = judge(pointsOf(night));
            QCOMPARE(int(verdict.shape), shape);
            QVERIFY2(std::abs(verdict.size - size) < std::max(0.05, size * 0.18), qPrintable(QString::number(verdict.size)));
            sizes << verdict.size;
        }
        const double usual = median(sizes);
        QVERIFY2(std::abs(usual - size) < std::max(0.02, size * (shape == int(Shape::UpAndDown) ? 0.13 : 0.06)), qPrintable(QString::number(usual)));
    }

    void aShortNightCounts()
    {
        for (const double step : { 0.5, -0.5 }) {
            QList<Point> points;
            for (int i = 0; i < 45; ++i) points << Point { 2461365.5 + i / 4320.0, 10.0 + step * (i / 15), 0.02, 60.0 };
            const Verdict verdict = judge(points);
            QCOMPARE(verdict.shape, step > 0 ? Shape::Fainter : Shape::Brighter);
            QVERIFY(std::abs(verdict.size - 1.0) < 0.01);
        }
    }

    void tooLittleSaysSo()
    {
        MadeUpStars::Night night;
        night.hours = 0.1;
        QCOMPARE(judge(pointsOf(night)).shape, Shape::TooFew);
        QCOMPARE(judge({}).shape, Shape::TooFew);
    }

    void aFewBadPointsChangeNothing()
    {
        for (unsigned seed = 1; seed <= 60; ++seed) {
            MadeUpStars::Night night;
            night.seed = seed;
            QList<Point> points = pointsOf(night);
            std::mt19937 dice(seed);
            for (int i = 0; i < 25; ++i) points[dice() % points.size()].magnitude += 1.5;
            QCOMPARE(judge(points).shape, Shape::Steady);
        }
    }

    void nightsAndRepeats()
    {
        QTemporaryDir dir;
        MadeUpStars::Night first;
        first.start = QDateTime(QDate(2026, 11, 20), QTime(22, 0), QTimeZone::utc());
        MadeUpStars::Night second = first;
        second.start = first.start.addDays(1);
        second.seed = 2;
        second.shift = 0.3;
        const QByteArray both = MadeUpStars::file(first) + MadeUpStars::rows(second);
        QVERIFY(put(dir.filePath("Photometry/Test Star.csv"), both));
        QVERIFY(put(dir.filePath("Photometry/Test Star_1.csv"), MadeUpStars::file(first)));
        QVERIFY(put(dir.filePath("other.csv"), "a,b\n1,2\n"));
        QVERIFY(put(dir.filePath("empty.csv"), ""));

        LightCurves curves;
        load(curves, { dir.filePath("Photometry/Test Star.csv"), dir.filePath("Photometry/Test Star_1.csv"), dir.filePath("other.csv"), dir.filePath("empty.csv"), dir.filePath("gone.csv") });
        QVERIFY(curves.hasStars());
        QCOMPARE(curves.stars().size(), 1);
        const QVariantMap star = curves.stars().first().toMap();
        QCOMPARE(star.value("nights").toInt(), 2);
        QCOMPARE(star.value("points").toInt(), 1440);
        QVERIFY(curves.unreadable().isEmpty());
        const QString key = star.value("key").toString();
        QCOMPARE(curves.nights(key).first().toMap().value("date").toString(), QStringLiteral("2026-11-21"));
        QVERIFY(curves.levelsDiffer(key));
        QVERIFY(curves.summary(key, {}).startsWith("No clear change within any of the 2"));
        QVERIFY(curves.summary(key, "2026-11-20").startsWith("No clear change between"));
        QCOMPARE(curves.star(key)->nights.first().points.size(), 720);
        QCOMPARE(curves.summary("nothing", {}), QString());
    }

    void sameNameElsewhereStaysApart()
    {
        QTemporaryDir dir;
        MadeUpStars::Night one, two;
        two.ra = "200.5";
        two.dec = "40.1";
        two.start = one.start.addDays(3);
        QVERIFY(put(dir.filePath("a.csv"), MadeUpStars::file(one)));
        QVERIFY(put(dir.filePath("b.csv"), MadeUpStars::file(two)));
        LightCurves curves;
        load(curves, { dir.filePath("a.csv"), dir.filePath("b.csv") });
        QCOMPARE(curves.stars().size(), 2);
        QCOMPARE(curves.stars().first().toMap().value("name").toString(), QStringLiteral("Test Star (2)"));
    }

    void damagedLogsAreNamed()
    {
        QTemporaryDir dir;
        QVERIFY(put(dir.filePath("bad.csv"), MadeUpStars::heading() + "A,B,C\nD\n"));
        LightCurves curves;
        load(curves, { dir.filePath("bad.csv") });
        QCOMPARE(curves.unreadable(), QStringList { dir.filePath("bad.csv") });
        QVERIFY(!curves.hasStars());
    }

    void aGrownFileIsReadAgain()
    {
        QTemporaryDir dir;
        MadeUpStars::Night night;
        const QString path = dir.filePath("a.csv");
        QVERIFY(put(path, MadeUpStars::file(night)));
        LightCurves curves;
        load(curves, { path });
        night.start = night.start.addDays(1);
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        file.write(MadeUpStars::rows(night));
        file.close();
        load(curves, { path });
        QCOMPARE(curves.stars().first().toMap().value("nights").toInt(), 2);
        load(curves, {});
        QVERIFY(!curves.hasStars());
    }

    void changingFilesWhileReading()
    {
        QTemporaryDir dir;
        QStringList files;
        for (int i = 0; i < 40; ++i) {
            MadeUpStars::Night night;
            night.name = QStringLiteral("Star %1").arg(i);
            files << dir.filePath(QStringLiteral("%1.csv").arg(i));
            QVERIFY(put(files.last(), MadeUpStars::file(night)));
        }
        LightCurves curves;
        for (int i = 0; i < 20; ++i) curves.setFiles(files.mid(i));
        curves.setFiles(files);
        QTRY_VERIFY_WITH_TIMEOUT(!curves.reading(), 30000);
        QCOMPARE(curves.stars().size(), 40);
        { LightCurves gone; gone.setFiles(files); }
    }

    void limitsAndSaving()
    {
        QTemporaryDir dir;
        MadeUpStars::Night night;
        night.name = "\"=1+1, \"\"odd\"\"\"";
        night.cloud = [](double hour) { return MadeUpStars::dip(hour, 2.0, 0.3, 1.0); };
        const QString source = dir.filePath("a.csv");
        { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(MadeUpStars::file(night)); }
        LightCurves curves;
        load(curves, { source });
        QCOMPARE(curves.stars().size(), 1);
        const QString key = curves.stars().first().toMap().value("key").toString();
        const int all = curves.pointCount(key, {}), weak = curves.weakPoints(key, {});
        QCOMPARE(all, 720);
        QVERIFY(weak > 0 && weak < all / 4);
        QCOMPARE(curves.row(key, {}, 0).value("time").toString(), night.start.toLocalTime().toString("HH:mm:ss"));
        QVERIFY(curves.row(key, {}, all).isEmpty());

        const QStringList table = curves.tableText(key, {}).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(table.size(), all + 1);
        QVERIFY2(table.at(1).startsWith("\"'=1+1, \"\"odd\"\"\",2026-11-20 21:00:00,2461365.375000,"), qPrintable(table.at(1)));
        QCOMPARE(table.filter(QRegularExpression(",yes$")).size(), weak);
        const QStringList vstar = curves.vstarText(key, {}).split('\n', Qt::SkipEmptyParts);
        QCOMPARE(vstar.filter(QRegularExpression("^[0-9.]+ [0-9.]+ [0-9.]+$")).size(), all - weak);
        QCOMPARE(vstar.filter(QRegularExpression("^#")).size(), 4);

        curves.setLimits(0.0, 0.0);
        QCOMPARE(curves.weakPoints(key, {}), 0);
        curves.setLimits(1000.0, 0.1);
        QCOMPARE(curves.weakPoints(key, {}), all);
        QVERIFY(curves.summary(key, {}).startsWith("There are too few"));
        curves.setLimits(10.0, 0.1);
        QCOMPARE(curves.weakPoints(key, {}), weak);

        const QString target = dir.filePath("out.csv");
        QVERIFY(curves.write(target, "table", key, {}).startsWith("Saved: "));
        QVERIFY(QFileInfo(target).size() > 10000);
        LightCurves again;
        load(again, { target });
        QVERIFY(!again.hasStars());
        const qint64 before = QFileInfo(source).size();
        QVERIFY(curves.write(source, "table", key, {}).startsWith("That is one"));
        QCOMPARE(QFileInfo(source).size(), before);
        QVERIFY(QDir(dir.path()).mkdir("telescope"));
        curves.setTelescope(dir.filePath("telescope"));
        QVERIFY(curves.write(dir.filePath("telescope/x.csv"), "table", key, {}).startsWith("Nothing can be saved on the telescope"));
        QVERIFY(QDir(dir.filePath("telescope")).isEmpty());
        QVERIFY(curves.write(dir.filePath("none/x.csv"), "table", key, {}).startsWith("It could not"));
    }

    void theGraphIsDrawn()
    {
        QTemporaryDir dir;
        MadeUpStars::Night night;
        night.level = [](double hour) { return 10.0 + MadeUpStars::dip(hour, 2.0, 1.4, 0.65); };
        QVERIFY(put(dir.filePath("a.csv"), MadeUpStars::file(night)));
        LightCurves curves;
        load(curves, { dir.filePath("a.csv") });
        const QString key = curves.stars().first().toMap().value("key").toString();

        LightCurveView view;
        view.setSize({ 700, 400 });
        view.setProperty("curves", QVariant::fromValue(&curves));
        view.setProperty("star", key);
        QImage picture(700, 400, QImage::Format_ARGB32);
        picture.fill(Qt::black);
        QPainter painter(&picture);
        view.paint(&painter);
        painter.end();
        int lit = 0;
        for (int y = 0; y < 400; ++y)
            for (int x = 0; x < 700; ++x) lit += qGray(picture.pixel(x, y)) > 60;
        QVERIFY(lit > 1500);

        const QPointF start = view.placeOf(0, 0), middle = view.placeOf(0, 360), end = view.placeOf(0, 719);
        QVERIFY(start.x() < middle.x() && middle.x() < end.x());
        QVERIFY2(middle.y() > start.y() + 150, "fainter has to be lower");
        view.pointAt(middle.x(), middle.y());
        QCOMPARE(view.pointed().value("time").toString(), curves.timeText(curves.star(key)->points.at(360).jd));
        view.pointAt(-500, -500);
        QVERIFY(view.pointed().isEmpty());
        view.setSize({ 5, 5 });
        view.pointAt(1, 1);
        view.setProperty("star", "gone");
        view.setSize({ 300, 200 });
        QPainter again(&picture);
        view.paint(&again);
    }

    void steps()
    {
        QCOMPARE(LightCurveView::niceStep(1.0, 5), 0.2);
        QCOMPARE(LightCurveView::niceStep(0.12, 4), 0.05);
        QCOMPARE(LightCurveView::niceStep(0.0, 4), 1.0);
    }
};

QTEST_MAIN(TestLightCurves)
#include "tst_lightcurves.moc"
