#pragma once

#include "appsettings.h"
#include "catalogservice.h"
#include "exportservice.h"
#include "fileorganizer.h"
#include "fitsimageprovider.h"
#include "fitsscanner.h"
#include "framecullingservice.h"
#include "language.h"
#include "librarypictures.h"
#include "lightcurves.h"
#include "lightcurveview.h"
#include "lightpollutionservice.h"
#include "locationservice.h"
#include "metadatamodel.h"
#include "movingobjectsmodel.h"
#include "objectpictures.h"
#include "objectorder.h"
#include "photogallerymodel.h"
#include "photointake.h"
#include "pictureservice.h"
#include "plannerservice.h"
#include "schedulerservice.h"
#include "seestarservice.h"
#include "sessionstore.h"
#include "sirilservice.h"
#include "stackingservice.h"
#include "tonightpicksmodel.h"
#include "updateservice.h"
#include "weatherservice.h"
#include "webstore.h"
#include "wikiservice.h"
#include "worldclock.h"

#include <QGuiApplication>
#include <QNetworkProxy>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <functional>
#include <memory>

inline void useMeridianStyle(QQmlEngine &engine)
{
    if (QQuickStyle::name() != QLatin1String("MeridianStyle")) {
        QQuickStyle::setStyle(QStringLiteral("MeridianStyle"));
        QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));
    }
    engine.addImportPath(QStringLiteral(":/"));
    engine.addImportPath(QStringLiteral(":/qt/qml"));
}

struct WiderText
{
    const QFont before = QGuiApplication::font();
    explicit WiderText(int percent)
    {
        QFont wide = before;
        wide.setLetterSpacing(QFont::PercentageSpacing, percent);
        QGuiApplication::setFont(wide);
    }
    ~WiderText() { QGuiApplication::setFont(before); }
};

struct GuidesApp
{
    AppSettings             appSettings;
    Language                language { &appSettings, QStringLiteral(MERIDIAN_QM_DIR) };
    FitsScanner             scanner;
    FileOrganizer           organizer;
    WeatherService          weatherService;
    MetadataTableModel      metadataModel;
    TargetSummaryModel      targetSummaryModel;
    CalibrationSummaryModel calibrationSummaryModel;
    CatalogModel            catalogModel;
    CatalogService          catalogService;
    PlannerService          plannerService { &catalogService };
    SchedulerService        schedulerService;
    LocationService         locationService;
    LightPollutionService   lightPollutionService;
    WebStore                webStore;
    WikiService             wikiService;
    ObjectPictures          objectPictures { &catalogService };
    LibraryPictures         libraryPictures { &objectPictures };
    SeestarService          seestarService;
    PhotoIntake             photoIntake;
    FrameCullingService     cullingService;
    StackingService         stackingService;
    SirilService            sirilService;
    PictureService          pictureService;
    ExportService           exportService;
    SessionStore            sessionStore;
    WorldClock              worldClock;
    UpdateService           updateService;
    LightCurves             lightCurves;
    QQmlApplicationEngine   engine;

    explicit GuidesApp(const QString &telescope = {}, const std::function<void(QQmlApplicationEngine &)> &prepare = {}) : seestarService(telescope)
    {
        QObject::connect(&scanner, &FitsScanner::scanCompleted, &engine, [this](const QVariantList &rows, const QVariantList &targets, const QVariantList &calibration) {
            metadataModel.setData(rows, { "Frame Type", "File", "Target", "Start Time UTC", "Exposure Time s", "Rejected" });
            targetSummaryModel.setEntries(targets);
            calibrationSummaryModel.setEntries(calibration);
            catalogModel.buildFromTargets(targets);
        });
        QObject::connect(&language, &Language::changed, &engine, &QQmlEngine::retranslate);
        useMeridianStyle(engine);
        engine.addImageProvider(QStringLiteral("fitsprovider"), new FitsImageProvider());
        const QList<std::pair<const char *, QObject *>> services {
            { "scanner", &scanner }, { "organizer", &organizer }, { "weatherService", &weatherService }, { "metadataModel", &metadataModel },
            { "targetSummaryModel", &targetSummaryModel }, { "calibrationSummaryModel", &calibrationSummaryModel }, { "catalogModel", &catalogModel },
            { "catalogService", &catalogService }, { "plannerService", &plannerService }, { "schedulerService", &schedulerService },
            { "locationService", &locationService }, { "lightPollutionService", &lightPollutionService }, { "wikiService", &wikiService },
            { "webStore", &webStore }, { "objectPictures", &objectPictures }, { "libraryPictures", &libraryPictures }, { "seestarService", &seestarService },
            { "photoIntake", &photoIntake }, { "cullingService", &cullingService }, { "stackingService", &stackingService }, { "sirilService", &sirilService },
            { "pictureService", &pictureService }, { "exportService", &exportService }, { "sessionStore", &sessionStore }, { "appSettings", &appSettings },
            { "worldClock", &worldClock }, { "language", &language }, { "updateService", &updateService },
            { "lightCurves", &lightCurves } };
        for (const auto &[name, service] : services) engine.rootContext()->setContextProperty(QString::fromLatin1(name), service);
        if (prepare) prepare(engine);
        engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Meridian/qml/main.qml")));
        if (!window()) return;
        window()->showNormal();
        window()->resize(1200, 800);
    }
    QQuickWindow *window() const { return engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().first()); }
};
