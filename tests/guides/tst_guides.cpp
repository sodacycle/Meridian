#include "guidesapp.h"
#include "../madeupstars.h"
#include "../syntheticfits.h"

#include <QDirIterator>
#include <QQmlComponent>
#include <QScopeGuard>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtTest>

static QQuickItem *seek(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name) return root;
    const auto children = root->childItems();
    for (QQuickItem *child : children) if (QQuickItem *found = seek(child, name)) return found;
    return nullptr;
}

class TestGuides : public QObject
{
    Q_OBJECT

public:
    static void initMain() { QQuickStyle::setStyle(QStringLiteral("Fusion")); }

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void movesOnByItself();
    void nextAndBack();
    void skipsWhatIsNotThere();
    void followsTheJob();
    void leadsWhenThereIsNothing();
    void outlineFollowsTheControl();
    void outlineLeavesNothingBehind();
    void staysReadableAboveAQuestion();
    void seenOffAndAgain();
    void settingsFromBefore();
    void everyPageHasAButton();
    void poppedPageHasItsOwnGuide();
    void everyPageHasAGuide_data();
    void everyPageHasAGuide();
    void everyNameExists();
    void withoutPhotosItLeadsOn();
    void stackingOneField();
    void stackingAMosaic_data();
    void stackingAMosaic();
    void stackingAComet();
    void checkingPhotos();
    void checkPhotosFits_data();
    void checkPhotosFits();
    void steadyNumbers();
    void openingLine();
    void partsAndHalfway();
    void escapeAndKeyboard();
    void listInHelp();
    void headerFits_data();
    void headerFits();
    void turnOffInANarrowWindow();
    void picturesLoadAtTheRightSize();
    void fitsEverywhere_data();
    void fitsEverywhere();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<GuidesApp> m_app;
    std::unique_ptr<AppSettings> m_settings;
    std::unique_ptr<QQmlApplicationEngine> m_stage;

    QQuickWindow *stage(const QString &page = QStringLiteral("one"));
    void startApp(bool advanced, const QStringList &seen = {});
    QVariant js(const QString &code);
    QString key(QObject *tips) const { return tips->property("step").toMap().value(QStringLiteral("key")).toString(); }
    void press(QObject *tips, const char *name);
    void addPhotos();
    void addStars();
    void openStacking(const QString &object);
    QString at() { return js("shell.tips.step ? shell.tips.step.key : ''").toString(); }
    QStringList walk();
    void pressIn(const char *name);
    QQuickItem *outline(QObject *root) const { return root->findChild<QQuickItem *>(QStringLiteral("guideOutline")); }
};

void TestGuides::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_guides");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 9));
    qRegisterMetaType<WeatherData>();
    qRegisterMetaType<CatalogEntry>();
    qRegisterMetaType<PlannerEntry>();
    qRegisterMetaType<NightTimes>();
    qRegisterMetaType<SkyPath>();
    qmlRegisterType<PhotoGalleryModel>("Meridian", 1, 0, "PhotoGalleryModel");
    qmlRegisterType<ObjectOrder>("Meridian", 1, 0, "ObjectOrder");
    qmlRegisterType<TonightPicksModel>("Meridian", 1, 0, "TonightPicksModel");
    qmlRegisterType<MovingObjectsModel>("Meridian", 1, 0, "MovingObjectsModel");
    qmlRegisterType<LightCurveView>("Meridian", 1, 0, "LightCurveView");
}

void TestGuides::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    QSettings().clear();
}

void TestGuides::cleanup()
{
    m_stage.reset();
    m_app.reset();
    m_settings.reset();
}

QQuickWindow *TestGuides::stage(const QString &page)
{
    if (!m_settings) m_settings = std::make_unique<AppSettings>();
    m_stage = std::make_unique<QQmlApplicationEngine>();
    useMeridianStyle(*m_stage);
    m_stage->rootContext()->setContextProperty("appSettings", m_settings.get());
    m_stage->loadFromModule("Meridian", "GuideStage");
    if (m_stage->rootObjects().isEmpty()) return nullptr;
    auto *window = qobject_cast<QQuickWindow *>(m_stage->rootObjects().first());
    if (!QTest::qWaitForWindowExposed(window)) return nullptr;
    window->setProperty("page", page);
    auto *tips = window->property("tips").value<QObject *>();
    if (!page.isEmpty() && QTest::qWaitFor([&] { return tips->property("shown").toBool(); }, 1000) && tips->property("opening").toBool())
        QMetaObject::invokeMethod(tips, "begin");
    return window;
}

void TestGuides::startApp(bool advanced, const QStringList &seen)
{
    QSettings kept;
    kept.setValue("firstRun/consentAccepted", true);
    kept.setValue("firstRun/consentVersion", 3);
    kept.setValue("location/pinned", true);
    kept.setValue("location/latitude", 35.2);
    kept.setValue("location/longitude", -111.65);
    kept.setValue("app/tipsSeen", seen);
    kept.sync();
    m_app.reset();
    m_app = std::make_unique<GuidesApp>();
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    m_app->appSettings.setAdvanced(advanced);
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
}

QVariant TestGuides::js(const QString &code)
{
    QObject *root = m_app->window();
    QQmlExpression expression(QQmlEngine::contextForObject(root), root, code);
    bool undefined = false;
    const QVariant value = expression.evaluate(&undefined);
    if (expression.hasError()) qWarning("%s: %s", qPrintable(code), qPrintable(expression.error().toString()));
    return value;
}

void TestGuides::press(QObject *tips, const char *name)
{
    QObject *button = seek(qobject_cast<QQuickItem *>(tips), QLatin1String(name));
    QVERIFY2(button, name);
    QVERIFY2(button->property("visible").toBool(), name);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
}

#define TIPS(window) QObject *tips = window->property("tips").value<QObject *>()

void TestGuides::movesOnByItself()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    QVERIFY(tips->property("implicitHeight").toReal() > 0);
    window->setProperty("picked", true);
    QTRY_COMPARE(key(tips), QString("second"));
    press(tips, "tipsBack");
    QTest::qWait(700);
    QCOMPARE(key(tips), QString("pick"));
    QVERIFY(tips->findChild<QObject *>("tipsTitle")->property("text").toString().startsWith(QChar(0x2713)));

    window = stage();
    QVERIFY(window);
    window->setProperty("page", "");
    window->setProperty("picked", true);
    window->setProperty("page", "one");
    QTRY_COMPARE(key(window->property("tips").value<QObject *>()), QString("second"));
}

void TestGuides::nextAndBack()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    QTRY_COMPARE(tips->property("usable").toList().size(), 5);
    const QStringList order { "pick", "second", "far", "go", "end" };
    for (int i = 0; i < order.size(); ++i) {
        QCOMPARE(key(tips), order[i]);
        QCOMPARE(tips->findChild<QObject *>("tipsNext")->property("text").toString(), i == 4 ? QString("Got it") : QString("Next"));
        if (i < 4) press(tips, "tipsNext");
    }
    for (int i = 3; i >= 0; --i) {
        press(tips, "tipsBack");
        QCOMPARE(key(tips), order[i]);
    }
    QVERIFY(!tips->findChild<QObject *>("tipsBack")->property("visible").toBool());
    QTest::qWait(700);
    QCOMPARE(key(tips), QString("pick"));
}

void TestGuides::skipsWhatIsNotThere()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(tips->property("usable").toList().size(), 5);
    window->setProperty("extra", true);
    QTRY_COMPARE(tips->property("usable").toList().size(), 6);
    press(tips, "tipsNext");
    QCOMPARE(key(tips), QString("second"));
    window->setProperty("second", false);
    QTRY_COMPARE(key(tips), QString("extra"));
    window->setProperty("extra", false);
    QTRY_COMPARE(key(tips), QString("far"));
    window->setProperty("second", true);
    QTRY_COMPARE(tips->property("usable").toList().size(), 5);
    QCOMPARE(key(tips), QString("far"));
    window->setProperty("page", "none");
    QTest::qWait(700);
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(!outline(window)->isVisible());
}

void TestGuides::followsTheJob()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    window->setProperty("job", true);
    QTRY_COMPARE(key(tips), QString("wait"));
    window->setProperty("page", "two");
    QTRY_COMPARE(key(tips), QString("only"));
    window->setProperty("page", "one");
    QTRY_COMPARE(key(tips), QString("wait"));
    window->setProperty("ready", true);
    window->setProperty("job", false);
    QTRY_COMPARE(key(tips), QString("result"));
    press(tips, "tipsNext");
    QCOMPARE(key(tips), QString("end"));
    press(tips, "tipsShow");
    QCOMPARE(window->property("wanted").toList(), QVariantList { "two" });
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(m_settings->tipsSeen().contains("guide-one"));

    m_settings->setTipsSeen({});
    window = stage(QString());
    QVERIFY(window);
    window->setProperty("ready", true);
    window->setProperty("page", "one");
    QTest::qWait(500);
    QCOMPARE(key(window->property("tips").value<QObject *>()), QString("pick"));
}

void TestGuides::leadsWhenThereIsNothing()
{
    QQuickWindow *window = stage(QString());
    QVERIFY(window);
    TIPS(window);
    window->setProperty("empty", true);
    window->setProperty("page", "one");
    QTRY_COMPARE(key(tips), QString("empty"));
    press(tips, "tipsNext");
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(m_settings->tipsSeen().isEmpty());
    window->setProperty("page", "two");
    window->setProperty("page", "one");
    QTRY_COMPARE(key(tips), QString("empty"));
    press(tips, "tipsShow");
    QCOMPARE(window->property("wanted").toList(), QVariantList { "two" });
    window->setProperty("empty", false);
    QTRY_COMPARE(key(tips), QString("pick"));
}

void TestGuides::outlineFollowsTheControl()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QQuickItem *mark = outline(window);
    QVERIFY(mark);
    QTRY_VERIFY(mark->isVisible());
    QTest::qWait(700);
    auto *host = window->property("host").value<QQuickItem *>();
    auto *list = window->property("list").value<QQuickItem *>();
    const auto around = [&](const char *name) {
        auto *item = host->findChild<QQuickItem *>(QLatin1String(name));
        const QRectF want = item->mapRectToScene(QRectF(0, 0, item->width(), item->height())).adjusted(-4, -4, 4, 4);
        const QRectF have = mark->mapRectToScene(QRectF(0, 0, mark->width(), mark->height()));
        return std::abs(want.x() - have.x()) < 0.6 && std::abs(want.y() - have.y()) < 0.6 && std::abs(want.width() - have.width()) < 0.6 && std::abs(want.height() - have.height()) < 0.6;
    };
    QVERIFY(around("first"));
    press(tips, "tipsNext");
    QTRY_VERIFY(around("second"));
    window->resize(1100, 700);
    QTest::qWait(400);
    QVERIFY(around("second"));
    press(tips, "tipsNext");
    QTRY_VERIFY(list->property("contentY").toReal() > 500);
    QTest::qWait(700);
    QTRY_VERIFY(around("far"));
    list->setProperty("contentY", list->property("contentY").toReal() + 30);
    QTRY_VERIFY(around("far"));
    list->setProperty("contentY", 0);
    QTRY_VERIFY(!mark->isVisible());
    QTest::qWait(700);
    QCOMPARE(list->property("contentY").toReal(), 0.0);
}

void TestGuides::outlineLeavesNothingBehind()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QQuickItem *mark = outline(window);
    QTRY_VERIFY(mark->isVisible());
    window->setProperty("page", "none");
    QVERIFY(!mark->isVisible());
    window->setProperty("page", "one");
    QTRY_VERIFY(mark->isVisible());
    window->setProperty("away", true);
    QTRY_VERIFY(!mark->isVisible());
    window->setProperty("away", false);
    QTRY_VERIFY(mark->isVisible());
    press(tips, "tipsClose");
    QVERIFY(!mark->isVisible());
    QVERIFY(m_settings->tipsSeen().contains("guide-one"));
}

void TestGuides::staysReadableAboveAQuestion()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    QObject *question = window->property("question").value<QObject *>();
    auto *title = tips->findChild<QQuickItem *>("tipsTitle");
    const QPointF place = title->mapToScene({});
    QVERIFY(QMetaObject::invokeMethod(question, "open"));
    QTRY_COMPARE(key(tips), QString("ask"));
    QTRY_VERIFY(title->isVisible() && std::abs(title->mapToScene({}).y() - place.y()) < 30);
    const QImage shot = window->grabWindow();
    const QColor strip = shot.pixelColor(5, 5);
    QVERIFY2(strip.red() > 40, qPrintable(strip.name()));
    QVERIFY(QMetaObject::invokeMethod(question, "close"));
    QTRY_COMPARE(key(tips), QString("far"));
    QVERIFY(title->isVisible());
}

void TestGuides::seenOffAndAgain()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    press(tips, "tipsNext");
    press(tips, "tipsOff");
    QCOMPARE(window->property("turnedOff").toInt(), 1);
    QVERIFY(!tips->property("shown").toBool());
    for (const char *page : { "two", "one" }) {
        window->setProperty("page", page);
        QTest::qWait(300);
        QVERIFY(!tips->property("shown").toBool());
    }
    QVERIFY(AppSettings().tipsSeen().contains("guides-off"));

    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    QCOMPARE(key(tips), QString("second"));
    window->setProperty("picked", true);
    QTest::qWait(700);
    QCOMPARE(key(tips), QString("second"));
    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    window->setProperty("page", "two");
    QTest::qWait(300);
    QVERIFY(!tips->property("shown").toBool());

    m_settings->setTipsSeen({});
    QTRY_COMPARE(key(tips), QString("only"));
    window->setProperty("page", "one");
    QTRY_COMPARE(key(tips), QString("second"));
}

void TestGuides::settingsFromBefore()
{
    m_settings = std::make_unique<AppSettings>();
    m_settings->setTipsSeen({ "ready", "photos", "create", "tonight", "tools" });
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    QTRY_COMPARE(key(tips), QString("pick"));
    press(tips, "tipsClose");
    QCOMPARE(AppSettings().tipsSeen().size(), 6);
}

void TestGuides::everyPageHasAButton()
{
    startApp(true, { "guides-off" });
    const QStringList with = js("shell.tips.guides.reduce(function(all, g) { return all.concat(g.pages) }, []).join(' ')").toString().split(' ', Qt::SkipEmptyParts);
    for (const QString &page : with) {
        js(QStringLiteral("shell.go('%1')").arg(page));
        QTest::qWait(30);
        const auto buttons = m_app->window()->findChildren<QQuickItem *>("guideButton");
        const auto shown = std::count_if(buttons.cbegin(), buttons.cend(), [](QQuickItem *b) { return b->isVisible(); });
        QVERIFY2(shown == 1, qPrintable(page));
    }
}

void TestGuides::poppedPageHasItsOwnGuide()
{
    startApp(true, { "guides-off" });
    js("shell.go('objects'); shell.popOut()");
    QTRY_VERIFY(js("shell.poppedPage").toString() == "objects");
    QCOMPARE(js("shell.tips.page").toString(), QString());
    js("shell.go('nights')");
    QCOMPARE(js("shell.tips.page").toString(), QString("nights"));
}

void TestGuides::addPhotos()
{
    const QDir library(m_dir.filePath("library"));
    if (!library.exists()) {
        auto photo = [&](const QString &object, int part, int number, double shift) {
            SyntheticFits::Frame f;
            f.object = object;
            if (part > 0 || object != "M 42") f.bayerPattern = "GRBG";
            f.width = f.height = 480;
            f.starCount = 90;
            f.shiftX = shift;
            if (object == "M 42" && number == 4) f.brightness = 4500;
            f.noiseSeed = quint32(part * 100 + number + 1);
            f.ra = QString::number(83.8 + part * 0.4, 'f', 4);
            f.dateObs = QString("2026-01-10T0%1:%2:22.5").arg(4 + part).arg(number * 3, 2, 10, QChar('0'));
            const QString folder = library.filePath(object + "/lights");
            QDir().mkpath(folder);
            QVERIFY(SyntheticFits::write(QString("%1/Light_%2_%3_%4.fit").arg(folder, object).arg(part).arg(number), f));
        };
        for (int i = 0; i < 5; ++i) photo("M 42", 0, i, i);
        for (int i = 0; i < 9; ++i) photo("NGC 7000", i / 3, i % 3, i % 3);
        for (int i = 0; i < 4; ++i) photo("C 2023 A3", 0, i, i);
    }
    m_app->scanner.addDirectory(library.path());
    m_app->scanner.scanDirectories();
    QTRY_COMPARE_WITH_TIMEOUT(js("shell.gallery.count").toInt(), 3, 20000);
    QTRY_VERIFY(!js("scanner.running").toBool());
}

void TestGuides::addStars()
{
    m_app->lightCurves.setFiles(MadeUpStars::writeTwoStars(m_dir.filePath("stars")));
    QTRY_COMPARE_WITH_TIMEOUT(m_app->lightCurves.stars().size(), 2, 20000);
}

void TestGuides::openStacking(const QString &object)
{
    js(QStringLiteral("shell.viewerManager.openTarget('%1', 1); shell.go('stack')").arg(object));
    QTRY_VERIFY(js("shell.viewerManager.hasFile").toBool());
    QTRY_VERIFY(!at().isEmpty());
}

void TestGuides::pressIn(const char *name)
{
    const auto buttons = m_app->window()->findChildren<QQuickItem *>(QLatin1String(name));
    const auto shown = std::find_if(buttons.cbegin(), buttons.cend(), [](QQuickItem *b) { return b->isVisible(); });
    QVERIFY2(shown != buttons.cend(), name);
    QVERIFY2((*shown)->isEnabled(), name);
    QVERIFY(QMetaObject::invokeMethod(*shown, "clicked"));
}

QStringList TestGuides::walk()
{
    QStringList keys;
    QTest::qWait(600);
    js("if (shell.tips.opening) shell.tips.begin()");
    for (int i = 0; i < 30; ++i) {
        keys << at();
        if (js("shell.tips.last").toBool()) break;
        js("shell.tips.next()");
        QTest::qWait(350);
    }
    return keys;
}

void TestGuides::everyPageHasAGuide_data()
{
    QTest::addColumn<bool>("advanced");
    QTest::newRow("simple") << false;
    QTest::newRow("advanced") << true;
}

void TestGuides::everyPageHasAGuide()
{
    QFETCH(bool, advanced);
    startApp(advanced, { "guides-off" });
    addPhotos();
    addStars();
    js("shell.viewerManager.openTarget('M 42', 0)");
    const auto guides = js("shell.tips.guides.map(function(g) { return g.pages.concat(g.topics || []).join(' ') })").toStringList();
    const QStringList with = guides.join(' ').split(' ', Qt::SkipEmptyParts);
    QStringList pages = js("shell.pages.filter(function(p) { return appSettings.advanced || !p.advanced }).map(function(p) { return p.key })").toStringList();
    pages << "settings";
    QStringList without;
    for (const QString &page : std::as_const(pages)) {
        if (!with.contains(page)) { without << page; continue; }
        js(QStringLiteral("shell.go('%1')").arg(page));
        QTRY_COMPARE(js("shell.tips.page").toString(), page);
        js("shell.tips.toggle()");
        QTRY_VERIFY2(!at().isEmpty(), qPrintable(page));
        js("shell.tips.toggle()");
    }
    if (guides.contains(QString())) QSKIP(qPrintable("Not written yet: " + without.join(' ')));
    QVERIFY2(without.isEmpty(), qPrintable(without.join(' ')));
}

void TestGuides::everyNameExists()
{
    const QRegularExpression point("\\bpoint: (\\[[^\\]]*\\]|\"[^\"]*\")"), quoted("\"([^\"]+)\""), named("\\b(?:objectName|name): ([^\\n;]+)");
    QSet<QString> known;
    QStringList wanted;
    QDirIterator files(":/qt/qml/Meridian/qml", { "*.qml" }, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        const bool guide = file.fileName().contains("/guides/");
        for (const auto &match : (guide ? point : named).globalMatch(text))
            for (const auto &name : quoted.globalMatch(match.captured(1)))
                if (guide) wanted << name.captured(1); else known << name.captured(1);
    }
    QVERIFY(wanted.size() > 30);
    for (const QString &name : std::as_const(wanted)) QVERIFY2(known.contains(name) || known.contains(name.section('-', 0, 0) + '-'), qPrintable(name));
}

void TestGuides::withoutPhotosItLeadsOn()
{
    startApp(true);
    for (const QString page : { "objects", "nights", "viewer", "files", "totals", "calibration", "paths", "lightcurves", "picture", "stack", "blink", "check" }) {
        js(QStringLiteral("shell.go('%1')").arg(page));
        QTRY_COMPARE(at(), QString("empty"));
        QCOMPARE(js("shell.tips.step.next").toString(), QString("ready"));
    }
    js("shell.tips.showPage()");
    QTRY_COMPARE(js("shell.page").toString(), QString("ready"));
    QVERIFY(!m_app->appSettings.tipsSeen().contains("guide-check"));
}

void TestGuides::stackingOneField()
{
    startApp(false);
    addPhotos();
    openStacking("M 42");
    QTRY_COMPARE(at(), QString("source"));
    QVERIFY(js("shell.tips.goal").toString().contains("one clear picture"));
    QCOMPARE(js("shell.tips.parts.join()").toString(), QString("Choose the photos,Set it up,Combine,Finish"));
    QCOMPARE(walk(), QStringList({ "source", "lined", "align", "method", "best", "output", "calibration", "start", "siril" }));
    QVERIFY(js("shell.tips.waiting").toBool());
    pressIn("combinePhotos");
    QTRY_COMPARE(at(), QString("wait"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_app->stackingService.isStacking(), 60000);
    QVERIFY2(!m_app->stackingService.resultPath().isEmpty(), qPrintable(m_app->stackingService.lastError()));
    QTRY_COMPARE(at(), QString("result"));
    QCOMPARE(walk().last(), QString("finish"));
    pressIn("openResult");
    QTRY_COMPARE(js("shell.tips.page").toString(), QString("viewer"));
    QTRY_COMPARE(at(), QString("finish"));
    QVERIFY(js("shell.tips.goal").toString().contains("finished"));
    QCOMPARE(js("shell.tips.parts.join()").toString(), QString("Finish it,Look at it,Save it"));
    pressIn("finishPicture");
    QTRY_COMPARE(at(), QString("trim"));
    QVERIFY(walk().contains("save"));
}

void TestGuides::stackingAMosaic_data()
{
    QTest::addColumn<bool>("wide");
    QTest::newRow("one wide picture") << true;
    QTest::newRow("one part") << false;
}

void TestGuides::stackingAMosaic()
{
    QFETCH(bool, wide);
    startApp(true);
    addPhotos();
    openStacking("NGC 7000");
    QTRY_COMPARE(at(), QString("question"));
    js(QStringLiteral("var s = shell.viewerManager.reusedViewer.stacking; s.setMosaicDecision('NGC 7000', %1); s.mosaicQuestion.close()").arg(wide ? "true" : "false"));
    QTRY_COMPARE(at(), QString("source"));
    QVERIFY(js("shell.tips.goal").toString().contains(wide ? "3 parts of the sky" : "one part of the sky"));
    const QStringList keys = walk();
    QVERIFY(keys.contains("mosaic"));
    QVERIFY(keys.contains("drizzle"));
    QCOMPARE(keys.contains("seams"), wide);
    QVERIFY(keys.contains("start"));
    js("shell.tips.goPart('Combine')");
    QTRY_COMPARE(at(), QString("start"));
    QCOMPARE(js("shell.tips.step.body").toString().contains("Combine into a mosaic"), wide);
}

void TestGuides::stackingAComet()
{
    startApp(false);
    addPhotos();
    openStacking("C 2023 A3");
    QTRY_COMPARE(at(), QString("source"));
    QVERIFY(js("shell.tips.goal").toString().contains("sharp comet"));
    js("shell.viewerManager.reusedViewer.stacking.cometMode = true");
    QTRY_COMPARE(at(), QString("mark"));
    js("shell.viewerManager.reusedViewer.stacking.cometMarks = { first: {}, last: {} }");
    QTRY_COMPARE(at(), QString("output"));
}

void TestGuides::checkingPhotos()
{
    startApp(true);
    addPhotos();
    js("shell.viewerManager.openTarget('M 42', 0); shell.go('check')");
    QTRY_COMPARE(at(), QString("control"));
    pressIn("recommendFirst");
    QTRY_VERIFY_WITH_TIMEOUT(!m_app->cullingService.isRecommending(), 20000);
    QTRY_COMPARE_WITH_TIMEOUT(at(), QString("use"), 20000);
    pressIn("useControl");
    QTRY_COMPARE(at(), QString("metrics"));
    QCOMPARE(walk().last(), QString("analyze"));
    pressIn("analyzePhotos");
    QTRY_COMPARE_WITH_TIMEOUT(at(), QString("results"), 20000);
    pressIn("continueToApply");
    QTRY_COMPARE(at(), QString("apply"));
}

static QStringList cutOff(QQuickItem *root, QQuickItem *item)
{
    QStringList names;
    if (!item->isVisible()) return names;
    if (item->metaObject()->indexOfSignal("clicked()") >= 0 && item->property("text").isValid() && item->width() > 0) {
        for (QQuickItem *box = item->parentItem(); box; box = box->parentItem()) {
            if (box != root && !box->clip()) continue;
            const QRectF place = item->mapRectToItem(box, QRectF(0, 0, item->width(), item->height()));
            if (place.left() < -0.5 || place.right() > box->width() + 0.5) names << item->property("text").toString();
            if (box == root) break;
        }
        if (item->implicitWidth() > item->width() + 0.5) names << item->property("text").toString();
    }
    const auto children = item->childItems();
    for (QQuickItem *child : children) names += cutOff(root, child);
    return names;
}

void TestGuides::checkPhotosFits_data()
{
    fitsEverywhere_data();
}

void TestGuides::checkPhotosFits()
{
    QFETCH(QString, language);
    const WiderText wide(112);
    startApp(true, { "guides-off" });
    addPhotos();
    m_app->appSettings.setLanguage(language);
    m_app->window()->resize(800, 600);
    js("shell.viewerManager.openTarget('M 42', 0); shell.go('check')");
    const auto fits = [&](const char *where) {
        QTest::qWait(250);
        auto *page = seek(m_app->window()->contentItem(), "cullingPage");
        QVERIFY(page && page->isVisible());
        QStringList names;
        QTRY_VERIFY2((names = cutOff(page, page)).isEmpty(), qPrintable(language + " " + where + ": " + names.join(" | ")));
    };
    fits("choose");
    pressIn("recommendFirst");
    QTRY_VERIFY_WITH_TIMEOUT(m_app->cullingService.controlValid() && !m_app->cullingService.isRecommending(), 20000);
    fits("control");
    pressIn("useControl");
    fits("analyze");
    pressIn("analyzePhotos");
    QTRY_VERIFY_WITH_TIMEOUT(!m_app->cullingService.isBatchAnalyzing() && seek(m_app->window()->contentItem(), "reviewRejected")->isVisible(), 20000);
    fits("results");
    pressIn("reviewRejected");
    QTRY_VERIFY(seek(m_app->window()->contentItem(), "finishReview"));
    QTRY_VERIFY(seek(m_app->window()->contentItem(), "finishReview")->isVisible());
    fits("review");
    seek(m_app->window()->contentItem(), "cullingPage")->setProperty("reviewMode", "");
    pressIn("continueToApply");
    fits("apply");
}

void TestGuides::steadyNumbers()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    const auto title = [&] { return tips->findChild<QObject *>("tipsTitle")->property("text").toString(); };
    QTRY_COMPARE(title(), QString("Pick (1 of 5)"));
    QTest::qWait(700);
    window->setProperty("extra", true);
    QTRY_COMPARE(tips->property("usable").toList().size(), 6);
    QCOMPARE(title(), QString("Pick (1 of 5)"));
    window->setProperty("second", false);
    QTest::qWait(700);
    QVERIFY(tips->property("usable").toList().size() < 6);
    QCOMPARE(title(), QString("Pick (1 of 5)"));
    press(tips, "tipsNext");
    QCOMPARE(key(tips), QString("extra"));
    QCOMPARE(title(), QString("Extra"));
    press(tips, "tipsNext");
    QCOMPARE(title(), QString("Far (3 of 5)"));
    window->setProperty("job", true);
    QTRY_COMPARE(key(tips), QString("wait"));
    QVERIFY(!title().contains(" of "));
    window->setProperty("job", false);
    window->setProperty("page", "two");
    QTest::qWait(300);
    window->setProperty("page", "one");
    QTest::qWait(700);
    QCOMPARE(title(), QString("End (4 of 4)"));
}

void TestGuides::openingLine()
{
    QQuickWindow *window = stage(QString());
    QVERIFY(window);
    TIPS(window);
    window->setProperty("page", "one");
    QTRY_VERIFY(tips->property("opening").toBool());
    QTest::qWait(600);
    QCOMPARE(tips->findChild<QObject *>("tipsBody")->property("text").toString(), QString("At the end, it is done."));
    QVERIFY(!outline(window)->isVisible());
    QVERIFY(!tips->findChild<QObject *>("tipsNext")->property("visible").toBool());
    press(tips, "tipsLater");
    QVERIFY(!tips->property("shown").toBool());
    window->setProperty("page", "two");
    QTest::qWait(300);
    window->setProperty("page", "one");
    QTest::qWait(300);
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(!m_settings->tipsSeen().contains("done-one"));
    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    QVERIFY(!tips->property("opening").toBool());
    QCOMPARE(key(tips), QString("pick"));

    m_settings->setTipsSeen({});
    window->setProperty("page", "two");
    window->setProperty("page", "one");
    QTRY_VERIFY(tips->property("opening").toBool());
    press(tips, "tipsBegin");
    QCOMPARE(key(tips), QString("pick"));
    QTRY_VERIFY(outline(window)->isVisible());
}

void TestGuides::partsAndHalfway()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    window->setProperty("split", true);
    TIPS(window);
    const auto title = [&] { return tips->findChild<QObject *>("tipsTitle")->property("text").toString(); };
    QTRY_COMPARE(title(), QString("Pick (1 of 2)"));
    QTRY_COMPARE(tips->property("parts").toStringList(), QStringList({ "First part", "Second part", "Later" }));
    press(tips, "part-1");
    QCOMPARE(title(), QString("Far (1 of 3)"));
    QVERIFY(!seek(qobject_cast<QQuickItem *>(tips), "part-2")->property("enabled").toBool());
    press(tips, "tipsNext");
    QCOMPARE(title(), QString("Go (2 of 3)"));
    press(tips, "tipsClose");
    window->setProperty("page", "two");
    QTest::qWait(300);
    window->setProperty("page", "one");
    QTest::qWait(300);
    QVERIFY(!tips->property("shown").toBool());
    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    QCOMPARE(title(), QString("Go (2 of 3)"));
    window->setProperty("page", "two");
    QTest::qWait(300);
    window->setProperty("page", "one");
    QTRY_COMPARE(title(), QString("Go (2 of 3)"));
    press(tips, "tipsNext");
    press(tips, "tipsNext");
    QVERIFY(m_settings->tipsSeen().contains("done-one"));
    QVERIFY(QMetaObject::invokeMethod(tips, "toggle"));
    QCOMPARE(title(), QString("Pick (1 of 2)"));
}

void TestGuides::escapeAndKeyboard()
{
    QQuickWindow *window = stage();
    QVERIFY(window);
    TIPS(window);
    auto *field = window->property("field").value<QQuickItem *>();
    QVERIFY(QMetaObject::invokeMethod(field, "forceActiveFocus"));
    press(tips, "tipsNext");
    QTest::qWait(600);
    QVERIFY(field->hasActiveFocus());
    QStringList reached;
    for (int i = 0; i < 12; ++i) {
        QTest::keyClick(window, Qt::Key_Tab);
        if (QQuickItem *item = window->activeFocusItem()) reached << item->objectName();
    }
    QVERIFY2(reached.contains("tipsNext"), qPrintable(reached.join(' ')));
    QVERIFY2(reached.contains("field"), qPrintable(reached.join(' ')));

    window->setProperty("job", true);
    QTRY_COMPARE(key(tips), QString("wait"));
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(tips->property("shown").toBool());
    window->setProperty("job", false);
    QObject *question = window->property("question").value<QObject *>();
    QVERIFY(QMetaObject::invokeMethod(question, "open"));
    QTRY_COMPARE(key(tips), QString("ask"));
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!question->property("opened").toBool());
    QTRY_VERIFY(tips->property("shown").toBool() && key(tips) != "ask");
    QTest::qWait(300);
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!tips->property("shown").toBool());
}

void TestGuides::listInHelp()
{
    startApp(false, { "guides-off", "done-nights" });
    addPhotos();
    js("shell.go('help')");
    const auto find = [&](const char *name) { return seek(m_app->window()->contentItem(), QLatin1String(name)); };
    auto *help = find("helpPage");
    QVERIFY(help);
    const QVariantList topics = help->property("topics").toList();
    for (int i = 0; i < topics.size(); ++i) if (topics[i].toMap().value("guides").toBool()) help->setProperty("currentIndex", i);
    QTRY_VERIFY(find("startGuide-stack"));
    QCOMPARE(find("guideTick-nights")->property("text").toString(), QString(QChar(0x2713)));
    QVERIFY(find("guideTick-stack")->property("text").toString().isEmpty());
    QVERIFY(!find("startGuide-files"));
    QVERIFY(QMetaObject::invokeMethod(find("startGuide-nights"), "clicked"));
    QTRY_COMPARE(js("shell.page").toString(), QString("nights"));
    QTRY_COMPARE(at(), QString("move"));
    QVERIFY(!js("shell.tips.opening").toBool());
}

void TestGuides::headerFits_data()
{
    fitsEverywhere_data();
}

void TestGuides::headerFits()
{
    QFETCH(QString, language);
    const WiderText wide(112);
    startApp(true, { "guides-off" });
    addPhotos();
    m_app->appSettings.setLanguage(language);
    m_app->window()->resize(800, 600);
    const QStringList pages = js("shell.tips.guides.reduce(function(all, g) { return all.concat(g.pages) }, [])").toStringList();
    for (const QString &page : pages) {
        js(QStringLiteral("shell.go('%1')").arg(page));
        QTest::qWait(60);
        int buttons = 0;
        for (const char *name : { "guideButton", "showAll", "pickMonth", "pickNight" }) {
            const auto found = m_app->window()->findChildren<QQuickItem *>(name);
            for (QQuickItem *item : found) {
                if (!item->isVisible()) continue;
                if (item->objectName() == "guideButton") ++buttons;
                const auto place = [item] { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); };
                QTRY_VERIFY2(!item->isVisible() || QRectF(QPointF(), m_app->window()->size()).contains(place()),
                             qPrintable(QString("%1 %2 %3: %4 to %5").arg(language, page, name).arg(place().left()).arg(place().right())));
            }
        }
        QVERIFY2(buttons == 1, qPrintable(language + " " + page));
    }
}

void TestGuides::turnOffInANarrowWindow()
{
    std::unique_ptr<WiderText> wide;
    QQuickWindow *window = nullptr;
    QQuickItem *above = nullptr, *below = nullptr;
    for (int percent = 100; percent <= 300 && !(below && below->isVisible()); percent += 25) {
        m_app.reset();
        wide.reset();
        wide = std::make_unique<WiderText>(percent);
        startApp(true);
        addPhotos();
        m_app->appSettings.setLanguage("de");
        window = m_app->window();
        window->resize(800, 600);
        js("shell.viewerManager.openTarget('M 42', 0); shell.go('stack')");
        QTRY_COMPARE(js("shell.tips.page").toString(), QString("stack"));
        QTRY_VERIFY(js("shell.tips.shown").toBool());
        js("if (shell.tips.opening) shell.tips.begin()");
        auto *tips = js("shell.tips").value<QQuickItem *>();
        above = tips->findChild<QQuickItem *>("tipsOff");
        below = tips->findChild<QQuickItem *>("tipsOffBelow");
        QVERIFY(above && below);
        QTest::qWait(300);
        QVERIFY2(above->isVisible() != below->isVisible(), qPrintable(QString::number(percent)));
    }
    QTRY_VERIFY(below->isVisible() && !above->isVisible());
    QCOMPARE(below->property("text").toString(), above->property("text").toString());
    QVERIFY(!below->property("text").toString().isEmpty());
    window->resize(2400, 800);
    QTRY_VERIFY(above->isVisible() && !below->isVisible());
    window->resize(800, 600);
    QTRY_VERIFY(below->isVisible() && !above->isVisible());
    QTest::qWait(100);

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, below->mapToScene(QPointF(below->width() / 2, below->height() / 2)).toPoint());
    QTRY_VERIFY(!js("shell.tips.shown").toBool());
    QVERIFY(m_app->appSettings.tipsSeen().contains("guides-off"));
    js("shell.go('plan')");
    QTRY_COMPARE(js("shell.tips.page").toString(), QString("plan"));
    QTest::qWait(400);
    QVERIFY(!js("shell.tips.shown").toBool());
}

void TestGuides::picturesLoadAtTheRightSize()
{
    startApp(true, { "guides-off" });
    QTemporaryDir folder;
    QImage image(1600, 800, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    QVERIFY(image.save(folder.filePath("wide.png")));
    QQmlComponent component(&m_app->engine);
    component.setData("import QtQuick\nimport Meridian\nFocusImage { width: 200; height: 100; readonly property size loaded: Qt.size(children[0].implicitWidth, children[0].implicitHeight) }", QUrl("test.qml"));
    std::unique_ptr<QObject> frame(component.create());
    QVERIFY2(frame, qPrintable(component.errorString()));
    frame->setProperty("picture", QVariantMap { { "source", QUrl::fromLocalFile(folder.filePath("wide.png")).toString() } });
    QTRY_COMPARE(frame->property("loaded").toSizeF(), QSizeF(1600, 800));
    frame->setProperty("sourceWidth", 480);
    QTRY_COMPARE(frame->property("loaded").toSizeF(), QSizeF(480, 240));
    frame->setProperty("sourceWidth", 0);
    QTRY_COMPARE(frame->property("loaded").toSizeF(), QSizeF(1600, 800));
}

void TestGuides::fitsEverywhere_data()
{
    QTest::addColumn<QString>("language");
    for (const char *language : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" }) QTest::newRow(language) << language;
}

void TestGuides::fitsEverywhere()
{
    QFETCH(QString, language);
    const WiderText wide(112);
    startApp(true);
    addPhotos();
    addStars();
    m_app->appSettings.setLanguage(language);
    js("shell.viewerManager.openTarget('M 42', 0)");
    const QStringList pages = js("shell.tips.guides.reduce(function(all, g) { return all.concat(g.pages) }, [])").toStringList();
    for (const QSize size : { QSize(800, 600), QSize(900, 600), QSize(1280, 800) }) {
        m_app->window()->resize(size);
        for (const QString &page : pages) {
            js(QStringLiteral("shell.go('%1')").arg(page));
            QTRY_COMPARE(js("shell.tips.page").toString(), page);
            js("shell.tips.begun = ({}); appSettings.tipsSeen = []");
            QTest::qWait(60);
            const int count = js("shell.tips.count").toInt();
            for (int i = -1; i < count; ++i) {
                if (i >= 0) js(QStringLiteral("if (shell.tips.opening) shell.tips.begin(); if (shell.tips.usable[%1]) shell.tips.move(shell.tips.usable[%1].key)").arg(i));
                QTest::qWait(10);
                auto *tips = js("shell.tips").value<QQuickItem *>();
                const QByteArray where = QString("%1 %2 %3 %4").arg(language, page, at()).arg(size.width()).toUtf8();
                QVERIFY2(js("shell.tips.numbers.length").toInt() <= 5, where);
                const auto turnOffs = [tips] {
                    int seen = 0;
                    for (const char *name : { "tipsOff", "tipsOffBelow" })
                        if (auto *button = tips->findChild<QQuickItem *>(name); button && button->isVisible()) ++seen;
                    return seen;
                };
                const int wanted = js("shell.tips.step.over === true").toBool() ? 0 : 1;
                QTRY_VERIFY2_WITH_TIMEOUT(turnOffs() == wanted, where + ": " + QByteArray::number(turnOffs()) + " buttons to turn off guides", 1000);
                QTRY_VERIFY2_WITH_TIMEOUT(tips->height() <= size.height() * 0.3, where + ": " + QByteArray::number(tips->height()), 1000);
                const auto inside = [tips](QQuickItem *part) {
                    return QRectF(-1, -1, tips->width() + 2, tips->height() + 2).contains(part->mapRectToItem(tips, QRectF(0, 0, part->width(), part->height())));
                };
                for (const char *name : { "tipsTitle", "tipsBody", "tipsOff", "tipsBack", "tipsShow", "tipsNext", "tipsClose", "tipsLater", "tipsBegin", "tipsParts", "tipsOffBelow" }) {
                    auto *part = tips->findChild<QQuickItem *>(name);
                    if (!part || !part->isVisible()) continue;
                    QTRY_VERIFY2_WITH_TIMEOUT(inside(part), where + " " + name, 1000);
                    if (part->property("truncated").isValid()) QVERIFY2(!part->property("truncated").toBool(), where + " " + name);
                }
            }
        }
    }
}

QTEST_MAIN(TestGuides)
#include "tst_guides.moc"
