#include "pathrules.h"
#include "appsettings.h"
#include "catalogservice.h"
#include "exportservice.h"
#include "fileorganizer.h"
#include "fitspixelreader.h"
#include "fitsscanner.h"
#include "framecullingservice.h"
#include "language.h"
#include "lightpollutionservice.h"
#include "locationservice.h"
#include "metadatamodel.h"
#include "photogallerymodel.h"
#include "photointake.h"
#include "plannerservice.h"
#include "schedulerservice.h"
#include "sessionstore.h"
#include "sirilservice.h"
#include "stackingservice.h"
#include "syntheticfits.h"
#include "tonightpicksmodel.h"
#include "weatherservice.h"
#include "wikiservice.h"
#include "worldclock.h"

#include <QFileDialog>
#include <QJsonArray>
#include <QLineEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaProperty>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <functional>

namespace {

QHash<QString, QByteArray> s_pages;
QStringList s_asked;

QString rounds() { return qEnvironmentVariable("MERIDIAN_ROUNDS", "1"); }

}

#ifdef Q_OS_LINUX
#define FAKE_NETWORK
QNetworkReply *QNetworkAccessManager::get(const QNetworkRequest &request)
{
    s_asked << request.url().toString(QUrl::FullyDecoded);
    QNetworkRequest local(QUrl(QStringLiteral("file:///nowhere/at/all")));
    if (s_pages.contains(request.url().host()))
        local.setUrl(QUrl(QStringLiteral("data:application/json;base64,") + QString::fromLatin1(s_pages.value(request.url().host()).toBase64())));
    return createRequest(GetOperation, local);
}
#endif

class TestFeatures : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;
    CatalogService m_catalog;
    std::unique_ptr<AppSettings> m_settings;
    std::unique_ptr<Language> m_language;
    QString m_code;
    int m_round = 0;

    void everyLanguage()
    {
        QTest::addColumn<QString>("code");
        const QString only = qEnvironmentVariable("MERIDIAN_LANGUAGE");
        for (const QString &code : QStringList { "en", "es", "fr", "de", "pt_BR", "it", "ja", "zh_CN" })
            if (only.isEmpty() || only == code) QTest::newRow(qPrintable(code)) << code;
    }

    void repeat(const std::function<void()> &body)
    {
        QFETCH(QString, code);
        m_code = code;
        m_language->setCurrent(code);
        QCOMPARE(m_language->effective(), code);
        const int count = rounds().toInt();
        for (m_round = 0; m_round < count; ++m_round) {
            body();
            if (QTest::currentTestFailed()) { qWarning("failed in round %d", m_round + 1); return; }
        }
        qInfo("%d rounds", count);
    }

    void answerDialog(const QString &path)
    {
        auto *timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [timer, path] {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<QFileDialog *>(w);
                if (!dialog || !dialog->isVisible()) continue;
                timer->stop();
                timer->deleteLater();
                if (path.isEmpty()) { dialog->reject(); return; }
                if (auto *name = dialog->findChild<QLineEdit *>("fileNameEdit")) name->setText(path);
                QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
                return;
            }
        });
        timer->start(5);
    }

    bool translated(const QString &text, const QString &english) const
    {
        if (text.isEmpty() || text.contains("%1") || text.contains("%2")) return false;
        return m_code == "en" ? text == english : text != english;
    }

    static QString text(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(file.readAll()) : QString();
    }

    static void put(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(data);
    }

    QStringList photos(const QString &folder, const QString &object, int count, const std::function<void(int, SyntheticFits::Frame &)> &change = {})
    {
        QStringList paths;
        for (int i = 0; i < count; ++i) {
            SyntheticFits::Frame f;
            f.width = f.height = 160;
            f.starCount = 16;
            f.object = object;
            f.noiseSeed = quint32(1000 + m_round * 50 + i);
            f.shiftX = (i % 3) * 0.7;
            f.dateObs = QStringLiteral("2026-01-%1T04:%2:00.0").arg(10 + i % 2).arg(10 + i);
            if (change) change(i, f);
            paths << QStringLiteral("%1/Light_%2_10.0s_IRCUT_%3.fit").arg(folder, object).arg(i, 4, 10, QChar('0'));
            if (!SyntheticFits::write(paths.last(), f)) return {};
        }
        return paths;
    }

    QString somebody() const
    {
        static const QStringList names { "M 42", "NGC 7000", "IC 434", "Café d'étoiles", "星雲", "M 31" };
        return names.at(m_round % names.size());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        for (const char *name : { "HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME", "TMPDIR" }) {
            const QString folder = m_home.filePath(QString::fromLatin1(name).toLower());
            QDir().mkpath(folder);
            qputenv(name, folder.toUtf8());
        }
        QCoreApplication::setOrganizationName("MeridianFeatureTest");
        QCoreApplication::setApplicationName("MeridianFeatureTest");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_home.path());
        QVERIFY(QSettings().fileName().startsWith(m_home.path()));
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
        m_settings = std::make_unique<AppSettings>();
        m_language = std::make_unique<Language>(m_settings.get(), QStringLiteral(MERIDIAN_QM_DIR));
        if (!m_catalog.ready()) QTRY_VERIFY_WITH_TIMEOUT(m_catalog.ready(), 20000);
    }

    void languages_data() { everyLanguage(); }
    void languages()
    {
        repeat([&] {
            QCOMPARE(m_settings->language(), m_code);
            QCOMPARE(AppSettings().language(), m_code);
            QVERIFY(translated(QCoreApplication::translate("SideMenu", "Settings"), "Settings"));
            QVERIFY(m_language->choices().size() >= 8);
        });
    }

    void settings_data() { everyLanguage(); }
    void settings()
    {
        repeat([&] {
            int tried = 0;
            const QMetaObject *meta = m_settings->metaObject();
            for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
                const QMetaProperty p = meta->property(i);
                if (!p.isWritable() || qstrcmp(p.name(), "language") == 0) continue;
                const QVariant before = p.read(m_settings.get());
                QVariant wanted;
                const QByteArray name = p.name();
                if (p.typeId() == QMetaType::Bool) wanted = !before.toBool();
                else if (name == "cullSensitivity") wanted = before.toString() == "aggressive" ? "conservative" : "aggressive";
                else if (name == "lastScreen") wanted = before.toString() == "best" ? "photos" : "best";
                else if (name == "astroFolder") wanted = m_home.filePath(QString("Fotos %1").arg(before.toString().endsWith('1') ? 2 : 1));
                else if (p.typeId() == QMetaType::Int) wanted = before.toInt() + 1;
                else if (p.typeId() == QMetaType::Double) wanted = before.toDouble() * (m_round % 2 ? 0.5 : 1.25) ;
                else continue;
                QVERIFY2(p.write(m_settings.get(), wanted), p.name());
                const QVariant now = p.read(m_settings.get());
                const AppSettings again;
                QVERIFY2(p.read(&again) == now, qPrintable(QString("%1 kept %2, wanted %3").arg(p.name(), p.read(&again).toString(), now.toString())));
                if (p.typeId() == QMetaType::Bool || p.typeId() == QMetaType::QString) QVERIFY2(now == wanted, p.name());
                p.write(m_settings.get(), before);
                ++tried;
            }
            QVERIFY(tried == 29);
            const bool advanced = m_settings->advanced();
            m_settings->resetViewerDefaults();
            QCOMPARE(m_settings->advanced(), advanced);
            const double lat = -89 + m_round * 8.9, lon = -179 + m_round * 17.9;
            QVERIFY(m_settings->pinLocation(lat, lon));
            QVERIFY(m_settings->locationPinned());
            QCOMPARE(AppSettings().pinnedLatitude(), m_settings->pinnedLatitude());
            QVERIFY(!m_settings->pinLocation(91, 0));
            QVERIFY(!m_settings->pinLocation(0, qQNaN()));
            QCOMPARE(m_settings->pinnedLatitude(), lat);
            m_settings->unpinLocation();
            QVERIFY(!AppSettings().locationPinned());
        });
    }

    void folders_data() { everyLanguage(); }
    void folders()
    {
        repeat([&] {
            QTemporaryDir dir;
            const QString one = dir.filePath("Año 1"), two = dir.filePath("星 2");
            const QStringList files = photos(one + "/" + somebody(), somebody(), 4) + photos(two + "/M 31", "M 31", 3);
            put(two + "/rejected/away.fit", "x");
            put(files[1] + ".mrj", "{}");
            SessionStore store;
            QVERIFY(store.open());
            store.startFresh();
            QVERIFY(!store.hasSession());
            FitsScanner scanner;
            scanner.setSessionStore(&store);
            answerDialog(one);
            QCOMPARE(QDir(scanner.selectDirectory()), QDir(one));
            QVERIFY(translated(scanner.statusText(), "1 folder added. Ready to scan."));
            answerDialog({});
            QVERIFY(scanner.selectDirectory().isEmpty());
            scanner.addDirectory(one);
            scanner.addDirectory(two);
            scanner.addDirectory(dir.filePath("away"));
            QCOMPARE(scanner.directories().size(), 3);
            scanner.removeDirectory(2);
            scanner.removeDirectory(7);
            QCOMPARE(scanner.directories().size(), 2);
            QCOMPARE(scanner.listFitsFiles().size(), 7);
            QCOMPARE(scanner.listFitsInDir(QFileInfo(files[0]).absolutePath()).size(), 4);

            PhotoGalleryModel gallery;
            gallery.setScanner(&scanner);
            QSignalSpy done(&scanner, &FitsScanner::scanCompleted);
            scanner.scanDirectories();
            QVERIFY(!done.isEmpty() || done.wait(20000));
            const QVariantList rows = done[0][0].toList();
            QCOMPARE(rows.size(), 7);
            int rejected = 0;
            for (const QVariant &row : rows) rejected += row.toMap()["Rejected"].toBool();
            QCOMPARE(rejected, 1);
            QCOMPARE(gallery.count(), somebody() == "M 31" ? 1 : 2);
            QVERIFY(gallery.rowOf(somebody()) >= 0);
            QCOMPARE(gallery.get(gallery.rowOf(somebody()))["targetName"].toString(), somebody());
            for (int r = 0; r < gallery.count(); ++r)
                for (int role : gallery.roleNames().keys()) QVERIFY(!gallery.data(gallery.index(r), role).toString().contains("%"));

            QVERIFY(store.hasSession());
            QCOMPARE(store.fileCount(), 7);
            QVERIFY(!store.lastScanText().isEmpty());
            FitsScanner later;
            later.setSessionStore(&store);
            QSignalSpy resumed(&later, &FitsScanner::scanCompleted);
            later.loadSession();
            QVERIFY(!resumed.isEmpty() || resumed.wait(20000));
            QCOMPARE(resumed[0][0].toList().size(), 7);
            QCOMPARE(later.directories().size(), 2);

            QSignalSpy single(&later, &FitsScanner::scanCompleted);
            later.scanDirectory(two);
            QVERIFY(!single.isEmpty() || single.wait(20000));
            later.scanDirectories();
            later.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(!later.isRunning(), 20000);
            later.clearDirectories();
            QVERIFY(later.directories().isEmpty());
            store.startFresh();
            QCOMPARE(store.fileCount(), 0);
        });
    }

    void fileList_data() { everyLanguage(); }
    void fileList()
    {
        repeat([&] {
            const QStringList targets { "M 42", "NGC 7000", "IC 434", "Caldwell 14", "Sh2-155", "Barnard 33", "LDN 1622", "LBN 552", "Abell 39", "PGC 1", "UGC 2", "Comet" };
            const QStringList catalogs { "Messier", "NGC", "IC", "Caldwell", "Sharpless", "Barnard", "LDN", "LBN", "Abell", "PGC", "UGC", "Other" };
            QVariantList rows;
            for (int i = 0; i < 36; ++i)
                rows << QVariantMap { { "Target", targets[i % 12] }, { "Path", QString("/p/%1.fit").arg(i) }, { "File", QString("%1.fit").arg(i) },
                                      { "Frame Type", i % 12 == 11 ? "DARK" : "LIGHT" }, { "Start Time UTC", QString("2026-01-1%1 2%2:00:00").arg(i / 12).arg(3 - i / 12) },
                                      { "Exposure Time s", QString::number(100 - i) }, { "RA", QString::number(i * 1.5) }, { "DEC", QString::number(-i * 0.5) }, { "Rejected", i == 35 } };
            MetadataTableModel model;
            model.setData(rows, { "Target", "File" });
            QCOMPARE(model.totalCount(), 36);
            for (int i = 0; i < 12; ++i) {
                model.filterByCatalog(catalogs[i]);
                QCOMPARE(model.rowCount(), 3);
                for (int r = 0; r < 3; ++r) QCOMPARE(model.data(model.index(r)).toMap()["Target"].toString(), targets[i]);
                model.filterByTarget(targets[i]);
                QCOMPARE(model.rowCount(), 3);
                model.filterByTargetAndDate(targets[i], "2026-01-11");
                QCOMPARE(model.viewPaths(), QStringList(QString("/p/%1.fit").arg(12 + i)));
            }
            model.showAll();
            model.sortByColumn("Exposure Time s", true);
            QCOMPARE(model.viewPaths().first(), QString("/p/35.fit"));
            model.sortByColumn("Exposure Time s", false);
            QCOMPARE(model.viewPaths().first(), QString("/p/0.fit"));
            const QString target = targets[m_round % 11];
            QCOMPARE(model.pathsForTarget(target).size(), 3);
            QCOMPARE(model.calibrationPaths().size(), 2);
            const QVariantList frames = model.framesForTarget(target);
            QCOMPARE(frames.size(), 3);
            QVERIFY(frames[0].toMap()["started"].toString() < frames[2].toMap()["started"].toString());
            QCOMPARE(model.pointingsForPaths({ "/p/4.fit", "/p/none.fit" }).size(), 1);
            QCOMPARE(model.pointingsForPaths({ "/p/4.fit" })["/p/4.fit"].toMap()["ra"].toDouble(), 6.0);
            QCOMPARE(model.allPaths().size(), 36);
            QVERIFY(model.hasPhoto("/p/4.fit") && !model.hasPhoto("/p/none.fit"));
            QCOMPARE(model.targetOf("/p/4.fit"), targets[4]);
            QCOMPARE(model.pathsLike("/p/4.fit"), QStringList("/p/4.fit"));
            QCOMPARE(model.placesLike("/p/4.fit")["/p/4.fit"].toMap()["dec"].toDouble(), -2.0);
            QCOMPARE(model.pathsLike("/p/none.fit"), QStringList());
            QCOMPARE(model.rejectedPaths(), QStringList("/p/35.fit"));
            QCOMPARE(model.objectPlaces().size(), 11);
            QVariantList nights;
            for (int i = 0; i < 4; ++i)
                nights << QVariantMap { { "Path", QString("/n/%1").arg(i) }, { "Target", "M 42" }, { "Frame Type", "LIGHT" }, { "Exposure Time s", i ? 10.0 : 20.0 },
                                        { "Total Exposure Time s", i ? 10.0 : 20.0 }, { "Number of Subs", 1 }, { "Filter Used", i ? "LP" : "Unknown" }, { "Camera Model", "S30" },
                                        { "Telescope", "Unknown" }, { "Start Time UTC", i == 3 ? "2026-01-12 21:00:00" : i == 2 ? "2026-01-12 01:00:00" : "2026-01-11 21:00:00" } };
            MetadataTableModel history;
            QSignalSpy news(&history, &MetadataTableModel::photosChanged);
            history.setData(nights, {});
            QCOMPARE(news.size(), 1);
            QCOMPARE(history.nightTotals().size(), 2);
            const QVariantMap first = history.nightTotals()["2026-01-11"].toMap()["M 42"].toMap();
            QCOMPARE(first["seconds"].toDouble(), 40.0);
            QCOMPARE(first["photos"].toInt(), 3);
            QCOMPARE(first["filters"].toStringList(), QStringList("LP"));
            QCOMPARE(first["telescopes"].toStringList(), QStringList());
            const QVariantMap past = history.historyOf("M 42");
            QCOMPARE(past["lastDate"].toString(), QString("2026-01-12"));
            QCOMPARE(past["lastSeconds"].toDouble(), 10.0);
            QCOMPARE(past["exposures"].toList().size(), 2);
            QVariantList mixed = nights;
            mixed << QVariantMap { { "Path", "/n/dark" }, { "Target", "M 42" }, { "Frame Type", "DARK" }, { "Total Exposure Time s", 60.0 }, { "Start Time UTC", "2026-01-11 22:00:00" } }
                  << QVariantMap { { "Path", "/n/old" }, { "Target", "M 42" }, { "Frame Type", "LIGHT" }, { "Total Exposure Time s", 5.0 }, { "Start Time UTC", "Unknown" } };
            MetadataTableModel both;
            both.setData(mixed, {});
            QCOMPARE(both.nightTotals()["2026-01-11"].toMap()["M 42"].toMap()["photos"].toInt(), 3);
            QCOMPARE(both.historyOf("M 42")["lastDate"].toString(), QString("2026-01-12"));
            const int seenBefore = both.property("revision").toInt();
            both.removeByPaths({ "/n/3", "/n/none" });
            QVERIFY(both.property("revision").toInt() > seenBefore);
            QVERIFY(!both.nightTotals().contains("2026-01-12"));
            both.sortByColumn("Target", true);
            const QStringList level = both.viewPaths();
            both.sortByColumn("Target", false);
            QCOMPARE(both.viewPaths(), level);
            QCOMPARE(history.pathsLike("/n/1").size(), 3);
            history.removeByPath("/n/1");
            QVERIFY(!history.hasPhoto("/n/1") && history.hasPhoto("/n/3"));
            QCOMPARE(history.targetOf("/n/3"), QString("M 42"));
            history.setData(nights, {});
            QCOMPARE(history.totalCount(), 3);
            model.filterByTarget(target);
            model.removeByPath(model.viewPaths().first());
            QCOMPARE(model.rowCount(), 2);
            QCOMPARE(model.totalCount(), 35);
            model.showAll();
            QCOMPARE(model.rowCount(), 35);
            model.clear();
            QCOMPARE(model.totalCount(), 0);
        });
    }

    void fileTools_data() { everyLanguage(); }
    void fileTools()
    {
        repeat([&] {
            QTemporaryDir dir(m_home.filePath("tools-XXXXXX"));
            const QString root = dir.filePath(somebody());
            const QStringList lights = photos(root, somebody(), 3);
            photos(root + "/one", "Stacked_30_M 42", 1);
            QFile::rename(root + "/one/Light_Stacked_30_M 42_10.0s_IRCUT_0000.fit", root + "/one/Stacked_30_M 42_10.0s_IRCUT_1.fit");
            put(root + "/a.jpg", "j"); put(root + "/deep/B.JPEG", "j"); put(root + "/keep.txt", "t");
            QDir().mkpath(root + "/empty/emptier");
            FileOrganizer tools;
            QSignalSpy done(&tools, &FileOrganizer::operationCompleted);
            const auto wait = [&] {
                if (done.isEmpty()) done.wait(20000);
                QVariantMap result = done.isEmpty() ? QVariantMap() : done.takeFirst()[0].toMap();
                [&] { QTRY_VERIFY(!tools.isRunning()); }();
                return result;
            };
            QSignalSpy refused(&tools, &FileOrganizer::operationError);
            tools.setTelescope(root);
            for (const auto tool : { &FileOrganizer::scanJpg, &FileOrganizer::removeJpg, &FileOrganizer::sirilPrep, &FileOrganizer::organizeStacked, &FileOrganizer::removeEmptyFolders })
                for (const QString &folder : { root, root + "/one", dir.path() }) (tools.*tool)({ folder });
            QCOMPARE(refused.size(), 15);
            QVERIFY(translated(refused[0][0].toString(), "Meridian does not change anything on the telescope. Copy your photos to this computer first."));
            QVERIFY(!tools.isRunning() && QFile::exists(root + "/a.jpg") && QFile::exists(root + "/empty/emptier"));
            QVERIFY(!tools.deleteFile(root + "/a.jpg") && tools.rejectFile(root + "/a.jpg").isEmpty());
            tools.writeSidecar(root + "/a.jpg", true);
            QCOMPARE(refused.size(), 17);
            QVERIFY(QFile::exists(root + "/a.jpg") && !QFile::exists(root + "/a.jpg.mrj"));
            const QDir pictures = PathRules::resultHome(root + "/lights/x.fit", root, "M 42");
            QVERIFY(pictures.path().endsWith("/Meridian/M 42") && !PathRules::inside(pictures.path(), root));
            QCOMPARE(PathRules::resultHome(root + "/lights/x.fit", {}, "M 42").path(), root + "/lights");
            tools.setTelescope({});
            tools.scanJpg({ root });
            QVariantMap r = wait();
            QCOMPARE(r["count"].toInt(), 2);
            QVERIFY(translated(r["message"].toString(), "Found 2 JPG file(s)."));
            tools.organizeStacked({ root });
            r = wait();
            QCOMPARE(r["movedCount"].toInt(), 1);
            QVERIFY(translated(r["message"].toString(), "Moved 1 stacked files into Stacked folders."));
            QVERIFY(QFile::exists(root + "/one/Stacked/Stacked_30_M 42_10.0s_IRCUT_1.fit"));
            tools.removeJpg({ root });
            r = wait();
            QCOMPARE(r["deletedCount"].toInt(), 2);
            QVERIFY(!QFile::exists(root + "/a.jpg") && QFile::exists(root + "/keep.txt"));
            tools.removeEmptyFolders({ root });
            wait();
            QVERIFY(!QFile::exists(root + "/empty") && !QFile::exists(root + "/deep") && QFile::exists(root + "/one/Stacked"));
            tools.writeSidecar(lights[0], true);
            QVERIFY(QFile::exists(lights[0] + ".mrj"));
            tools.writeSidecar(lights[0], false);
            QVERIFY(!QFile::exists(lights[0] + ".mrj"));
            const QString away = tools.rejectFile(lights[0]);
            QVERIFY(QFile::exists(away) && !QFile::exists(lights[0]) && away.contains("ejected"));
            QVERIFY(QFile::copy(lights[1], lights[0]));
            const QString second = tools.rejectFile(lights[0]);
            QVERIFY(second != away && QFile::exists(second) && QFile::exists(away));
            QVERIFY(tools.deleteFile(lights[1]));
            QVERIFY(!QFile::exists(lights[1]));
            QVERIFY(!tools.deleteFile(dir.filePath("missing.fit")));
            tools.sirilPrep({ root });
            wait();
            QVERIFY(QFile::exists(root + "/lights/" + QFileInfo(lights[2]).fileName()));
        });
    }

    void exports_data() { everyLanguage(); }
    void exports()
    {
        repeat([&] {
            QTemporaryDir dir;
            ExportService service;
            QVERIFY(!service.hasData());
            const QStringList columns { "Frame Type", "File", "Target", "Rejected" };
            const QString odd = somebody() + ", \"<b>\" & =1";
            service.setSummary(columns, { QVariantMap { { "Target", odd }, { "FITS Count", 12 }, { "Files With Exposure", 11 }, { "Total Integration Time", "00:20:00" }, { "Total Integration Time s", 1200.0 } } });
            QVERIFY(service.hasData());
            const QVariantList rows { QVariantMap { { "Frame Type", "LIGHT" }, { "File", "=evil.fit" }, { "Target", odd }, { "Rejected", true } },
                                      QVariantMap { { "Frame Type", "LIGHT" }, { "File", "b.fit" }, { "Target", odd }, { "Rejected", false } } };
            QSignalSpy finished(&service, &ExportService::exportFinished);
            const QString summary = dir.filePath("Übersicht 総計.csv"), history = dir.filePath("b.csv"), report = dir.filePath("c.html");
            answerDialog(summary);
            QCOMPARE(service.exportTargetSummaryCsv(), summary);
            const QString csv = text(summary);
            QVERIFY(csv.startsWith("Target,FITS Count,Files With Exposure,Total Integration Time\n"));
            QVERIFY(csv.contains("\"" + QString(odd).replace("\"", "\"\"") + "\",12,11,00:20:00"));
            answerDialog(history);
            QCOMPARE(service.exportSessionHistoryCsv(rows), history);
            QCOMPARE(text(history).count('\n'), 3);
            QVERIFY(text(history).contains("'=evil.fit"));
            answerDialog(report);
            QCOMPARE(service.exportReportHtml(rows), report);
            const QString html = text(report);
            QVERIFY(html.contains("&lt;b&gt;") && !html.contains("<b>") && !html.contains("%1"));
            QCOMPARE(html.count("<tr class=\"rejected\">"), 1);
            QVERIFY(html.contains("lang=\"" + QString(m_code == "zh_CN" ? "zh" : m_code == "pt_BR" ? "pt" : m_code)));
            QCOMPARE(html.contains("<th>Camera Model</th>"), m_code == "en");
            QCOMPARE(html.contains("<h2>Session History</h2>"), m_code == "en");
            QCOMPARE(finished.size(), 3);
            answerDialog({});
            QVERIFY(service.exportTargetSummaryCsv().isEmpty());
            QCOMPARE(finished.size(), 3);
        });
    }

    void checkPhotos_data() { everyLanguage(); }
    void checkPhotos()
    {
        repeat([&] {
            QTemporaryDir dir;
            const QStringList paths = photos(dir.filePath("p"), "M 42", 5, [](int i, SyntheticFits::Frame &f) {
                f.starCount = 24;
                if (i == 4) { f.starWidth = 4.2; f.brightness = 2500; f.noise = 60; }
            });
            FrameCullingService service;
            answerDialog(paths[0]);
            QCOMPARE(service.selectControlImage(), paths[0]);
            QSignalSpy analyzed(&service, &FrameCullingService::controlAnalyzed);
            service.analyzeControl(paths[0]);
            QVERIFY(!analyzed.isEmpty() || analyzed.wait(20000));
            QVERIFY(service.controlValid() && !service.controlWasRecommended() && service.controlFwhm() > 1);
            QSignalSpy recommended(&service, &FrameCullingService::controlRecommended);
            service.recommendControlImage(paths);
            QVERIFY(!recommended.isEmpty() || recommended.wait(20000));
            QVERIFY(service.controlWasRecommended() && service.controlPath() != paths[4]);
            for (const QString &level : { "conservative", "balanced", "aggressive", "custom" }) {
                if (level == "custom") service.setCustomThresholds({ { "starPass", 0.9 }, { "starReject", 0.8 } });
                const QVariantList table = service.thresholdTable(level);
                QCOMPARE(table.size(), 5);
                for (const QVariant &row : table) QVERIFY(!row.toMap()["reject"].toString().contains("%1") && !row.toMap()["label"].toString().isEmpty());
                QCOMPARE(table[0].toMap()["label"].toString() == "Star Count", m_code == "en");
                service.analyzeBatch(paths, level, {});
                QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 20000);
                QCOMPARE(service.batchResults().size(), 5);
                QCOMPARE(service.passCount() + service.borderlineCount() + service.rejectCount() + service.insufficientCount(), 5);
                if (service.rejectionPaths().size() > 1)
                    for (const QVariant &v : service.batchResults()) qInfo() << level << v.toMap();
                QCOMPARE(service.rejectionPaths().contains(paths[4]), service.rejectionPaths().size() == 1);
            }
            service.analyzeBatch(paths, "balanced", {});
            QTRY_VERIFY_WITH_TIMEOUT(!service.isBatchAnalyzing(), 20000);
            QCOMPARE(service.rejectionPaths(), QStringList(paths[4]));
            for (const QVariant &reason : service.rejectionReasons()) QVERIFY(!reason.toMap().isEmpty() || !reason.toString().isEmpty());
            service.setFrameDecision(4, "keep");
            QVERIFY(service.rejectionPaths().isEmpty());
            QCOMPARE(service.unrejectionPaths(), QStringList(paths[4]));
            service.setFrameDecision(0, "reject");
            QCOMPARE(service.rejectionPaths(), QStringList(paths[0]));
            QCOMPARE(service.rejectionCount(), 1);
            service.retranslate();
            service.clearBatch();
            QVERIFY(service.batchResults().isEmpty());
        });
    }

    void combine_data() { everyLanguage(); }
    void combine()
    {
        repeat([&] {
            QTemporaryDir dir;
            const QString folder = dir.filePath(somebody());
            const QStringList lights = photos(folder + "/lights", somebody(), 4, [](int, SyntheticFits::Frame &f) { f.bayerPattern = "GRBG"; });
            photos(folder + "/darks", "dark", 3, [](int, SyntheticFits::Frame &f) { f.imageType = "Dark"; f.starCount = 0; f.background = 100; f.noise = 3; f.bayerPattern = "GRBG"; });
            QVERIFY(StackingService::isColour(lights[0]));
            StackingService service;
            answerDialog(folder + "/darks");
            const QStringList chosen = service.selectCalibrationFolder();
            QCOMPARE(chosen.size(), 3);
            QCOMPARE(service.autoMatchCalibration(lights)["darks"].toStringList().size(), 3);
            const QStringList modes { "mono", "color", "colorfull", "r", "g", "b" };
            const QString mode = modes[m_round % modes.size()];
            QVariantMap options;
            if (m_round % 4 == 1) options = { { "drizzle", 1.5 }, { "master", "median" } };
            if (m_round % 4 == 3) options = { { "drizzle", 2 }, { "dropSize", 1.0 } };
            for (const QString &method : { "average", "sigma" }) {
                QSignalSpy done(&service, &StackingService::finished);
                service.integrate(lights, lights[0], somebody(), true, method, mode, true, { { "darks", chosen } }, {}, false, options);
                QVERIFY(service.isStacking());
                if (done.isEmpty()) done.wait(30000);
                QVERIFY2(done.size() == 1 && done[0][0].toBool(), qPrintable(service.lastError()));
                QCOMPARE(service.framesUsed(), 4);
                const FitsColorData out = FitsPixelReader::readColor(service.resultPath(), true, true);
                QVERIFY(out.valid);
                const bool half = mode != "colorfull";
                const double scale = m_round % 4 == 1 ? 1.5 : m_round % 4 == 3 ? 2.0 : 1.0;
                QVERIFY(std::abs(out.width - (half ? 80 : 160) * scale) <= 1 || std::abs(out.width - 160 * scale) <= 1);
                if (!options.isEmpty()) QVERIFY(translated(service.lastWarning().section('\n', 0, 0), "Drizzle works best with 15 or more photos. This one had 4."));
            }
            QSignalSpy failed(&service, &StackingService::finished);
            service.integrate({ dir.filePath("no.fit"), dir.filePath("none.fit") }, dir.filePath("no.fit"), "x", true, "average", "mono", false, {});
            if (failed.isEmpty()) failed.wait(20000);
            QVERIFY(!failed[0][0].toBool() && !service.lastError().isEmpty());
        });
    }

    void copyAndSort_data() { everyLanguage(); }
    void copyAndSort()
    {
        repeat([&] {
            QTemporaryDir dir;
            const QString telescope = dir.filePath("Seestar/MyWorks");
            const QStringList originals = photos(telescope + "/" + somebody() + "_sub", somebody(), 4) + photos(telescope + "/M 81_sub", "M 81", 2);
            for (const QString &p : originals) put(QString(p).replace(".fit", ".jpg"), "\xff\xd8\xff\xd9");
            const QString jpegs = QStringList { "separate", "skip", "keep" }.at(m_round % 3);
            const bool during = m_round % 2;
            const QString mine = PhotoIntake::photosFolderIn(dir.filePath("Fotos"));
            QVERIFY(mine.endsWith("MyWorks"));
            QVERIFY(PhotoIntake::jpegFolderFor(mine).endsWith("MyWorks JPEGs"));
            QCOMPARE(PhotoIntake::folderUrl(mine).toLocalFile(), mine);
            PhotoIntake intake;
            intake.look(telescope, mine);
            QTRY_VERIFY_WITH_TIMEOUT(!intake.looking(), 20000);
            QVERIFY(!intake.found().isEmpty());
            QSignalSpy done(&intake, &PhotoIntake::finished);
            intake.start(telescope, mine, jpegs, true, during);
            QVERIFY(!done.isEmpty() || done.wait(30000));
            const auto count = [](const QString &folder, const QStringList &kinds) {
                int n = 0;
                QDirIterator it(folder, kinds, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) { it.next(); ++n; }
                return n;
            };
            QCOMPARE(count(mine, { "*.fit" }), 6);
            QCOMPARE(count(telescope, { "*.fit" }), 6);
            QCOMPARE(count(telescope, { "*.jpg" }), 6);
            QCOMPARE(count(PhotoIntake::jpegFolderFor(mine), { "*.jpg" }), jpegs == "separate" ? 6 : 0);
            int lights = 0;
            for (const QString &object : QDir(mine).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) lights += QDir(mine + "/" + object + "/lights").entryList({ "*.fit" }).size();
            QCOMPARE(lights, 6);
            intake.start(telescope, mine, jpegs, true, during);
            QVERIFY(done.size() > 1 || done.wait(30000));
            QCOMPARE(count(mine, { "*.fit" }), 6);
            photos(telescope + "/M 13_sub", "M 13", 1);
            QFile fresh(telescope + "/M 13_sub/Light_M 13_10.0s_IRCUT_0000.fit");
            QVERIFY(fresh.open(QIODevice::ReadWrite) && fresh.setFileTime(QDateTime::currentDateTime().addSecs(-600), QFileDevice::FileModificationTime));
            fresh.close();
            intake.keepUp(telescope, mine, during);
            QTRY_VERIFY_WITH_TIMEOUT(!intake.working() && count(mine, { "*.fit" }) == 7, 30000);
            intake.setTelescope(dir.filePath("Seestar"));
            done.clear();
            intake.start({}, telescope, "trash", true);
            QVERIFY(!done.isEmpty() || done.wait(10000));
            QVERIFY(translated(done[0][0].toMap()["problem"].toString(), "Choose a folder on this computer, not on the telescope."));
            QCOMPARE(count(telescope, { "*.jpg" }), 6);
            intake.forget();
            QVERIFY(intake.result().isEmpty());
            QVERIFY(!PhotoIntake::problemWith(dir.filePath("nowhere"), mine).contains("%1"));
        });
    }

    void siril_data() { everyLanguage(); }
    void siril()
    {
#ifndef Q_OS_LINUX
        QSKIP("Needs a shell script in place of Siril");
#endif
        repeat([&] {
            QTemporaryDir dir;
            const QString program = dir.filePath("siril-cli");
            put(program, "#!/bin/sh\necho 'progress: 50.00%'\necho data > \"$2/result.fit\"\nexit 0\n");
            QFile::setPermissions(program, QFile::permissions(program) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
            SirilService service;
            answerDialog(program);
            service.chooseProgram();
            QVERIFY(service.available());
            QCOMPARE(service.program(), program);
            const QStringList lights = photos(dir.filePath(somebody() + "/lights"), somebody(), 4);
            QSignalSpy done(&service, &SirilService::finished);
            service.start(lights, {}, {}, {}, somebody(), m_round % 2);
            QVERIFY(!done.isEmpty() || done.wait(20000));
            QVERIFY2(done[0][0].toBool(), qPrintable(done[0][2].toString()));
            QVERIFY(QFile::exists(service.resultPath()));
            QVERIFY(QDir(dir.filePath(somebody() + "/process")).entryList({ "meridian-*" }, QDir::Dirs).isEmpty());
            done.clear();
            service.start(lights.mid(0, 2), {}, {}, {}, somebody(), true);
            QVERIFY(!done.isEmpty() || done.wait(20000));
            QVERIFY(translated(service.lastError(), "Siril needs at least three photos."));
            put(program, "#!/bin/sh\nsleep 20\n");
            done.clear();
            service.start(lights, {}, {}, {}, somebody(), true);
            QTRY_VERIFY(service.running());
            service.cancel();
            QVERIFY(!done.isEmpty() || done.wait(10000));
            QVERIFY(translated(service.lastError(), "Stopped."));
            for (const QString &p : lights) QVERIFY(QFile::exists(p));
            QVERIFY(!service.setProgram(dir.filePath("none")));
            QSettings().remove("siril/program");
        });
    }

    void planner_data() { everyLanguage(); }
    void planner()
    {
        repeat([&] {
            PlannerService service(&m_catalog);
            const double lat = -59.5 + m_round * 6.0, lon = -168.5 + m_round * 17.0;
            TonightPicksModel picks;
            picks.setCatalog(&m_catalog);
            picks.setLatitude(lat);
            picks.setLongitude(lon);
            picks.setNightOffset(m_round);
            picks.refresh();
            for (int r = 0; r < picks.count(); ++r) {
                for (int role : picks.roleNames().keys()) {
                    const QString shown = picks.data(picks.index(r), role).toString();
                    QVERIFY2(!shown.contains("%1") && !shown.contains("%2"), qPrintable(shown));
                }
                QCOMPARE(picks.rowOf(picks.entryAt(r).name), r);
            }
            QVERIFY(picks.count() > 0 || !picks.getsDark());
            QVERIFY(translated(TonightPicksModel::typeText("Globular Cluster"), "Globular Cluster"));
            QVERIFY(translated(TonightPicksModel::kindTextFor("Planetary Nebula"), "Shell of a dying star"));
            QCOMPARE(TonightPicksModel::typeText("unheard of"), QString("unheard of"));
            QVERIFY(!TonightPicksModel::kindFor("Galaxy").isEmpty());
            const QVariantList stars = m_catalog.brightStars();
            QCOMPARE(stars.size(), 2851);
            for (const QVariant &star : stars) {
                const QVariantList place = star.toList();
                QCOMPARE(place.size(), 3);
                QVERIFY(qAbs(place[0].toDouble()) <= 24 && qAbs(place[1].toDouble()) <= 90);
            }
            QVERIFY(stars.size() > 1000);
        });
    }

    void plan_data() { everyLanguage(); }
    void plan()
    {
        repeat([&] {
            QSettings().remove("");
            m_language->setCurrent(m_code);
            const QString night = QDate(2026, 1, 1).addDays(m_round * 17).toString(Qt::ISODate), object = somebody();
            {
                SchedulerService service;
                QSignalSpy changed(&service, &SchedulerService::scheduleChanged);
                service.toggleObject(night, object);
                service.toggleObject(night, "M 1");
                QVERIFY(service.isScheduled(night, object));
                QCOMPARE(service.countForDate(night), 2);
                service.toggleObject(night, "M 1");
                QCOMPARE(service.objectsForDate(night), QStringList(object));
                const auto at = [&](int minutes) { return service.nightOf(night)["fromMs"].toDouble() + minutes * 60000.0; };
                QVERIFY(service.addTime(night, object, at(60), at(180)) > 0);
                const int second = service.addTime(night, "M 1", at(120), at(240));
                QCOMPARE(service.timesForDate(night)[0].toMap()["clashes"].toStringList(), QStringList("M 1"));
                QVERIFY(service.changeTime(second, at(180), at(300)));
                QVERIFY(service.timesForDate(night)[0].toMap()["clashes"].toStringList().isEmpty());
                QVERIFY(!service.changeTime(second, at(700), at(900)));
                QVERIFY(changed.size() >= 6);
            }
            SchedulerService again;
            QCOMPARE(again.objectsForDate(night), QStringList({ object, "M 1" }));
            QCOMPARE(again.timesForDate(night).size(), 2);
            again.removeTime(again.timesForDate(night)[0].toMap()["id"].toInt());
            again.removeTime(9999);
            QCOMPARE(again.timesForDate(night).size(), 1);
            QVERIFY(!again.isScheduled("2030-01-01", object));
        });
    }

    void clock_data() { everyLanguage(); }
    void clock()
    {
        repeat([&] {
            WorldClock clock;
            const QStringList zones = clock.zones();
            QVERIFY(zones.size() > 300);
            const QString before = clock.choice();
            const double at = QDateTime(QDate(2026, 3, 1), QTime(20, 30), QTimeZone::utc()).toMSecsSinceEpoch();
            for (int i = m_round; i < zones.size(); i += 40) {
                clock.setChoice(zones[i]);
                const QDateTime there = QDateTime::fromMSecsSinceEpoch(qint64(at), QTimeZone(zones[i].toUtf8()));
                if (!there.isValid()) continue;
                QCOMPARE(clock.time(at), QLocale().toString(there.time(), QLocale::ShortFormat));
                QCOMPARE(clock.day(at), there.date().toString(Qt::ISODate));
                QVERIFY(clock.label().startsWith("UTC"));
            }
            QCOMPARE(clock.time(at, true), QString("20:30"));
            clock.setChoice("Etc/UTC");
            QCOMPARE(WorldClock::nightOf("2026-01-11 11:50:00"), QString("2026-01-10"));
            QCOMPARE(WorldClock::nightOf("2026-01-11 12:00:00"), QString("2026-01-11"));
            clock.setChoice("America/Phoenix");
            QCOMPARE(WorldClock::nightOf("2026-01-11 03:00:00"), QString("2026-01-10"));
            QCOMPARE(WorldClock::nightOf("2026-01-11 12:59:59"), QString("2026-01-10"));
            QCOMPARE(WorldClock::nightOf("2026-01-11T20:00:00"), QString("2026-01-11"));
            clock.setChoice("Australia/Sydney");
            QCOMPARE(WorldClock::nightOf("2026-01-11 09:00:00"), QString("2026-01-11"));
            QCOMPARE(WorldClock::nightOf("2026-01-11 18:00:00"), QString("2026-01-11"));
            QVERIFY(WorldClock::nightOf("Unknown").isEmpty());
            clock.setPlace(-33.9, 151.2);
            clock.setChoice(before);
        });
    }

    void internet_data() { everyLanguage(); }
    void internet()
    {
#ifndef FAKE_NETWORK
        QSKIP("Needs the pretend network");
#endif
        repeat([&] {
            s_pages.clear();
            s_asked.clear();
            const double lat = -45.123456 + m_round * 4, lon = 12.987654 + m_round * 7;
            WeatherService weather;
            weather.setLocation(lat, lon);
            QCOMPARE(WeatherService().latitude(), lat);
            QSignalSpy updated(&weather, &WeatherService::weatherUpdated);
            const QString day = QDate::currentDate().toString(Qt::ISODate), next = QDate::currentDate().addDays(1).toString(Qt::ISODate);
            weather.fetchWeather(QDate::currentDate().year(), QDate::currentDate().month());
            QVERIFY(updated.wait(5000));
            QVERIFY(!weather.weatherForDate(day).valid);
            const QJsonObject answer { { "daily", QJsonObject { { "time", QJsonArray { day } }, { "weather_code", QJsonArray { 3 } }, { "sunrise", QJsonArray { day + "T07:11" } }, { "sunset", QJsonArray { day + "T16:42" } } } },
                                       { "hourly", QJsonObject { { "time", QJsonArray { day + "T01:00", day + "T12:00", day + "T22:00", next + "T01:00", next + "T06:00" } }, { "cloud_cover", QJsonArray { 90, 100, 30, 10, 100 } }, { "relative_humidity_2m", QJsonArray { 9, 1, 70, 50, 1 } },
                                                               { "temperature_2m", QJsonArray { 25, 30, 2, -4, 30 } }, { "wind_speed_10m", QJsonArray { 99, 90, 7, 5, 90 } }, { "wind_direction_10m", QJsonArray { 90, 180, 10, 350, 180 } }, { "weather_code", QJsonArray { 95, 95, 3, 61, 95 } } } } };
            s_pages["api.open-meteo.com"] = s_pages["archive-api.open-meteo.com"] = QJsonDocument(answer).toJson();
            updated.clear();
            if (m_round % 2) weather.fetchWeather(QDate::currentDate().year(), QDate::currentDate().month());
            else weather.fetchWeatherForDateRange(day, day);
            QTRY_VERIFY_WITH_TIMEOUT(weather.weatherForDate(day).valid, 5000);
            const WeatherData seen = weather.weatherForDate(day);
            QCOMPARE(seen.avgCloud, 20.0);
            QCOMPARE(seen.nightTemp, -1.0);
            QVERIFY(seen.hasTemp);
            QCOMPARE(weather.sky(seen.weatherCode, seen.avgCloud), QString("rain"));
            QVERIFY(!weather.weatherForDate(next).valid);
            QVERIFY(!weather.weatherForDate(QDate::currentDate().addDays(-1).toString(Qt::ISODate)).valid);
            QCOMPARE(seen.sunset, QString("16:42"));
            QVERIFY(seen.windDir < 0.01 || seen.windDir > 359.99);
            for (const QString &url : std::as_const(s_asked)) QVERIFY2(!url.contains("123456") && !url.contains("987654"), qPrintable(url));
            const bool celsius = weather.isCelsius();
            weather.toggleUnit();
            QCOMPARE(WeatherService().isCelsius(), !celsius);
            weather.toggleUnit();
            const QHash<int, QString> skies { { 45, "fog" }, { 51, "rain" }, { 57, "rain" }, { 61, "rain" }, { 71, "snow" }, { 77, "snow" }, { 80, "rain" }, { 85, "snow" }, { 86, "snow" }, { 95, "storm" }, { 99, "storm" } };
            for (auto it = skies.cbegin(); it != skies.cend(); ++it) for (double cloud : { 0.0, 95.0 }) QCOMPARE(weather.sky(it.key(), cloud), it.value());
            QCOMPARE(weather.sky(0, 5), QString("clear"));
            QCOMPARE(weather.sky(2, 50), QString("partly"));
            QCOMPARE(weather.sky(3, 95), QString("cloud"));
            const auto moon = [&](int year, int month, int day) { return weather.moonAge(QDateTime(QDate(year, month, day), QTime(12, 0), QTimeZone::utc())); };
            QVERIFY(qAbs(moon(2026, 3, 3) - 0.5) < 0.03);
            QVERIFY(qAbs(moon(2026, 8, 28) - 0.5) < 0.03);
            QVERIFY(moon(2026, 8, 12) < 0.03 || moon(2026, 8, 12) > 0.97);
            QVERIFY(moon(1999, 12, 25) >= 0.0);
            weather.setLocation(lat + 1, lon);
            QVERIFY(!weather.weatherForDate(day).valid);
            weather.fetchWeather(QDate::currentDate().year(), QDate::currentDate().month());
            weather.setLocation(lat, lon);
            QTest::qWait(150);
            QVERIFY(!weather.weatherForDate(day).valid);

            LightPollutionService light;
            const int expected = 1 + m_round % 9;
            light.setPlace(lat, lon);
            light.choose(expected);
            QCOMPARE(light.bortleClass(), expected);
            QCOMPARE(light.labels().size(), 9);
            QVERIFY(translated(light.labels().last(), "Centre of a big city"));
            QCOMPARE(light.bortleLabel(), light.labels().at(expected - 1));
            light.choose(0);
            QVERIFY(!light.available());

            LocationService place;
            QVERIFY(translated(place.status(), "Not located"));
            QSignalSpy found(&place, &LocationService::locationObtained);
            QMetaObject::invokeMethod(&place, "onPositioningError", Q_ARG(QGeoPositionInfoSource::Error, QGeoPositionInfoSource::AccessError));
            QTRY_VERIFY(place.failed());
            QVERIFY(translated(place.status(), "Location unavailable"));
            s_pages["ipinfo.io"] = "{\"loc\":\"51.5,-0.12\",\"city\":\"Ville Test\"}";
            QMetaObject::invokeMethod(&place, "onPositioningError", Q_ARG(QGeoPositionInfoSource::Error, QGeoPositionInfoSource::AccessError));
            QVERIFY(found.wait(5000));
            QCOMPARE(found[0][0].toDouble(), 51.5);
            QVERIFY(translated(place.status(), "Located via IP (Ville Test)"));

            WikiService wiki;
            QSignalSpy box(&wiki, &WikiService::infoboxReady), none(&wiki, &WikiService::lookupFailed);
            wiki.lookup("NGC7000");
            QVERIFY(none.wait(5000));
            s_pages["en.wikipedia.org"] = "{\"query\":{\"pages\":{\"1\":{\"title\":\"North America Nebula\",\"extract\":\"" + QByteArray(900, 'x') + "\",\"thumbnail\":{\"source\":\"https://example.org/a.jpg\"}}}}}";
            wiki.lookup("NGC7000");
            QVERIFY(box.wait(5000));
            QCOMPARE(box[0][0].toMap()["extract"].toString().size(), 600);
            QVERIFY(s_asked.last().contains("titles=NGC 7000"));
            s_pages["en.wikipedia.org"] = "{\"query\":{\"pages\":{\"-1\":{\"missing\":\"\"}}}}";
            wiki.lookup("M1");
            QVERIFY(none.wait(5000));
            QVERIFY(translated(none.last()[1].toString(), "No Wikipedia article found"));
            s_pages["en.wikipedia.org"] = "nonsense";
            wiki.lookup("M1");
            QVERIFY(none.wait(5000));
            QVERIFY(!wiki.fullConstellation("UMa").isEmpty() && wiki.fullConstellation("UMa") != "UMa");
            QCOMPARE(wiki.fullConstellation("Xyz"), QString("Xyz"));
        });
    }

    void objectList_data() { everyLanguage(); }
    void objectList()
    {
        PlannerService service(&m_catalog);
        auto *list = qobject_cast<VisibleObjectsModel *>(service.property("objects").value<QObject *>());
        QVERIFY(list);
        repeat([&] {
            QSignalSpy ready(&service, &PlannerService::nightChanged);
            const double lat = -50 + m_round * 5.3;
            service.computeAt(lat, -100 + m_round * 11.0, m_round, QDateTime(QDate(2026, 3, 20), QTime(12, 0), QTimeZone::utc()).toMSecsSinceEpoch());
            QTRY_VERIFY_WITH_TIMEOUT(service.ready() && list->entryCount() > 0, 20000);
            const int all = list->entryCount();
            QVERIFY(all > 1000 && all < 13958);
            int parts = 0;
            for (const QString &kind : { "galaxy", "nebula", "cluster" }) {
                list->setKind(kind);
                QVERIFY(list->entryCount() > 0 && list->entryCount() < all);
                parts += list->entryCount();
                for (int i = 0; i < list->entryCount(); i += 97) QVERIFY(VisibleObjectsModel::isKind(list->entryAt(i).type, kind));
            }
            QVERIFY(parts <= all * 1.1);
            list->setKind("");
            QCOMPARE(list->entryCount(), all);
            list->setAllNightOnly(true);
            for (int i = 0; i < list->entryCount(); i += 53) QVERIFY(list->entryAt(i).allNight);
            list->setAllNightOnly(false);
            list->setFilter("ngc 1");
            QVERIFY(list->entryCount() < all);
            list->setFilter("");
            for (const QString &column : { "Name", "Mag", "Type" }) { list->sortBy(column, true); list->sortBy(column, false); QCOMPARE(list->entryCount(), all); }
            const QString name = list->entryAt(all / 2).name;
            QCOMPARE(list->find(name).name, name);
        });
    }
};

QTEST_MAIN(TestFeatures)
#include "tst_features.moc"
