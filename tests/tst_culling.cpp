#include <QtTest>

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>

#include "fileorganizer.h"
#include "framecullingservice.h"
#include "syntheticfits.h"

class TestCulling : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QStringList m_paths;
    QVariantMap m_places;
    QStringList m_cloudy;
    QStringList m_bright;
    QStringList m_thin;
    QStringList m_poor;

    QString add(double ra, double dec, const std::function<void(SyntheticFits::Frame &)> &change)
    {
        SyntheticFits::Frame f;
        f.noiseSeed = quint32(m_paths.size() + 1);
        change(f);
        const double turned = std::fmod(ra + 360.0, 360.0);
        f.ra = QString::number(turned, 'f', 5);
        f.dec = QString::number(dec, 'f', 5);
        const QString path = m_dir.filePath(QString("photo_%1.fit").arg(m_paths.size(), 3, 10, QChar('0')));
        if (!SyntheticFits::write(path, f)) return {};
        m_paths << path;
        m_places.insert(path, QVariantMap{ { "ra", turned }, { "dec", dec } });
        return path;
    }

    static QString found(const FrameCullingService &service, const QString &path)
    {
        for (const QVariant &v : service.batchResults())
            if (v.toMap().value("path").toString() == path) return v.toMap().value("classification").toString();
        return "missing";
    }

private slots:
    void initTestCase()
    {
        const QList<int> stars{ 80, 60, 40, 28 };
        for (int part = 0; part < 4; ++part) {
            const double ra = -0.75 + part * 0.5;
            for (int i = 0; i < 10; ++i) {
                const bool cloudy = i == 7;
                const bool bright = i >= 8;
                const QString path = add(ra + 0.01 * (i % 3), 10.0 + 0.01 * (i % 4), [&](SyntheticFits::Frame &f) {
                    f.starCount = stars[part];
                    if (cloudy) { f.brightness *= 0.25; f.noise *= 1.6; }
                    if (bright) { f.brightness *= 1.7; f.noise *= 1.7; }
                });
                QVERIFY(!path.isEmpty());
                if (cloudy) m_cloudy << path;
                else if (bright) m_bright << path;
                if (part == 3 && !cloudy) m_poor << path;
            }
        }
        for (int i = 0; i < 4; ++i)
            m_thin << add(1.15 + 0.01 * i, 10.0, [&](SyntheticFits::Frame &f) {
                f.starCount = 28;
                f.brightness *= 0.35;
            });
    }

    void neighboursDecideInAMosaic()
    {
        FrameCullingService service;
        QSignalSpy recommended(&service, &FrameCullingService::controlRecommended);
        service.recommendControlImage(m_paths, m_places);
        QTRY_COMPARE_WITH_TIMEOUT(recommended.size(), 1, 30000);
        QVERIFY(service.controlValid());
        QVERIFY(!m_cloudy.contains(service.controlPath()) && !m_thin.contains(service.controlPath()));

        service.analyzeBatch(m_paths, "balanced", {}, m_places);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        QCOMPARE(service.batchResults().size(), m_paths.size());
        for (const QString &path : m_cloudy) QCOMPARE(found(service, path), "REJECT");
        for (const QString &path : m_bright) QVERIFY2(found(service, path) != "REJECT", qPrintable(path));
        for (const QString &path : m_poor) QVERIFY2(found(service, path) != "REJECT", qPrintable(path));
        const int left = int(std::count_if(m_thin.cbegin(), m_thin.cend(), [&](const QString &p) {
            return found(service, p) == "BORDERLINE" || found(service, p) == "PASS"; }));
        QVERIFY(left >= 3);
        QCOMPARE(service.keptForGapsCount(), 3);
        QCOMPARE(service.passCount() + service.borderlineCount() + service.rejectCount() + service.insufficientCount(),
                 int(m_paths.size()));

        service.analyzeControl(m_paths[0]);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isAnalyzing(), 20000);
        service.analyzeBatch(m_paths, "balanced", {});
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        QCOMPARE(service.keptForGapsCount(), 0);
        QVERIFY(found(service, m_poor.first()) == "REJECT");
        service.clearBatch();
        QCOMPARE(service.keptForGapsCount(), 0);
    }

    void placesOnlyMatterWhereKnown()
    {
        FrameCullingService service;
        QVariantMap some = m_places;
        some.remove(m_paths[0]);
        some.insert(m_paths[1], QVariantMap{ { "ra", "unknown" }, { "dec", QVariant() } });
        service.analyzeControl(m_paths[2]);
        QTRY_VERIFY_WITH_TIMEOUT(service.controlValid(), 20000);
        service.analyzeBatch(m_paths, "balanced", {}, some);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        QCOMPARE(service.batchResults().size(), m_paths.size());
        QCOMPARE(found(service, m_paths[0]), "PASS");
    }

    void stopsAtAnyMoment()
    {
        QRandomGenerator dice(5);
        for (int round = 0; round < 25; ++round) {
            FrameCullingService service;
            QSignalSpy recommended(&service, &FrameCullingService::controlRecommended);
            QSignalSpy stopped(&service, &FrameCullingService::batchStopped);

            service.recommendControlImage(m_paths, m_places);
            QTest::qWait(dice.bounded(60));
            const bool running = service.isRecommending();
            QElapsedTimer clock;
            clock.start();
            service.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(!service.isRecommending(), 5000);
            QVERIFY2(clock.elapsed() < 1500, qPrintable(QString::number(clock.elapsed())));
            if (running) {
                QCOMPARE(recommended.size(), 0);
                QVERIFY(service.controlPath().isEmpty());
                QVERIFY(!service.stoppedNote().isEmpty());
            }

            service.analyzeControl(m_paths[0]);
            QTRY_VERIFY_WITH_TIMEOUT(service.controlValid(), 20000);
            QVERIFY(service.stoppedNote().isEmpty());
            service.analyzeControl(m_paths[1]);
            service.cancel();
            QVERIFY(!service.isAnalyzing());
            QCOMPARE(service.controlPath(), m_paths[0]);
            QTest::qWait(30);
            QCOMPARE(service.controlPath(), m_paths[0]);
            QVERIFY(service.controlValid());

            service.analyzeBatch(m_paths, "balanced", {}, m_places);
            QTest::qWait(dice.bounded(60));
            const bool checking = service.isBatchAnalyzing();
            clock.restart();
            service.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 5000);
            QVERIFY(clock.elapsed() < 1500);
            QCOMPARE(stopped.size(), checking ? 1 : 0);
            if (checking) QVERIFY(service.batchResults().isEmpty() && service.rejectionPaths().isEmpty());

            service.analyzeBatch(m_paths, "balanced", {}, m_places);
            QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
            QCOMPARE(service.batchResults().size(), m_paths.size());
            QVERIFY(service.stoppedNote().isEmpty());
            service.cancel();
            QCOMPARE(service.batchResults().size(), m_paths.size());
        }
    }

    void otherJobsRunMeanwhile()
    {
        const int count = 12 * QThread::idealThreadCount();
        QStringList many;
        SyntheticFits::Frame f;
        f.width = f.height = 1400;
        for (int i = 0; i < 24; ++i) {
            many << m_dir.filePath(QString("big_%1.fit").arg(i));
            f.noiseSeed = quint32(i);
            QVERIFY(SyntheticFits::write(many.last(), f));
        }
        for (int i = 0; many.size() < count; ++i) {
            many << m_dir.filePath(QString("copy_%1.fit").arg(i));
            QVERIFY(QFile::copy(many.at(i % 24), many.last()));
        }
        FrameCullingService service;
        FileOrganizer organizer;
        QSignalSpy marked(&organizer, &FileOrganizer::photosMarked);
        service.recommendControlImage(many);
        organizer.markPhotos({ m_paths[0] }, {});
        QVERIFY(marked.wait(5000));
        QCOMPARE(marked[0][0].toStringList(), QStringList(m_paths[0]));
        QVERIFY(service.isRecommending());
        service.cancel();
        QTRY_VERIFY(!service.isRecommending());
    }

    void measuredPhotosAreRemembered()
    {
        FrameCullingService service;
        service.analyzeControl(m_paths[0]);
        QTRY_VERIFY_WITH_TIMEOUT(service.controlValid(), 20000);
        QElapsedTimer clock;
        clock.start();
        service.analyzeBatch(m_paths, "balanced", {}, m_places);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        const qint64 first = clock.restart();
        service.analyzeBatch(m_paths, "balanced", {}, m_places);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        qInfo() << "first" << first << "ms, again" << clock.elapsed() << "ms";
        QCOMPARE(found(service, m_paths[3]), "PASS");

        SyntheticFits::Frame f;
        f.starCount = 2;
        f.width = 330;
        QVERIFY(SyntheticFits::write(m_paths[3], f));
        service.analyzeBatch(m_paths, "balanced", {}, m_places);
        QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 30000);
        QCOMPARE(found(service, m_paths[3]), "INSUFFICIENT");
    }
};

QTEST_GUILESS_MAIN(TestCulling)
#include "tst_culling.moc"
