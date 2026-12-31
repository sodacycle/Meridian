#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include "fitsscanner.h"
#include "fileorganizer.h"
#include "fitsimageprovider.h"
#include "framecullingservice.h"
#include "stackingservice.h"
#include "weatherservice.h"
#include "metadatamodel.h"
#include "catalogservice.h"
#include "plannerservice.h"
#include "schedulerservice.h"
#include "locationservice.h"
#include "lightpollutionservice.h"
#include "wikiservice.h"
#include "objectpictures.h"
#include "librarypictures.h"
#include "lightcurves.h"
#include "webstore.h"
#include "seestarservice.h"
#include "sirilservice.h"
#include "pictureservice.h"
#include "skyglowservice.h"
#include "photointake.h"
#include "exportservice.h"
#include "sessionstore.h"
#include "appsettings.h"
#include "appearance.h"
#include "bundlepaths.h"
#include "worldclock.h"
#include "language.h"
#include "updateservice.h"
#include "tips.h"

#include <QTimer>
#include <QQmlComponent>
#include <cstdio>
#include <cstring>

static QUrl mainPage()
{
    QDirIterator it(QStringLiteral(":/"), QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (path.endsWith(QStringLiteral("/qml/main.qml"))) return QUrl(QStringLiteral("qrc") + path);
    }
    return {};
}

static int checkItself(int argc, char *argv[])
{
    QApplication app(argc, argv);
    Appearance::apply(false);
    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(":/"));
    engine.addImportPath(QStringLiteral(":/qt/qml"));
    const QQmlComponent page(&engine, mainPage());
    if (!page.isReady()) {
        qCritical("%s", qPrintable(page.errorString()));
        return 1;
    }
    std::puts("Meridian " MERIDIAN_VERSION);
    return 0;
}

int main(int argc, char *argv[])
{
#if defined(__GLIBC__)
    mallopt(M_ARENA_MAX, 2);
#endif
#ifdef Q_OS_WIN
    qunsetenv("TZ");
#endif

    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::puts("Meridian " MERIDIAN_VERSION);
        return 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "--check") == 0) return checkItself(argc, argv);

    QApplication app(argc, argv);
    UpdateService::Relauncher relauncher;
    app.setApplicationName("Meridian");
    app.setApplicationVersion(MERIDIAN_VERSION);
    app.setOrganizationName("Meridian");
    app.setOrganizationDomain("meridian.app");
#ifdef Q_OS_WIN
    QDir::setCurrent(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
#endif

    qRegisterMetaType<WeatherData>();
    qRegisterMetaType<CatalogEntry>();
    qRegisterMetaType<PlannerEntry>();
    qRegisterMetaType<NightTimes>();
    qRegisterMetaType<SkyPath>();

    AppSettings             appSettings;
    Language                language(&appSettings);

    FitsScanner             scanner;
    FileOrganizer           organizer;
    WeatherService          weatherService;
    MetadataTableModel      metadataModel;
    TargetSummaryModel      targetSummaryModel;
    CalibrationSummaryModel calibrationSummaryModel;
    CatalogModel            catalogModel;
    CatalogService          catalogService;
    PlannerService          plannerService(&catalogService);
    SchedulerService        schedulerService;
    LocationService         locationService;
    LightPollutionService   lightPollutionService;
    WebStore                webStore;
    WikiService             wikiService;
    ObjectPictures          objectPictures(&catalogService);
    LibraryPictures         libraryPictures(&objectPictures);
    SeestarService          seestarService;
    PhotoIntake             photoIntake;
    FrameCullingService     frameCullingService;
    StackingService         stackingService;
    SirilService sirilService;
    PictureService pictureService;
    SkyGlowService          skyGlow;
    ExportService           exportService;
    SessionStore            sessionStore;
    WorldClock              worldClock;
    UpdateService           updateService;
    LightCurves             lightCurves;

    Appearance::apply(appSettings.desktopThemeActive());
    Appearance::chooseRenderer();

    sessionStore.open();
    scanner.setSessionStore(&sessionStore);

    QObject::connect(&locationService, &LocationService::locationObtained,
                     &weatherService,  &WeatherService::setLocation);

    QObject::connect(&locationService, &LocationService::locationObtained,
                     &lightPollutionService, &LightPollutionService::setPlace);

    const auto protectTelescope = [&] {
        organizer.setTelescope(seestarService.mountPath());
        photoIntake.setTelescope(seestarService.mountPath());
        stackingService.setTelescope(seestarService.mountPath());
        sirilService.setTelescope(seestarService.mountPath());
        pictureService.setTelescope(seestarService.mountPath());
        skyGlow.setTelescope(seestarService.mountPath());
        lightCurves.setTelescope(seestarService.mountPath());
    };
    QObject::connect(&seestarService, &SeestarService::connectedChanged, &app, protectTelescope);
    protectTelescope();

    const auto shareFolders = [&] { objectPictures.setFolders(scanner.directories()); };
    QObject::connect(&scanner, &FitsScanner::directoriesChanged, &objectPictures, [&] { shareFolders(); objectPictures.lookAgain(); });
    QObject::connect(&scanner, &FitsScanner::scanCompleted, &objectPictures, &ObjectPictures::lookAgain);
    QObject::connect(&stackingService, &StackingService::resultChanged, &objectPictures, &ObjectPictures::lookAgain);
    QObject::connect(&webStore, &WebStore::cleared, &objectPictures, &ObjectPictures::forget);
    QObject::connect(&webStore, &WebStore::cleared, &libraryPictures, &LibraryPictures::forget);
    shareFolders();

    QQmlApplicationEngine engine;

    QObject::connect(&language, &Language::changed, &engine, &QQmlEngine::retranslate);
    QObject::connect(&language, &Language::changed, &locationService, &LocationService::retranslate);
    QObject::connect(&language, &Language::changed, &lightPollutionService, &LightPollutionService::dataChanged);
    QObject::connect(&language, &Language::changed, &frameCullingService, &FrameCullingService::retranslate);
    QObject::connect(&language, &Language::changed, &lightCurves, &LightCurves::retranslate);
    QObject::connect(&language, &Language::changed, &skyGlow, &SkyGlowService::retranslate);
    QObject::connect(&worldClock, &WorldClock::changed, &lightCurves, &LightCurves::retranslate);
    QObject::connect(&scanner, &FitsScanner::measurementFilesChanged, &lightCurves, [&] { lightCurves.setFiles(scanner.measurementFiles()); });

    engine.addImageProvider(QStringLiteral("fitsprovider"), new FitsImageProvider());

    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("scanner",                 &scanner);
    ctx->setContextProperty("organizer",               &organizer);
    ctx->setContextProperty("weatherService",          &weatherService);
    ctx->setContextProperty("metadataModel",           &metadataModel);
    ctx->setContextProperty("targetSummaryModel",      &targetSummaryModel);
    ctx->setContextProperty("calibrationSummaryModel", &calibrationSummaryModel);
    ctx->setContextProperty("catalogModel",            &catalogModel);
    ctx->setContextProperty("catalogService",          &catalogService);
    ctx->setContextProperty("plannerService",          &plannerService);
    ctx->setContextProperty("schedulerService",        &schedulerService);
    ctx->setContextProperty("locationService",         &locationService);
    ctx->setContextProperty("lightPollutionService",   &lightPollutionService);
    ctx->setContextProperty("wikiService",             &wikiService);
    ctx->setContextProperty("webStore",                &webStore);
    ctx->setContextProperty("objectPictures",          &objectPictures);
    ctx->setContextProperty("libraryPictures",         &libraryPictures);
    ctx->setContextProperty("seestarService",          &seestarService);
    ctx->setContextProperty("photoIntake",             &photoIntake);
    ctx->setContextProperty("cullingService",          &frameCullingService);
    ctx->setContextProperty("stackingService",         &stackingService);
    ctx->setContextProperty("sirilService",            &sirilService);
    ctx->setContextProperty("pictureService",          &pictureService);
    ctx->setContextProperty("skyGlow",                 &skyGlow);
    ctx->setContextProperty("exportService",           &exportService);
    ctx->setContextProperty("sessionStore",            &sessionStore);
    ctx->setContextProperty("appSettings",             &appSettings);
    ctx->setContextProperty("worldClock",              &worldClock);
    ctx->setContextProperty("language",                &language);
    ctx->setContextProperty("lightCurves",             &lightCurves);
    updateService.setRelauncher(&relauncher);
    ctx->setContextProperty("updateService",           &updateService);

    static const QStringList columns = {
        "Frame Type", "File", "Target", "Start Time UTC", "End Time UTC",
        "Exposure Time s", "Number of Subs", "Total Exposure Time s",
        "Telescope", "Camera Model", "Sensor Temperature C", "RA", "DEC",
        "Latitude", "Longitude", "Binning", "Filter Used", "Gain",
        "Focal Length mm", "Aperture mm", "Focus Position", "Image Type",
        "Stacking Software", "Rejected"
    };

    auto showTotals = [&](const QVariantList &meta, const QVariantList &targets, const QVariantList &cals)
        {
            targetSummaryModel.setEntries(targets);
            calibrationSummaryModel.setEntries(cals);
            catalogModel.buildFromTargets(targets);
            exportService.setSummary(columns, targets, meta);
        };

    auto onScanData = [&](const QVariantList &meta, const QVariantList &targets, const QVariantList &cals)
        {
            metadataModel.setData(meta, columns);
            showTotals(meta, targets, cals);

            if (!locationService.located())
            for (const QVariant &v : meta) {
                const QVariantMap map = v.toMap();

                const double lat = map.value("Latitude").toString().toDouble();
                const double lon = map.value("Longitude").toString().toDouble();
                if (lat != 0.0 && lon != 0.0) {
                    weatherService.setLocation(lat, lon);
                    break;
                }
            }
        };

    QObject::connect(&scanner, &FitsScanner::scanCompleted,        &app, onScanData);
    QObject::connect(&scanner, &FitsScanner::partialScanCompleted, &app, onScanData);
    QObject::connect(&scanner, &FitsScanner::photosForgotten,      &app, showTotals);

#if defined(__GLIBC__)
    QObject::connect(&scanner, &FitsScanner::scanCompleted, &app, []() { malloc_trim(0); });
#endif

    const QUrl mainQml = mainPage();
    if (mainQml.isEmpty()) {
        qCritical("Could not locate qml/main.qml in the Qt resource system.");
        return -1;
    }

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated,
        &app,
        [&mainQml](QObject *obj, const QUrl &url) {
            if (!obj && url == mainQml)
                QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.addImportPath(QStringLiteral(":/"));
    engine.addImportPath(QStringLiteral(":/qt/qml"));
    Tips tips(&engine, mainQml.resolved(QUrl(QStringLiteral("components/TipBubble.qml"))));
    tips.setOn(appSettings.tooltips());
    QObject::connect(&appSettings, &AppSettings::tooltipsChanged, &tips, [&] { tips.setOn(appSettings.tooltips()); });
    engine.load(mainQml);
    BundlePaths::hideFromOtherPrograms();
    QTimer::singleShot(20000, &updateService, &UpdateService::settle);
    return app.exec();
}
