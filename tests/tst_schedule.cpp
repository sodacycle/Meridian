#include <QtTest>
#include <QRandomGenerator>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include "catalogservice.h"
#include "plannerservice.h"
#include "schedulerservice.h"
#include "worldclock.h"

namespace {
constexpr double kMinute = 60000.0;
constexpr double kHour = 60 * kMinute;

double moment(const QString &day, const QString &time, const char *zone)
{
    return QDateTime(QDate::fromString(day, Qt::ISODate), QTime::fromString(time, "HH:mm"), QTimeZone(zone)).toMSecsSinceEpoch();
}
QString shown(double ms, const char *zone)
{
    return QDateTime::fromMSecsSinceEpoch(qint64(ms), QTimeZone(zone)).toString("yyyy-MM-dd HH:mm");
}
void oldPlan(const QString &date, const QString &object, int start, int end)
{
    QSettings s;
    s.beginWriteArray("scheduler_blocks");
    s.setArrayIndex(0);
    s.setValue("date", date);
    s.setValue("object", object);
    s.setValue("start", start);
    s.setValue("end", end);
    s.endArray();
}
}

class TestSchedule : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_schedule");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
        QLocale::setDefault(QLocale::c());
    }
    void init() { QSettings().clear(); }

    void toTheMinute()
    {
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        clock.setPlace(52.5, 13.4);
        const QString day = "2026-12-20";
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const double start = moment(day, "17:07", "Europe/Berlin"), end = moment("2026-12-21", "03:41", "Europe/Berlin");
        const int id = plan.addTime(day, "M 42", start, end);
        QVERIFY(id > 0);
        QVERIFY(plan.isScheduled(day, "M 42"));
        QVERIFY(plan.changeTime(id, start + kMinute, end - kMinute));
        SchedulerService again;
        again.setPlace(52.5, 13.4);
        const QVariantMap row = again.timesForDate(day)[0].toMap();
        QCOMPARE(row["startMs"].toDouble(), start + kMinute);
        QCOMPARE(row["endMs"].toDouble(), end - kMinute);
        QVERIFY(!row["trimmed"].toBool());
        QVERIFY(again.timesForDate("2026-12-19").isEmpty());
        QVERIFY(again.timesForDate("2026-12-21").isEmpty());
        again.toggleObject(day, "M 42");
        QVERIFY(again.timesForDate(day).isEmpty());
        QVERIFY(SchedulerService().timesForDate(day).isEmpty());
    }

    void inOrder()
    {
        WorldClock clock;
        clock.setChoice("Etc/UTC");
        SchedulerService plan;
        plan.setPlace(51.5, 0.1);
        const QString day = "2026-01-10";
        const double from = plan.nightOf(day)["fromMs"].toDouble();
        plan.addTime(day, "C", from + 5 * kHour, from + 6 * kHour);
        plan.addTime(day, "A", from, from + kHour);
        plan.addTime(day, "B", from + kHour, from + 2 * kHour);
        QStringList names;
        for (const QVariant &row : plan.timesForDate(day)) names << row.toMap()["object"].toString();
        QCOMPARE(names, QStringList({ "A", "B", "C" }));
        const QVariantMap free = plan.suggest(day, 0, 0);
        QCOMPARE(free["startMs"].toDouble(), from + 2 * kHour);
        QCOMPARE(free["endMs"].toDouble(), from + 3 * kHour);
    }

    void neverInDaylight()
    {
        QRandomGenerator rng(20261223);
        WorldClock clock;
        int closed = 0, dark = 0, refused = 0;
        for (int i = 0; i < 1500; ++i) {
            const bool saves = i % 25 == 0;
            if (saves) QSettings().clear();
            const double lat = i % 5 == 0 ? 90 - rng.generateDouble() * 24 : -89 + rng.generateDouble() * 178;
            const double lon = -180 + rng.generateDouble() * 360;
            clock.setPlace(lat, lon);
            SchedulerService plan;
            plan.setPlace(lat, lon);
            const QString day = QDate(2026, 1, 1).addDays(rng.bounded(730)).toString(Qt::ISODate);
            const QVariantMap night = plan.nightOf(day);
            const double from = night["fromMs"].toDouble(), until = night["untilMs"].toDouble();
            if (!night["open"].toBool()) {
                ++closed;
                QCOMPARE(plan.addTime(day, "M 1", moment(day, "23:00", "UTC"), moment(day, "23:30", "UTC")), 0);
                QCOMPARE(plan.check(day, 1, 2)["reason"].toString(), QString("noNight"));
                QVERIFY(!plan.suggest(day, 0, 0)["ok"].toBool());
                continue;
            }
            if (night["allDark"].toBool()) ++dark;
            QCOMPARE(clock.day((from + until) / 2 - 6 * kHour), day);
            for (double ms = from; ms <= until; ms += 10 * kMinute)
                QVERIFY(PlannerService::sunAltitude(qint64(ms), lat, lon) < -0.6);
            QVERIFY(!plan.addTime(day, "M 1", from - kMinute, until));
            QVERIFY(!plan.addTime(day, "M 1", from, until + kMinute));
            const int id = saves ? plan.addTime(day, "M 1", from, until) : 0;
            QCOMPARE(id > 0, saves);
            for (int k = 0; k < 20; ++k) {
                const double a = from - 6 * kHour + rng.bounded(1440 + 720) * kMinute, b = a + (rng.bounded(600) - 60) * kMinute;
                const QVariantMap answer = plan.check(day, a, b);
                const bool fine = a >= from && b <= until && b > a;
                QCOMPARE(answer["ok"].toBool(), fine);
                if (saves) QCOMPARE(plan.changeTime(id, a, b), fine);
                if (fine) continue;
                ++refused;
                QVERIFY(plan.check(day, answer["startMs"].toDouble(), answer["endMs"].toDouble())["ok"].toBool());
                if (saves) QVERIFY(plan.changeTime(id, answer["startMs"].toDouble(), answer["endMs"].toDouble()));
            }
            const QVariantMap slot = plan.suggest(day, 0, 0);
            QVERIFY(plan.check(day, slot["startMs"].toDouble(), slot["endMs"].toDouble())["ok"].toBool());
        }
        QVERIFY2(closed > 30 && dark > 30 && refused > 1000, qPrintable(QString("%1 %2 %3").arg(closed).arg(dark).arg(refused)));
    }

    void reasons()
    {
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const QString day = "2026-06-10";
        const QVariantMap night = plan.nightOf(day);
        const double from = night["fromMs"].toDouble(), until = night["untilMs"].toDouble();
        QVariantMap answer = plan.check(day, from - 30 * kMinute, from + kHour);
        QCOMPARE(answer["reason"].toString(), QString("early"));
        QCOMPARE(answer["startMs"].toDouble(), from);
        QCOMPARE(answer["endMs"].toDouble(), from + kHour);
        answer = plan.check(day, until - kHour, until + kHour);
        QCOMPARE(answer["reason"].toString(), QString("late"));
        QCOMPARE(answer["startMs"].toDouble(), until - kHour);
        QCOMPARE(answer["endMs"].toDouble(), until);
        answer = plan.check(day, from - 5 * kHour, from - 3 * kHour);
        QCOMPARE(answer["startMs"].toDouble(), from);
        QCOMPARE(answer["endMs"].toDouble(), from + 2 * kHour);
        answer = plan.check(day, from + kHour, from - 6 * kHour);
        QCOMPARE(answer["reason"].toString(), QString("early"));
        QCOMPARE(answer["startMs"].toDouble(), from + kHour);
        QCOMPARE(answer["endMs"].toDouble(), from + 2 * kHour);
        answer = plan.check(day, from + kHour, from + kHour);
        QCOMPARE(answer["reason"].toString(), QString("order"));
        QCOMPARE(answer["startMs"].toDouble(), from + kHour);
    }

    void farNorthAndSouth()
    {
        WorldClock clock;
        clock.setChoice("Europe/Oslo");
        SchedulerService plan;
        plan.setPlace(69.65, 18.96);
        QVERIFY(!plan.nightOf("2026-06-21")["open"].toBool());
        const QVariantMap winter = plan.nightOf("2026-12-21");
        QVERIFY(winter["open"].toBool() && winter["allDark"].toBool());
        QVERIFY(plan.addTime("2026-12-21", "M 31", moment("2026-12-21", "12:30", "Europe/Oslo"), moment("2026-12-22", "11:00", "Europe/Oslo")) > 0);
        clock.setChoice("Australia/Sydney");
        plan.setPlace(-33.87, 151.21);
        const auto hours = [&](const char *day) { const QVariantMap n = plan.nightOf(day); return (n["untilMs"].toDouble() - n["fromMs"].toDouble()) / kHour; };
        QVERIFY(hours("2026-06-21") > 13.8 && hours("2026-12-21") < 9.8);
        QCOMPARE(shown(plan.nightOf("2026-06-21")["fromMs"].toDouble(), "Australia/Sydney").left(12), QString("2026-06-21 1"));
        QCOMPARE(shown(plan.nightOf("2026-06-21")["untilMs"].toDouble(), "Australia/Sydney").left(13), QString("2026-06-22 07"));
    }

    void clocksChange()
    {
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const QString autumn = "2026-10-24", spring = "2027-03-27";
        QVERIFY(plan.nightOf(autumn)["clockChange"].toBool());
        QVERIFY(!plan.nightOf("2026-10-25")["clockChange"].toBool());
        const double first = QDateTime(QDate(2026, 10, 25), QTime(0, 30), QTimeZone::utc()).toMSecsSinceEpoch();
        QCOMPARE(shown(first, "Europe/Berlin"), QString("2026-10-25 02:30"));
        QCOMPARE(shown(first + kHour, "Europe/Berlin"), QString("2026-10-25 02:30"));
        QCOMPARE(plan.read(autumn, "02:30", first - kMinute)["ms"].toDouble(), first);
        QCOMPARE(plan.read(autumn, "02:30", first + kHour + kMinute)["ms"].toDouble(), first + kHour);
        const int id = plan.addTime(autumn, "M 31", first, first + kHour);
        QVERIFY(id > 0);
        SchedulerService again;
        again.setPlace(52.5, 13.4);
        QCOMPARE(again.timesForDate(autumn)[0].toMap()["endMs"].toDouble(), first + kHour);
        const QVariantMap gone = plan.read(spring, "02:30", moment(spring, "23:00", "Europe/Berlin"));
        QCOMPARE(gone["reason"].toString(), QString("skipped"));
        QCOMPARE(shown(gone["ms"].toDouble(), "Europe/Berlin"), QString("2027-03-28 03:00"));
        QCOMPARE(shown(plan.read(spring, "03:30", 0)["ms"].toDouble(), "Europe/Berlin"), QString("2027-03-28 03:30"));
    }

    void typing_data()
    {
        QTest::addColumn<QString>("locale");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("wanted");
        QTest::newRow("plain") << "de" << "21:37" << "2026-12-20 21:37";
        QTest::newRow("short") << "de" << "3:05" << "2026-12-21 03:05";
        QTest::newRow("dot") << "fi" << "21.37" << "2026-12-20 21:37";
        QTest::newRow("joined") << "de" << " 2137 " << "2026-12-20 21:37";
        QTest::newRow("three") << "de" << "305" << "2026-12-21 03:05";
        QTest::newRow("french") << "fr" << "21h37" << "2026-12-20 21:37";
        QTest::newRow("midnight") << "de" << "0:00" << "2026-12-21 00:00";
        QTest::newRow("twentyfour") << "de" << "24:00" << "2026-12-21 00:00";
        QTest::newRow("daytime") << "de" << "14:00" << "2026-12-20 14:00";
        QTest::newRow("pm") << "en_US" << "9:37 PM" << "2026-12-20 21:37";
        QTest::newRow("am") << "en_US" << "3:05 am" << "2026-12-21 03:05";
        QTest::newRow("noon to one") << "en_US" << "12:20 AM" << "2026-12-21 00:20";
        QTest::newRow("dotted") << "en_US" << "9:37 p.m." << "2026-12-20 21:37";
        QTest::newRow("letter") << "en_US" << "9:37p" << "2026-12-20 21:37";
        QTest::newRow("no half given") << "en_US" << "11:30" << "2026-12-20 23:30";
        QTest::newRow("empty") << "de" << "" << "";
        QTest::newRow("words") << "de" << "late" << "";
        QTest::newRow("too much") << "de" << "25:00" << "";
        QTest::newRow("minutes") << "de" << "21:75" << "";
        QTest::newRow("long") << "de" << "21:375" << "";
        QTest::newRow("long joined") << "de" << "21375" << "";
    }
    void typing()
    {
        QFETCH(QString, locale);
        QFETCH(QString, text);
        QFETCH(QString, wanted);
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        QLocale::setDefault(QLocale(locale));
        const QVariantMap answer = plan.read("2026-12-20", text, moment("2026-12-20", "22:00", "Europe/Berlin"));
        QLocale::setDefault(QLocale::c());
        QCOMPARE(answer["ok"].toBool(), !wanted.isEmpty());
        if (!wanted.isEmpty()) QCOMPARE(shown(answer["ms"].toDouble(), "Europe/Berlin"), wanted);
    }

    void readsWhatItShows()
    {
        WorldClock clock;
        clock.setChoice("America/New_York");
        SchedulerService plan;
        plan.setPlace(40.7, -74.0);
        for (const char *name : { "en_US", "en_GB", "de_DE", "es_ES", "fr_FR", "it_IT", "ja_JP", "pt_BR", "zh_CN", "ko_KR", "ar_EG", "hi_IN", "fi_FI", "da_DK" }) {
            QLocale::setDefault(QLocale(QString(name)));
            for (const char *day : { "2026-12-20", "2026-06-20", "2026-10-31", "2027-03-13" }) {
                const QVariantMap night = plan.nightOf(day);
                for (double ms = night["fromMs"].toDouble(); ms <= night["untilMs"].toDouble(); ms += 17 * kMinute) {
                    const QVariantMap local = plan.read(day, clock.time(ms), ms), utc = plan.read(day, clock.time(ms, true), ms, true);
                    if (local["ms"].toDouble() != ms || utc["ms"].toDouble() != ms) {
                        const QString what = QString("%1 %2 '%3' '%4'").arg(name, day, clock.time(ms), clock.time(ms, true));
                        QLocale::setDefault(QLocale::c());
                        QFAIL(qPrintable(what));
                    }
                }
            }
        }
        QLocale::setDefault(QLocale::c());
    }

    void oldPlansStay()
    {
        const QString day = "2026-06-10";
        oldPlan(day, "M 13", 0, 720);
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const QVariantMap night = plan.nightOf(day), row = plan.timesForDate(day)[0].toMap();
        QVERIFY(row["trimmed"].toBool());
        QCOMPARE(row["startMs"].toDouble(), night["fromMs"].toDouble());
        QCOMPARE(row["endMs"].toDouble(), night["untilMs"].toDouble());
        QCOMPARE(shown(row["savedStartMs"].toDouble(), "Europe/Berlin"), day + " 18:00");
        plan.toggleObject("2026-06-11", "M 3");
        SchedulerService again;
        again.setPlace(52.5, 13.4);
        QCOMPARE(shown(again.timesForDate(day)[0].toMap()["savedStartMs"].toDouble(), "Europe/Berlin"), day + " 18:00");
        QCOMPARE(again.plannedForDate(day), QStringList("M 13"));
        QVERIFY(again.objectsForDate(day).isEmpty());
        QVERIFY(again.changeTime(row["id"].toInt(), night["fromMs"].toDouble() + kMinute, night["untilMs"].toDouble()));
        QVERIFY(!again.timesForDate(day)[0].toMap()["trimmed"].toBool());
    }

    void oldPlanAcrossTheClockChange()
    {
        oldPlan("2026-10-24", "M 13", 120, 570);
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const QVariantMap row = plan.timesForDate("2026-10-24")[0].toMap();
        QCOMPARE(shown(row["startMs"].toDouble(), "Europe/Berlin"), QString("2026-10-24 20:00"));
        QCOMPARE(shown(row["endMs"].toDouble(), "Europe/Berlin"), QString("2026-10-25 03:30"));
    }

    void oldPlanWhollyInDaylight()
    {
        oldPlan("2026-06-10", "M 13", 0, 60);
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const QVariantMap row = plan.timesForDate("2026-06-10")[0].toMap();
        QVERIFY(row["outside"].toBool());
        plan.setPlace(80, 13.4);
        QVERIFY(plan.timesForDate("2026-06-10")[0].toMap()["outside"].toBool());
        QVERIFY(!plan.changeTime(row["id"].toInt(), row["startMs"].toDouble(), row["endMs"].toDouble()));
    }

    void anotherClockKeepsTheMoment()
    {
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        plan.setPlace(52.5, 13.4);
        const double start = moment("2026-12-20", "20:11", "Europe/Berlin");
        QVERIFY(plan.addTime("2026-12-20", "M 1", start, start + kHour) > 0);
        clock.setChoice("America/New_York");
        int seen = 0;
        for (const char *day : { "2026-12-19", "2026-12-20", "2026-12-21" })
            for (const QVariant &row : plan.timesForDate(day)) {
                ++seen;
                QCOMPARE(row.toMap()["startMs"].toDouble(), start);
                QVERIFY(!row.toMap()["trimmed"].toBool() && !row.toMap()["outside"].toBool());
            }
        QCOMPARE(seen, 1);
    }

    void everydayNames()
    {
        SchedulerService plan;
        QCOMPARE(plan.titleOf("NGC1976"), QString("NGC1976"));
        CatalogService catalog;
        QSignalSpy named(&plan, &SchedulerService::namesChanged);
        plan.setCatalog(&catalog);
        QTRY_VERIFY_WITH_TIMEOUT(catalog.ready(), 20000);
        QVERIFY(!named.isEmpty());
        QCOMPARE(plan.titleOf("NGC1976"), QString("Great Orion Nebula"));
        QCOMPARE(plan.catalogNameOf("NGC1976"), QString("NGC1976"));
        QCOMPARE(plan.titleOf("M 42"), QString("Great Orion Nebula"));
        QCOMPARE(plan.titleOf("NGC1"), QString("NGC1"));
        QVERIFY(plan.catalogNameOf("NGC1").isEmpty());
        for (const char *own : { "Jupiter", "Moon", "C/2023 A3 (Tsuchinshan-ATLAS)" }) {
            QCOMPARE(plan.titleOf(own), QString(own));
            QVERIFY(plan.catalogNameOf(own).isEmpty());
        }
        const QString day = "2026-12-20";
        plan.toggleObject(day, "NGC1976");
        QCOMPARE(SchedulerService().objectsForDate(day), QStringList("NGC1976"));
    }

    void withoutAPlace()
    {
        WorldClock clock;
        clock.setChoice("Europe/Berlin");
        SchedulerService plan;
        const QVariantMap night = plan.nightOf("2026-12-20");
        QVERIFY(night["open"].toBool() && !night["placed"].toBool());
        QCOMPARE(shown(night["fromMs"].toDouble(), "Europe/Berlin"), QString("2026-12-20 18:00"));
        QCOMPARE(shown(night["untilMs"].toDouble(), "Europe/Berlin"), QString("2026-12-21 06:00"));
        QVERIFY(!plan.nightOf("nonsense")["open"].toBool());
        QCOMPARE(plan.addTime("nonsense", "M 1", 1, 2), 0);
    }
};

QTEST_GUILESS_MAIN(TestSchedule)
#include "tst_schedule.moc"
