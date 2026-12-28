#include "../madeupstars.h"
#include "../syntheticfits.h"
#include "guidesapp.h"

#include <QCryptographicHash>
#include <QDirIterator>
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
    void guidesFit_data();
    void guidesFit();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<QTemporaryDir> m_work;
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
    m_app = std::make_unique<GuidesApp>(telescopeFolder());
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

void TestPageGuides::guidesFit_data()
{
    QTest::addColumn<QString>("language");
    QTest::addColumn<QSize>("size");
    for (const char *language : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" })
        for (const QSize &size : { QSize(800, 600), QSize(1280, 800) })
            QTest::addRow("%s %d", language, size.width()) << QString(language) << size;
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
