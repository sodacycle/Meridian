#include "../madeupstars.h"
#include "../syntheticfits.h"
#include "glowstandin.h"
#include "guidesapp.h"

#include <QCryptographicHash>
#include <QDirIterator>
#include <QRandomGenerator>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtTest>

namespace {

const QStringList simplePages { "ready", "folders", "best", "moving", "all", "plan", "reports", "settings", "lightcurves" };
const QStringList advancedPages { "view", "sky", "filetools", "activity" };

void walk(QQuickItem *root, bool onlyVisible, const std::function<void(QQuickItem *)> &visit)
{
    if (!root || (onlyVisible && !root->isVisible())) return;
    visit(root);
    for (QQuickItem *child : root->childItems()) walk(child, onlyVisible, visit);
}

QMap<QString, QByteArray> contents(const QString &folder, const QStringList &names = {})
{
    QMap<QString, QByteArray> found;
    QDirIterator it(folder, names, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (file.open(QIODevice::ReadOnly)) found.insert(file.fileName(), QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256));
    }
    return found;
}

}

class TestPageGuides : public QObject
{
    Q_OBJECT

public:

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void everyPageHasAGuide_data();
    void everyPageHasAGuide();
    void everyControlIsThere_data();
    void everyControlIsThere();
    void objectsInAnotherOrder();
    void copyFromTheTelescope();
    void sortOnThisComputer();
    void copiedMeasurementsAreShown();
    void photosStillBeingSaved();
    void stopAndCarryOn();
    void foldersFromStartToFinish();
    void bestPicksFromStartToFinish();
    void picksNeedAPlace();
    void planetsAndComets();
    void allObjectsFromStartToFinish();
    void planFromStartToFinish();
    void planNeedsAPlace();
    void myViewAndSkyMap();
    void toolsFollowWhatIsThere();
    void lightCurvesFromStartToFinish();
    void lightCurvesWithoutMeasurements();
    void lightCurvesOfOneNight();
    void lightCurvesInAdvanced();
    void finishingACombinedPicture();
    void glowGuideStepByStep();
    void glowGuideComesOnce();
    void glowGuideLeavesTheOtherAlone();
    void glowGuideInSimple();
    void glowGuideFromHelp();
    void glowGuideFits_data();
    void glowGuideFits();
    void guidesFit_data();
    void guidesFit();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<QTemporaryDir> m_work;
    std::unique_ptr<GlowStandIn> m_glow;
    std::unique_ptr<GuidesApp> m_app;

    void startApp(bool advanced, bool placed = true);
    QVariant js(const QString &code);
    QObject *tips() { return js("shell.tips").value<QObject *>(); }
    QString key() { return tips()->property("step").toMap().value(QStringLiteral("key")).toString(); }
    QString body() { return tips()->property("step").toMap().value(QStringLiteral("body")).toString(); }
    void go(const QString &page, bool begin = true);
    void press(const char *name);
    void next() { press("tipsNext"); }
    QQuickItem *page() { return js("shell.tips.slot()").value<QQuickItem *>(); }
    QQuickItem *control(const QString &name, bool onlyVisible = true);
    bool outlined(const QString &name);
    QString telescopeFolder() const { return m_dir.filePath("telescope"); }
    void telescope(int photos, bool old = true);
    void photos(const QString &folder, const QString &object, int count, bool old = true);
    void stars(int count = 2);
    void picture(const QString &name);
    void startGlow(bool advanced, const QStringList &seen = {});
    void combined();
    void openTools() { press("glowTools"); QTRY_VERIFY(control("glowSection")); }
    QString showing() { return tips()->property("page").toString(); }
    bool opening() { return tips()->property("opening").toBool(); }
    bool seen(const char *name) { return m_app->appSettings.tipsSeen().contains(QLatin1String(name)); }
};

#define STEP(name) QTRY_COMPARE_WITH_TIMEOUT(key(), QString(name), 15000)

void TestPageGuides::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QVERIFY(QDir(m_dir.path()).mkpath("run"));
    QVERIFY(QFile::setPermissions(m_dir.filePath("run"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    qputenv("XDG_RUNTIME_DIR", m_dir.filePath("run").toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_pageguides");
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

void TestPageGuides::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    QSettings().clear();
    m_work = std::make_unique<QTemporaryDir>();
    QVERIFY(m_work->isValid());
}

void TestPageGuides::cleanup()
{
    m_app.reset();
    m_glow.reset();
    QDir(telescopeFolder()).removeRecursively();
    m_work.reset();
}

void TestPageGuides::startApp(bool advanced, bool placed)
{
    QSettings kept;
    kept.setValue("firstRun/consentAccepted", true);
    kept.setValue("firstRun/consentVersion", 3);
    if (placed) {
        kept.setValue("location/pinned", true);
        kept.setValue("location/latitude", 35.2);
        kept.setValue("location/longitude", -111.65);
    }
    kept.sync();
    m_app.reset();
    m_app = std::make_unique<GuidesApp>(telescopeFolder(), [this](QQmlApplicationEngine &engine) {
        if (!m_glow) return;
        engine.addImageProvider(QStringLiteral("fitsprovider"), new GlowPictures);
        engine.rootContext()->setContextProperty("skyGlow", m_glow.get());
    });
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    m_app->appSettings.setAdvanced(advanced);
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
    QTRY_COMPARE(js("shell.hasLocation").toBool(), placed);
    m_app->window()->resize(1180, 820);
}

QVariant TestPageGuides::js(const QString &code)
{
    QObject *root = m_app->window();
    QQmlExpression expression(QQmlEngine::contextForObject(root), root, code);
    bool undefined = false;
    const QVariant value = expression.evaluate(&undefined);
    if (expression.hasError()) qWarning("%s: %s", qPrintable(code), qPrintable(expression.error().toString()));
    return value;
}

void TestPageGuides::go(const QString &page, bool begin)
{
    js(QStringLiteral("shell.go('%1')").arg(page));
    QTRY_VERIFY2(tips()->property("shown").toBool(), qPrintable(page));
    if (begin && tips()->property("opening").toBool()) press("tipsBegin");
}

void TestPageGuides::press(const char *name)
{
    QQuickItem *button = tips()->findChild<QQuickItem *>(QLatin1String(name));
    if (!button) button = control(name);
    QVERIFY2(button && button->isVisible() && button->isEnabled(), name);
    QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
}

QQuickItem *TestPageGuides::control(const QString &name, bool onlyVisible)
{
    QQuickItem *found = nullptr;
    walk(page(), onlyVisible, [&](QQuickItem *item) { if (item->objectName() == name) found = item; });
    return found;
}

bool TestPageGuides::outlined(const QString &name)
{
    auto *target = tips()->property("target").value<QQuickItem *>();
    return target && target->objectName() == name;
}

void TestPageGuides::photos(const QString &folder, const QString &object, int count, bool old)
{
    for (int i = 0; i < count; ++i) {
        SyntheticFits::Frame frame;
        frame.width = 80;
        frame.height = 80;
        frame.starCount = 4;
        frame.noiseSeed = quint32(i + 1);
        frame.object = object;
        frame.dateObs = QStringLiteral("2026-01-10T03:%1:%2").arg(i / 60, 2, 10, QLatin1Char('0')).arg(i % 60, 2, 10, QLatin1Char('0'));
        const QString path = QStringLiteral("%1/Light_%2_10.0s_IRCUT_20260110-03%3%4.fit").arg(folder, object)
                                 .arg(i / 60, 2, 10, QLatin1Char('0')).arg(i % 60, 2, 10, QLatin1Char('0'));
        QVERIFY(SyntheticFits::write(path, frame));
        if (!old) continue;
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addDays(-2), QFileDevice::FileModificationTime));
    }
}

void TestPageGuides::telescope(int count, bool old)
{
    photos(telescopeFolder() + "/MyWorks/M 42_sub", "M 42", count, old);
}

void TestPageGuides::stars(int count)
{
    m_app->lightCurves.setFiles(MadeUpStars::writeTwoStars(m_work->filePath("stars")).mid(0, count));
    QTRY_COMPARE_WITH_TIMEOUT(m_app->lightCurves.stars().size(), count, 20000);
}

void TestPageGuides::picture(const QString &name)
{
    const QString folder = qEnvironmentVariable("MERIDIAN_PICTURES");
    if (folder.isEmpty()) return;
    QTest::qWait(700);
    QVERIFY(m_app->window()->grabWindow().save(QDir(folder).filePath(name + ".png")));
}

void TestPageGuides::everyPageHasAGuide_data()
{
    QTest::addColumn<bool>("advanced");
    QTest::newRow("simple") << false;
    QTest::newRow("advanced") << true;
}

void TestPageGuides::everyPageHasAGuide()
{
    QFETCH(bool, advanced);
    startApp(advanced);
    stars();
    for (const QString &page : simplePages + (advanced ? advancedPages : QStringList())) {
        go(page, false);
        if (tips()->property("opening").toBool())
            QVERIFY2(tips()->findChild<QObject *>("tipsBody")->property("text").toString().startsWith("At the end"), qPrintable(page));
        else QVERIFY2(js("shell.tips.step.lead").toBool(), qPrintable(page));
        QVERIFY2(js("shell.tips.goalOf(shell.page)").toString().startsWith("At the end"), qPrintable(page));
        QSet<QString> keys;
        QMap<QString, int> parts;
        for (const QVariant &entry : tips()->property("all").toList()) {
            const QVariantMap step = entry.toMap();
            const QString name = page + "/" + step.value("key").toString();
            QVERIFY2(!keys.contains(name), qPrintable(name));
            keys.insert(name);
            if (step.value("when") == QVariant(false)) continue;
            QVERIFY2(!step.value("title").toString().isEmpty() && !step.value("body").toString().isEmpty(), qPrintable(name));
        }
        for (const QVariant &entry : tips()->property("usable").toList()) ++parts[entry.toMap().value("part").toString()];
        for (auto it = parts.cbegin(); it != parts.cend(); ++it)
            QVERIFY2(it.value() <= 5, qPrintable(QStringLiteral("%1: %2 has %3").arg(page, it.key()).arg(it.value())));
    }
}

void TestPageGuides::everyControlIsThere_data()
{
    everyPageHasAGuide_data();
}

void TestPageGuides::everyControlIsThere()
{
    QFETCH(bool, advanced);
    photos(m_work->filePath("MyWorks/M 42/lights"), "M 42", 3);
    startApp(advanced);
    stars();
    m_app->scanner.addDirectory(m_work->filePath("MyWorks"));
    m_app->scanner.scanDirectories();
    QTRY_COMPARE(js("shell.gallery.count").toInt(), 1);
    QTRY_VERIFY(js("plannerService.objects.entryCount()").toInt() > 0);
    js("shell.plan.choose(plannerService.objects.entryAt(0)); shell.plan.togglePlanned()");
    js("(function() { var d = shell.plan.currentNightDateStr, n = schedulerService.nightOf(d);"
       "schedulerService.addTime(d, shell.plan.selectedObj.name, n.fromMs + 3600000, n.fromMs + 7200000) })()");
    js("shell.go('lightcurves')");
    QTRY_VERIFY(control("curveStar-1"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, control("curveStar-1")->mapToScene({ 40, 90 }).toPoint());
    for (const QString &page : simplePages + (advanced ? advancedPages : QStringList())) {
        go(page);
        QTRY_VERIFY2(this->page(), qPrintable(page));
        QTest::qWait(300);
        for (const QVariant &entry : tips()->property("all").toList()) {
            const QVariantMap step = entry.toMap();
            const QString point = step.value("point").toString();
            if (!point.isEmpty()) QVERIFY2(control(point, false), qPrintable(page + ": " + point));
        }
    }
}

void TestPageGuides::objectsInAnotherOrder()
{
    photos(m_work->filePath("MyWorks/M 42/lights"), "M 42", 2);
    photos(m_work->filePath("MyWorks/M 108/lights"), "M 108", 5);
    photos(m_work->filePath("MyWorks/M 31/lights"), "M 31", 3);
    startApp(false, false);
    m_app->scanner.addDirectory(m_work->filePath("MyWorks"));
    m_app->scanner.scanDirectories();
    QTRY_COMPARE(js("shell.gallery.count").toInt(), 3);
    js("shell.go('objects')");
    QTRY_VERIFY(control("objectSort"));
    const auto first = [this] { auto *card = control("photo-0"); return card ? card->property("targetName").toString() : QString(); };
    const auto sortBy = [this](int row) { QMetaObject::invokeMethod(control("objectSort"), "activated", Q_ARG(int, row)); };
    js("shell.choosePhotosTarget('M 42')");
    sortBy(1);
    QTRY_COMPARE(first(), QString("M 108"));
    QCOMPARE(control("objectSort")->property("currentIndex").toInt(), 1);
    QCOMPARE(js("shell.currentTarget").toString(), QString("M 42"));
    sortBy(4);
    QTRY_COMPARE(first(), QString("M 31"));
    QCOMPARE(m_app->appSettings.objectOrder(), QString("known"));
    QCOMPARE(js("shell.currentTarget").toString(), QString("M 42"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, control("photo-0")->mapToScene({ 40, 90 }).toPoint());
    QTRY_COMPARE(js("shell.currentTarget").toString(), QString("M 31"));
    startApp(false, false);
    m_app->scanner.addDirectory(m_work->filePath("MyWorks"));
    m_app->scanner.scanDirectories();
    QTRY_COMPARE(js("shell.gallery.count").toInt(), 3);
    js("shell.go('objects')");
    QTRY_COMPARE(first(), QString("M 31"));
    QCOMPARE(control("objectSort")->property("currentIndex").toInt(), 4);
    sortBy(3);
    QCOMPARE(m_app->appSettings.objectOrder(), QString("tonight"));
    QVERIFY(control("photo-0")->property("fact").toString().startsWith("Last on"));
    bool explained = false;
    walk(page(), true, [&](QQuickItem *item) { explained |= item->property("text").toString().startsWith("Set your location first"); });
    QVERIFY(explained);
    bool asked = false;
    for (QObject *one : m_app->window()->findChildren<QObject *>())
        asked |= one->property("searching").isValid() && one->property("opened").isValid() && one->property("visible").toBool();
    QVERIFY(asked);
}

void TestPageGuides::copyFromTheTelescope()
{
    telescope(6);
    startApp(false);
    QTRY_VERIFY(m_app->seestarService.property("mountPath").toString().startsWith(m_dir.path()));
    const auto before = contents(telescopeFolder());
    QCOMPARE(before.size(), 6);
    js("shell.readyPage.from = 'telescope'");
    go("ready", false);
    picture("ready-opening");
    go("ready");
    STEP("source");
    QTRY_VERIFY(outlined("readySource"));
    next();
    STEP("folder");
    QTRY_VERIFY(outlined("chooseFolder"));
    picture("ready-folder");
    js(QStringLiteral("shell.readyPage.destination = '%1'").arg(m_work->filePath("MyWorks")));
    STEP("jpegs");
    js("shell.readyPage.jpegs = 'trash'");
    next();
    STEP("start");
    QTRY_VERIFY(body().contains("asks once more"));
    js("shell.readyPage.jpegs = 'separate'");
    QTRY_VERIFY(body().contains("Press Copy and sort"));
    QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
    picture("ready-start");
    press("startIntake");
    STEP("result");
    QTRY_VERIFY(outlined("readyResult"));
    picture("ready-result");
    QCOMPARE(contents(telescopeFolder()), before);
    QCOMPARE(contents(m_work->filePath("MyWorks"), { "*.fit" }).size(), 6);
    next();
    STEP("end");
    press("tipsShow");
    QCOMPARE(js("shell.page").toString(), QString("objects"));
    QVERIFY(m_app->appSettings.tipsSeen().contains("guide-ready"));
}

void TestPageGuides::sortOnThisComputer()
{
    startApp(true);
    js("shell.readyPage.from = 'telescope'");
    go("ready");
    STEP("source");
    QTRY_VERIFY(!m_app->seestarService.property("hasMyWorks").toBool());
    next();
    STEP("connect");
    js("shell.readyPage.from = 'computer'");
    STEP("folder");
    QVERIFY(QDir().mkpath(m_work->filePath("empty")));
    js(QStringLiteral("shell.readyPage.computerFolder = '%1'").arg(m_work->filePath("empty")));
    STEP("jpegs");
    next();
    STEP("siril");
    next();
    STEP("start");
    QTRY_VERIFY(body().contains("Change"));
    QTRY_VERIFY(outlined("chooseFolder"));
    photos(m_work->filePath("full/M 42_sub"), "M 42", 4);
    js(QStringLiteral("shell.readyPage.computerFolder = '%1'").arg(m_work->filePath("full")));
    QTRY_VERIFY(body().contains("Sort my photos"));
    QTRY_VERIFY(outlined("startIntake"));
    QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
    press("startIntake");
    STEP("result");
}

void TestPageGuides::copiedMeasurementsAreShown()
{
    const auto measure = [this](const QString &star, double hours) {
        MadeUpStars::Night night;
        night.name = star;
        night.hours = hours;
        const QByteArray text = MadeUpStars::file(night);
        QFile file(telescopeFolder() + "/MyWorks/Photometry/" + star + ".csv");
        return QDir().mkpath(QFileInfo(file).path()) && file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.flush()
            && file.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime);
    };
    const auto copy = [this](int files) {
        QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
        js("shell.readyPage.start()");
        QTRY_VERIFY(!m_app->photoIntake.property("working").toBool() && js("shell.readyPage.finished").toBool());
        QCOMPARE(js("photoIntake.result.copied").toInt(), files);
        QTRY_VERIFY(control("readyResult"));
    };
    const auto said = [this] { return control("readyResult")->property("body").toString(); };

    telescope(3);
    startApp(false);
    QTRY_VERIFY(m_app->seestarService.property("mountPath").toString().startsWith(m_dir.path()));
    js("shell.go('ready')");
    js(QStringLiteral("shell.readyPage.from = 'telescope'; shell.readyPage.destination = '%1'").arg(m_work->filePath("MyWorks")));
    copy(3);
    if (QTest::currentTestFailed()) return;
    QVERIFY2(!said().contains("measurement"), qPrintable(said()));

    QVERIFY(measure("Algol", 1) && measure("RR Lyr", 1));
    copy(2);
    if (QTest::currentTestFailed()) return;
    QVERIFY2(said().contains("2 star measurements were copied."), qPrintable(said()));
    picture("ready-measurements");

    QVERIFY(measure("Algol", 2));
    copy(1);
    if (QTest::currentTestFailed()) return;
    QVERIFY2(said().contains("1 star measurement was copied."), qPrintable(said()));

    copy(0);
    if (QTest::currentTestFailed()) return;
    QVERIFY2(!said().contains("measurement"), qPrintable(said()));
}

void TestPageGuides::photosStillBeingSaved()
{
    telescope(3, false);
    startApp(false);
    QTRY_VERIFY(m_app->seestarService.property("mountPath").toString().startsWith(m_dir.path()));
    js(QStringLiteral("shell.readyPage.from = 'telescope'; shell.readyPage.destination = '%1'").arg(m_work->filePath("MyWorks")));
    go("ready");
    STEP("source");
    QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
    press("startIntake");
    STEP("result");
    QVERIFY(body().contains("still saving"));
}

void TestPageGuides::stopAndCarryOn()
{
    telescope(2000);
    startApp(false);
    QTRY_VERIFY(m_app->seestarService.property("mountPath").toString().startsWith(m_dir.path()));
    js(QStringLiteral("shell.readyPage.from = 'telescope'; shell.readyPage.destination = '%1'").arg(m_work->filePath("MyWorks")));
    go("ready");
    STEP("source");
    QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
    press("startIntake");
    QTRY_COMPARE_WITH_TIMEOUT(key(), QString("working"), 15000);
    QVERIFY(m_app->photoIntake.property("working").toBool());
    m_app->photoIntake.cancel();
    STEP("stopped");
    QTRY_VERIFY(outlined("sortMore"));
    press("sortMore");
    QTRY_VERIFY(js("shell.readyPage.canStart").toBool());
    QVERIFY(tips()->property("shown").toBool());
    press("startIntake");
    QTRY_COMPARE_WITH_TIMEOUT(key(), QString("result"), 60000);
    QCOMPARE(contents(m_work->filePath("MyWorks"), { "*.fit" }).size(), 2000);
}

void TestPageGuides::foldersFromStartToFinish()
{
    startApp(false);
    go("folders");
    STEP("add");
    QTRY_VERIFY(outlined("addFolder"));
    photos(m_work->filePath("MyWorks/M 42/lights"), "M 42", 3);
    m_app->scanner.addDirectory(m_work->filePath("MyWorks"));
    m_app->scanner.scanDirectories();
    STEP("new");
    next();
    STEP("remove");
    QTRY_VERIFY(outlined("removeFolder-0"));
    next();
    STEP("end");
    QTRY_COMPARE(tips()->property("step").toMap().value("next").toString(), QString("objects"));
}

void TestPageGuides::bestPicksFromStartToFinish()
{
    startApp(false);
    go("best", false);
    QTRY_VERIFY(tips()->property("opening").toBool());
    press("tipsLater");
    QVERIFY(!tips()->property("shown").toBool());
    QVERIFY(QMetaObject::invokeMethod(tips(), "toggle"));
    STEP("month");
    QTRY_VERIFY(outlined("pickMonth"));
    next();
    STEP("choose");
    QTRY_VERIFY(outlined("picksGrid"));
    QVERIFY(QMetaObject::invokeMethod(control("picksGrid"), "choose", Q_ARG(QVariant, 0)));
    STEP("read");
    QTRY_VERIFY(outlined("objectDetail"));
    next();
    STEP("add");
    QVERIFY(body().contains("Tonight"));
    press("planObject");
    STEP("end");
    QVERIFY(body().contains("in your plan"));
    press("tipsShow");
    QCOMPARE(js("shell.page").toString(), QString("plan"));
}

void TestPageGuides::picksNeedAPlace()
{
    startApp(false, false);
    go("best");
    STEP("place");
    QTRY_VERIFY(outlined("findPlace"));
    next();
    QVERIFY(!tips()->property("shown").toBool());
    QVERIFY(!m_app->appSettings.tipsSeen().contains("guide-best"));
    go("all");
    STEP("place");
    QTRY_VERIFY(outlined("setPlace"));
    QVERIFY(js("shell.setLocation(35.2, -111.65)").toBool());
    STEP("night");
    go("best");
    STEP("month");
}

void TestPageGuides::planetsAndComets()
{
    startApp(true);
    go("moving");
    STEP("night");
    QTRY_VERIFY(outlined("pickNight"));
    next();
    QTRY_VERIFY(key() == "choose" || key() == "none");
    QTRY_VERIFY(key() == "none" || (control("picksGrid") && control("picksGrid")->property("count").toInt() > 0));
    if (key() == "none") return;
    QVERIFY(QMetaObject::invokeMethod(control("picksGrid"), "choose", Q_ARG(QVariant, 0)));
    QTRY_VERIFY(js("shell.plan.selectedObj !== null").toBool());
    STEP("read");
    QVERIFY(body().contains("very bright"));
}

void TestPageGuides::allObjectsFromStartToFinish()
{
    startApp(true);
    go("all");
    for (const char *step : { "night", "search", "hidden", "sort" }) {
        STEP(step);
        next();
    }
    STEP("choose");
    QTRY_VERIFY(js("plannerService.objects.entryCount()").toInt() > 0);
    QVERIFY(QMetaObject::invokeMethod(control("allObjects"), "choose", Q_ARG(QVariant, 0)));
    STEP("read");
    next();
    STEP("add");
    press("planObject");
    STEP("end");
}

void TestPageGuides::planFromStartToFinish()
{
    startApp(true);
    go("plan");
    STEP("night");
    QTRY_VERIFY(outlined("planGrid"));
    picture("plan-night");
    next();
    STEP("moon");
    next();
    STEP("choose");
    QTRY_VERIFY(outlined("planChoose"));
    press("tipsShow");
    QCOMPARE(js("shell.page").toString(), QString("all"));
    QTRY_VERIFY(js("plannerService.objects.entryCount()").toInt() > 0);
    js("shell.plan.choose(plannerService.objects.entryAt(0))");
    go("plan");
    STEP("add");
    QTRY_VERIFY(outlined("planAdd"));
    picture("plan-add");
    press("planAdd");
    STEP("time");
    QTRY_VERIFY(outlined("add-time"));
    press("add-time");
    STEP("minute");
    QTRY_VERIFY(outlined(QStringLiteral("start-t%1").arg(js("schedulerService.timesForDate(shell.plan.currentNightDateStr)[0].id").toInt())));
    picture("plan-minute");
    next();
    STEP("dark");
    QTRY_VERIFY(outlined("night-limits"));
    next();
    STEP("remove");
    next();
    STEP("days");
    QTRY_VERIFY(outlined("planDensity"));
    js("shell.plan.calendarDensity = 'Detailed'");
    STEP("drag");
    picture("plan-drag");
    next();
    STEP("end");
    press("tipsNext");
    QVERIFY(!tips()->property("shown").toBool());
    QVERIFY(m_app->appSettings.tipsSeen().contains("done-plan"));
}

void TestPageGuides::planNeedsAPlace()
{
    startApp(false, false);
    go("plan");
    STEP("place");
    QTRY_VERIFY(outlined("planPlace"));
    press("planPlace");
    QTRY_VERIFY(js("shell.locationDialog.visible").toBool());
    QVERIFY(js("shell.setLocation(35.2, -111.65)").toBool());
    js("shell.locationDialog.close()");
    STEP("night");
    QCOMPARE(js("shell.page").toString(), QString("plan"));
}

void TestPageGuides::myViewAndSkyMap()
{
    startApp(true);
    go("view");
    STEP("directions");
    QTRY_VERIFY(outlined("viewDirections"));
    next();
    STEP("height");
    next();
    STEP("use");
    js("shell.plan.viewFilterEnabled = true");
    STEP("light");
    QTRY_VERIFY(outlined("viewLight"));
    next();
    STEP("end");
    go("sky");
    STEP("night");
    QTRY_VERIFY(outlined("skyNight"));
    next();
    STEP("look");
    next();
    STEP("choose");
    js("shell.plan.choose(plannerService.objects.entryAt(0))");
    STEP("reset");
    next();
    STEP("end");
}

void TestPageGuides::toolsFollowWhatIsThere()
{
    startApp(true);
    go("reports");
    STEP("empty");
    go("filetools");
    STEP("folder");
    QTRY_VERIFY(outlined("toolsNoFolders"));
    photos(m_work->filePath("MyWorks/M 42/lights"), "M 42", 3);
    m_app->scanner.addDirectory(m_work->filePath("MyWorks"));
    STEP("know");
    go("filetools");
    m_app->scanner.scanDirectories();
    QTRY_COMPARE(js("shell.gallery.count").toInt(), 1);
    const auto before = contents(m_work->path());
    for (const char *step : { "know", "siril", "stacked", "jpegs", "empty" }) {
        STEP(step);
        next();
    }
    STEP("end");
    go("activity");
    STEP("read");
    go("settings");
    for (const char *step : { "language", "clock", "advanced", "photos", "web", "updates", "seestar" }) {
        STEP(step);
        next();
    }
    STEP("save");
    QCOMPARE(contents(m_work->path()), before);
}

void TestPageGuides::lightCurvesFromStartToFinish()
{
    startApp(false);
    stars();
    go("lightcurves", false);
    QTRY_VERIFY(tips()->property("opening").toBool());
    picture("curves-opening");
    press("tipsBegin");
    STEP("choose");
    QTRY_VERIFY(outlined("curveStars"));
    QTRY_VERIFY(control("curveStar-1"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, control("curveStar-1")->mapToScene({ 40, 90 }).toPoint());
    QTRY_VERIFY(control("curveNight"));
    QTRY_COMPARE(tips()->property("usable").toList().size(), 8);
    picture("curves-choose");
    next();
    const std::pair<const char *, const char *> steps[] = { { "night", "curveNight" }, { "graph", "curveGraph" }, { "magnitude", "curveGraph" },
                                                             { "sentence", "curveSentence" }, { "weak", "curveGraph" }, { "clouds", "curveGraph" } };
    for (const auto &[step, point] : steps) {
        STEP(step);
        QTRY_VERIFY2(outlined(point), step);
        picture(QStringLiteral("curves-") + step);
        next();
    }
    STEP("end");
    picture("curves-end");
    press("tipsShow");
    QCOMPARE(js("shell.page").toString(), QString("ready"));
    QVERIFY(m_app->appSettings.tipsSeen().contains("done-lightcurves"));
}

void TestPageGuides::lightCurvesWithoutMeasurements()
{
    startApp(true);
    go("lightcurves");
    STEP("empty");
    QTRY_VERIFY(outlined("curvesCopy"));
    picture("curves-empty");
    next();
    QVERIFY(!tips()->property("shown").toBool());
    QVERIFY(!m_app->appSettings.tipsSeen().contains("guide-lightcurves"));
    stars();
    QTRY_VERIFY(!control("curvesCopy"));
    go("ready", false);
    go("lightcurves");
    STEP("choose");
    QTRY_VERIFY(outlined("curveStars"));
}

void TestPageGuides::lightCurvesOfOneNight()
{
    startApp(false);
    stars(1);
    go("lightcurves");
    STEP("choose");
    QTRY_VERIFY(!control("curveNight"));
    QTRY_COMPARE(tips()->property("usable").toList().size(), 7);
    next();
    STEP("graph");
}

void TestPageGuides::lightCurvesInAdvanced()
{
    startApp(true);
    stars(1);
    go("lightcurves");
    for (const char *step : { "choose", "graph", "magnitude", "sentence", "weak", "clouds" }) {
        STEP(step);
        next();
    }
    STEP("views");
    QTRY_VERIFY(outlined("curveView"));
    picture("curves-views");
    next();
    STEP("save");
    QTRY_VERIFY(outlined("curveSave"));
    picture("curves-save");
    next();
    STEP("end");
    m_app->appSettings.setAdvanced(false);
    QTRY_COMPARE(tips()->property("parts").toStringList().size(), 2);
    STEP("end");
}

void TestPageGuides::startGlow(bool advanced, const QStringList &seen)
{
    m_app.reset();
    m_glow = std::make_unique<GlowStandIn>();
    startApp(advanced);
    m_app->appSettings.setLanguage("en");
    m_app->appSettings.setTipsSeen(seen);
}

void TestPageGuides::combined()
{
    using namespace SyntheticFits;
    const int W = 360, H = 640;
    for (const char *kind : { "glow", "clean", "only" }) {
        const QString path = m_work->filePath(QStringLiteral("Stacked_M 42_%1.fit").arg(QLatin1String(kind)));
        if (QFile::exists(path)) continue;
        const bool light = qstrcmp(kind, "clean") != 0, stars = qstrcmp(kind, "only") != 0;
        QRandomGenerator random(5);
        std::vector<float> px(size_t(W) * H * 3);
        const double tint[3] = { 1.5, 0.8, 1.0 }, lamp[3] = { 900, 520, 260 };
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                for (int c = 0; c < 3; ++c) {
                    const double u = double(x) / W, v = double(y) / H, away = std::hypot(x - W * 0.5, y - H * 0.5) / 45.0;
                    double value = 800 + (light ? lamp[c] * (0.25 * v + std::exp(-(u * u + (1 - v) * (1 - v)) * 3.5)) : 0);
                    if (stars) value += tint[c] * 700 * std::exp(-away * away) * (1 + 0.4 * std::sin(x * 0.09) * std::cos(y * 0.07)) + (random.generateDouble() + random.generateDouble() - 1) * 24;
                    px[(size_t(c) * H + y) * W + x] = float(value);
                }
        for (int n = 0; stars && n < 160; ++n) {
            const double sx = random.generateDouble() * W, sy = random.generateDouble() * H, peak = 300 + 9000 * std::pow(random.generateDouble(), 5);
            for (int y = std::max(0, int(sy) - 4); y < std::min(H, int(sy) + 5); ++y)
                for (int x = std::max(0, int(sx) - 4); x < std::min(W, int(sx) + 5); ++x)
                    for (int c = 0; c < 3; ++c) px[(size_t(c) * H + y) * W + x] += float(peak * std::exp(-((x - sx) * (x - sx) + (y - sy) * (y - sy)) / 2.6));
        }
        QByteArray header = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", "3") + numberCard("NAXIS1", QString::number(W))
                          + numberCard("NAXIS2", QString::number(H)) + numberCard("NAXIS3", "3") + textCard("ROWORDER", "TOP-DOWN")
                          + textCard("OBJECT", "M 42") + numberCard("STACKCNT", "80") + textCard("CREATOR", "Meridian") + card("END");
        padToBlock(header, ' ');
        QByteArray data(qsizetype(px.size()) * 4, Qt::Uninitialized);
        for (size_t i = 0; i < px.size(); ++i) qToBigEndian<float>(px[i], data.data() + i * 4);
        padToBlock(data, '\0');
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(header + data) > 0);
    }
    const QString path = m_work->filePath("Stacked_M 42_glow.fit");
    js(QStringLiteral("shell.viewerManager.openInList('%1', ['%1']); shell.go('viewer')").arg(path));
    QTRY_VERIFY(control("glowMode-auto"));
    QTRY_VERIFY(control("viewerImage") && control("viewerImage")->property("current").toBool());
    QCOMPARE(m_glow->path(), path);
}

void TestPageGuides::finishingACombinedPicture()
{
    startGlow(true);
    combined();
    QTRY_VERIFY(opening());
    press("tipsBegin");
    STEP("finish");
    QVERIFY(body().contains("light pollution"));
    QTRY_COMPARE(js("shell.tips.numbered.keys.join()").toString(), QString("finish,check,tools,trim"));
    QCOMPARE(tips()->property("parts").toStringList(), QStringList({ "Finish it", "Look at it", "Save it" }));
    press("finishPicture");
    STEP("check");
    QTRY_VERIFY(outlined("glowMode"));
    QVERIFY(body().contains("is on Automatic"));
    picture("viewer-check");
    press("glowMode-strong");
    QTRY_VERIFY(body().contains("chose Gentle or Strong yourself"));
    m_glow->setMode("off");
    QTRY_VERIFY(body().contains("Choose Automatic"));
    m_glow->setMode("auto");
    m_glow->warning = "The brightness of this picture changes in sharp steps.";
    m_glow->fresh();
    QTRY_VERIFY(control("glowWarning"));
    QTRY_COMPARE(tips()->property("numbers").toStringList(), QStringList({ "finish", "check", "tools", "trim" }));
    next();
    STEP("stays");
    QTRY_VERIFY(outlined("glowWarning"));
    m_glow->warning.clear();
    m_glow->fresh();
    STEP("tools");
    QTRY_VERIFY(outlined("glowTools"));
    next();
    STEP("trim");
    next();
    STEP("zoom");
    next();
    STEP("sliders");
    next();
    js("shell.viewerManager.reusedViewer.glowPanel.open = true");
    QTRY_VERIFY(control("glowSection"));
    STEP("save");
    QTRY_VERIFY(outlined("savePicture"));
    {
        QQuickItem *view = control("viewerControls"), *button = control("savePicture");
        QTRY_VERIFY(view->isAncestorOf(button));
        QTRY_VERIFY(QRectF(0, 0, view->width(), view->height()).contains(button->mapRectToItem(view, QRectF(0, 0, button->width(), button->height()))));
    }
    next();
    STEP("siril");
    QTRY_VERIFY(outlined("glowSave"));
    picture("viewer-siril");
    m_glow->setMode("off");
    QTRY_VERIFY(key() != "siril");
    STEP("end");
    QVERIFY(body().contains("still has everything in it"));
    QVERIFY(!m_glow->calls.contains("save"));
}

void TestPageGuides::glowGuideStepByStep()
{
    startGlow(true, { "guide-viewer", "guide-glow" });
    combined();
    openTools();
    QCOMPARE(showing(), QString("viewer"));
    QVERIFY(!tips()->property("shown").toBool());
    press("glowGuide");
    QCOMPARE(showing(), QString("glow"));
    STEP("on");
    QTRY_VERIFY(outlined("glowMode"));
    QVERIFY(tips()->property("waiting").toBool());
    press("glowMode-auto");
    STEP("see");
    QTRY_VERIFY(outlined("glowView"));
    QCOMPARE(tips()->property("parts").toStringList(), QStringList({ "Protect your object", "Set the shape" }));
    press("glowView-glow");
    picture("glow-see");
    next();
    STEP("protect");
    QTRY_VERIFY(outlined("glowProtect"));
    QVERIFY(body().contains("already leaves out"));
    m_glow->addCircle(0.3, 0.3, 0.1);
    STEP("points");
    QTRY_VERIFY(outlined("glowPoints"));
    QVERIFY(body().startsWith("Turn on"));
    press("glowView-picture");
    js("shell.viewerManager.reusedViewer.glowPanel.showPoints = true");
    QTRY_VERIFY(body().startsWith("The points on the picture"));
    picture("glow-points");
    next();
    STEP("add");
    QTRY_VERIFY(outlined("viewerPicture"));
    next();
    STEP("shape");
    QTRY_VERIFY(outlined("glowShape"));
    next();
    STEP("compare");
    press("tipsBack");
    STEP("shape");
    press("glowShape-flexible");
    QTRY_COMPARE(m_glow->settings().value("shape").toString(), QString("flexible"));
    next();
    STEP("smooth");
    QTRY_VERIFY(outlined("glow-smoothness"));
    picture("glow-smooth");
    next();
    STEP("compare");
    press("glowView-both");
    picture("glow-compare");
    next();
    STEP("end");
    QTRY_VERIFY(outlined("glowReset"));
    const QStringList calls = m_glow->calls;
    next();
    QVERIFY(seen("done-glow"));
    QCOMPARE(showing(), QString("viewer"));
    QCOMPARE(m_glow->calls, calls);
    press("glowGuide");
    STEP("see");
    press("glowTools");
    STEP("open");
    QTRY_VERIFY(outlined("glowTools"));
    openTools();
    STEP("see");
    press("guideButton");
    QCOMPARE(showing(), QString("viewer"));
    QVERIFY(!tips()->property("shown").toBool());
}

void TestPageGuides::glowGuideComesOnce()
{
    startGlow(true);
    combined();
    QTRY_VERIFY(opening());
    QCOMPARE(showing(), QString("viewer"));
    openTools();
    QTRY_COMPARE(showing(), QString("glow"));
    QTRY_VERIFY(opening());
    QVERIFY(tips()->findChild<QObject *>("tipsBody")->property("text").toString().startsWith("At the end"));
    picture("glow-opening");
    press("glowTools");
    QTRY_COMPARE(showing(), QString("viewer"));
    QVERIFY(!seen("guide-glow") && !seen("guide-viewer"));
    openTools();
    QTRY_COMPARE(showing(), QString("glow"));
    js("shell.go('ready')");
    QTRY_COMPARE(showing(), QString("ready"));
    js("shell.go('viewer')");
    QTRY_COMPARE(showing(), QString("glow"));
    QTRY_VERIFY(opening());
    press("tipsLater");
    QCOMPARE(showing(), QString("viewer"));
    QVERIFY(seen("guide-glow") && !seen("done-glow") && !seen("guide-viewer"));
    QTRY_VERIFY(opening());
    press("glowTools");
    openTools();
    QTest::qWait(300);
    QCOMPARE(showing(), QString("viewer"));

    startGlow(true, { "guides-off" });
    combined();
    openTools();
    QTest::qWait(300);
    QCOMPARE(showing(), QString("viewer"));
    QVERIFY(!tips()->property("shown").toBool());
}

void TestPageGuides::glowGuideLeavesTheOtherAlone()
{
    startGlow(true);
    combined();
    QTRY_VERIFY(opening());
    press("tipsBegin");
    STEP("finish");
    press("finishPicture");
    STEP("check");
    openTools();
    QTest::qWait(300);
    QCOMPARE(showing(), QString("viewer"));
    QCOMPARE(key(), QString("check"));
    press("glowGuide");
    QCOMPARE(showing(), QString("glow"));
    STEP("see");
    press("tipsClose");
    QCOMPARE(showing(), QString("viewer"));
    STEP("check");
    QVERIFY(!seen("guide-viewer"));
    press("glowGuide");
    m_app->appSettings.setAdvanced(false);
    STEP("reason");
    js("shell.showTips()");
    QTRY_COMPARE(showing(), QString("viewer"));
    QTRY_VERIFY(opening());
}

void TestPageGuides::glowGuideInSimple()
{
    startGlow(false, { "guide-viewer" });
    combined();
    QVERIFY(!control("glowTools") && !control("glowGuide"));
    js("shell.startGuide('glow')");
    QCOMPARE(showing(), QString("glow"));
    STEP("choose");
    QTRY_VERIFY(outlined("glowMode"));
    press("glowMode-auto");
    STEP("reason");
    QTRY_VERIFY(outlined("glowReason"));
    next();
    STEP("compare");
    QTRY_VERIFY(outlined("glowBefore"));
    next();
    STEP("end");
    QTRY_VERIFY(outlined("glowSave"));
    next();
    QVERIFY(seen("done-glow"));
}

void TestPageGuides::glowGuideFromHelp()
{
    startGlow(true, { "guides-off" });
    js("shell.go('help')");
    QQuickItem *help = nullptr;
    const auto inHelp = [&](const QString &name) {
        QQuickItem *found = nullptr;
        walk(m_app->window()->contentItem(), true, [&](QQuickItem *item) { if (item->objectName() == name) found = item; });
        return found;
    };
    QTRY_VERIFY(help = inHelp("helpPage"));
    const QVariantList topics = help->property("topics").toList();
    int glow = -1, finishing = -1, guides = -1;
    for (int i = 0; i < topics.size(); ++i) {
        const QVariantMap topic = topics[i].toMap();
        if (topic.value("guide") == "glow") glow = i;
        if (topic.value("title") == "Finishing and saving") finishing = i;
        if (topic.value("guides").toBool()) guides = i;
    }
    QCOMPARE(glow, finishing + 1);
    help->setProperty("currentIndex", finishing);
    QTRY_VERIFY(!inHelp("helpShowMe"));
    picture("help-finishing");
    help->setProperty("currentIndex", guides);
    QTRY_VERIFY(inHelp("startGuide-glow"));
    help->setProperty("currentIndex", glow);
    QTRY_VERIFY(inHelp("helpShowMe"));
    picture("help-glow");
    QVERIFY(QMetaObject::invokeMethod(inHelp("helpShowMe"), "clicked"));
    QTRY_COMPARE(js("shell.page").toString(), QString("viewer"));
    QCOMPARE(showing(), QString("glow"));
    STEP("pick");
    press("tipsShow");
    QCOMPARE(js("shell.page").toString(), QString("objects"));
    combined();
    STEP("open");
    QTRY_VERIFY(outlined("glowTools"));
    openTools();
    STEP("on");

    QImage jpeg(300, 200, QImage::Format_RGB32);
    jpeg.fill(QColor(20, 20, 40));
    const QString path = m_work->filePath("M 42.jpg");
    QVERIFY(jpeg.save(path));
    js(QStringLiteral("shell.viewerManager.openInList('%1', ['%1'])").arg(path));
    STEP("cannot");
    QVERIFY(body().contains("FITS"));
}

void TestPageGuides::glowGuideFits_data()
{
    QTest::addColumn<QString>("language");
    for (const char *language : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" }) QTest::newRow(language) << QString(language);
}

void TestPageGuides::glowGuideFits()
{
    QFETCH(QString, language);
    const WiderText wide(112);
    for (const bool advanced : { false, true }) {
        startGlow(advanced);
        m_app->language.setProperty("current", language);
        combined();
        js("shell.viewerManager.reusedViewer.finish = true");
        m_glow->setMode("auto");
        m_glow->set("shape", "flexible");
        m_glow->warning = "The brightness of this picture changes in sharp steps, for example where photos were joined. Those steps cannot be removed here.";
        m_glow->fresh();
        if (advanced) {
            openTools();
            js("shell.viewerManager.reusedViewer.glowPanel.showPoints = true");
        }
        for (const auto &[guide, size] : { std::pair("glow", QSize(800, 600)), std::pair("glow", QSize(900, 600)), std::pair("glow", QSize(1280, 800)),
                                          std::pair("viewer", QSize(800, 600)), std::pair("viewer", QSize(900, 600)), std::pair("viewer", QSize(1280, 800)) }) {
            if (!advanced && qstrcmp(guide, "viewer") == 0) continue;
            m_app->window()->resize(size);
            js(QStringLiteral("shell.startGuide('%1')").arg(QLatin1String(guide)));
            QTest::qWait(300);
            const QStringList keys = js("shell.tips.usable.map(function(s) { return s.key })").toStringList();
            QVERIFY2(keys.size() >= 3, qPrintable(keys.join(' ')));
            for (const QString &step : keys) {
                js(QStringLiteral("shell.tips.move('%1')").arg(step));
                STEP(step);
                QTest::qWait(30);
                const QString name = QStringLiteral("%1/%2 %3").arg(QLatin1String(guide), step).arg(size.width());
                QVERIFY2(tips()->property("numbers").toList().size() <= 5, qPrintable(name));
                const qreal high = tips()->property("implicitHeight").toReal();
                QVERIFY2(high <= size.height() * 0.3, qPrintable(name + " " + QString::number(high)));
                QTRY_VERIFY2(js("(function() { var p = [].concat(shell.tips.step.point || [])[0]; return p === undefined || shell.tips.target !== null && shell.tips.target.objectName === p })()").toBool(), qPrintable(name));
                for (const char *text : { "tipsTitle", "tipsBody" }) {
                    auto *item = tips()->findChild<QQuickItem *>(text);
                    QVERIFY2(!item->property("truncated").toBool() && item->property("contentWidth").toReal() <= item->width() + 1, qPrintable(name + " " + text));
                }
                auto *target = tips()->property("target").value<QQuickItem *>();
                if (!tips()->property("step").toMap().contains("point") || !target || target->objectName() == "viewerPicture") continue;
                for (QQuickItem *view = target->parentItem(); view; view = view->parentItem()) {
                    if (!view->inherits("QQuickFlickable")) continue;
                    const auto inSight = [&] {
                        const QRectF area = target->mapRectToItem(view, QRectF(0, 0, target->width(), target->height()));
                        return area.top() >= -1 && (area.bottom() <= view->height() + 1 || area.height() > view->height());
                    };
                    QTRY_VERIFY2_WITH_TIMEOUT(inSight(), qPrintable(QStringLiteral("%1 is out of sight: from %2, %3 high, room %4").arg(name).arg(target->mapToItem(view, QPointF()).y()).arg(target->height()).arg(view->height())), 2000);
                }
            }
            js("shell.tips.pause()");
        }
    }
}

void TestPageGuides::guidesFit_data()
{
    QTest::addColumn<QString>("language");
    QTest::addColumn<QSize>("size");
    for (const char *language : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" })
        for (const QSize &size : { QSize(800, 600), QSize(1280, 800) })
            QTest::addRow("%s %d", language, size.width()) << QString(language) << size;
    QTest::newRow("en 900") << QString("en") << QSize(900, 600);
    QTest::newRow("de 900") << QString("de") << QSize(900, 600);
}

void TestPageGuides::guidesFit()
{
    QFETCH(QString, language);
    QFETCH(QSize, size);
    const WiderText wide(112);
    startApp(true);
    m_app->language.setProperty("current", language);
    m_app->window()->resize(size);
    QTRY_VERIFY(js("plannerService.objects.entryCount()").toInt() > 0);
    js("shell.plan.choose(plannerService.objects.entryAt(0)); shell.plan.togglePlanned()");
    js("(function() { var d = shell.plan.currentNightDateStr, n = schedulerService.nightOf(d);"
       "schedulerService.addTime(d, shell.plan.selectedObj.name, n.fromMs + 3600000, n.fromMs + 7200000) })()");
    go("lightcurves", false);
    QCOMPARE(key(), QString("empty"));
    QTRY_VERIFY2_WITH_TIMEOUT(tips()->property("implicitHeight").toReal() <= 190, qPrintable(QString::number(tips()->property("implicitHeight").toReal())), 1000);
    stars();
    js("shell.go('lightcurves')");
    QTRY_VERIFY(control("curveStars"));
    control("curveStars")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    QTRY_VERIFY(control("curveNight"));
    for (const QString &page : simplePages + advancedPages) {
        go(page, false);
        QTest::qWait(400);
        QTRY_VERIFY2_WITH_TIMEOUT(tips()->property("implicitHeight").toReal() <= 190, qPrintable(page + " " + QString::number(tips()->property("implicitHeight").toReal())), 1000);
        if (tips()->property("opening").toBool()) press("tipsBegin");
        const int steps = tips()->property("usable").toList().size();
        for (int i = 0; i < steps; ++i) {
            const QString name = page + "/" + key();
            QTest::qWait(20);
            QTRY_VERIFY2_WITH_TIMEOUT(tips()->property("implicitHeight").toReal() <= 190, qPrintable(name + " " + QString::number(tips()->property("implicitHeight").toReal())), 1000);
            for (const char *text : { "tipsTitle", "tipsBody" }) {
                auto *item = tips()->findChild<QQuickItem *>(text);
                const auto fits = [item] { return !item->property("truncated").toBool() && item->property("contentWidth").toReal() <= item->width() + 1; };
                QTRY_VERIFY2_WITH_TIMEOUT(fits(), qPrintable(QString("%1 %2: text %3 wide, room %4, truncated %5").arg(name, QLatin1String(text))
                    .arg(item->property("contentWidth").toReal()).arg(item->width()).arg(item->property("truncated").toBool())), 1000);
            }
            if (tips()->property("at").toInt() == steps - 1) break;
            next();
        }
    }
}

QTEST_MAIN(TestPageGuides)
#include "tst_pageguides.moc"
