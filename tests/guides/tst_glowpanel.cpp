#include "guidesapp.h"
#include "glowstandin.h"
#include "tips.h"
#include "../syntheticfits.h"

#include <QApplication>
#include <QFontDatabase>
#include <QQmlProperty>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestGlowPanel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void hiddenWithoutTheService();
    void simpleChoice();
    void finishingTurnsItOn();
    void finishedInTwoWindows_data();
    void finishedInTwoWindows();
    void leavingAFinishedPicture();
    void resetPutsItBack();
    void beforeAndAfter();
    void jpegsAreGreyedOut();
    void saving();
    void savingFromTheTelescope();
    void toolsFold();
    void roomForTheTools_data();
    void roomForTheTools();
    void tabbingThroughThePanel();
    void everyToolDoesItsJob();
    void backToAutomaticAsksFirst();
    void glowOnly();
    void sideBySide();
    void zoomStaysWhenTheLookChanges();
    void onlyTheNewestPictureCounts();
    void pointsLandInTheRightPlace_data();
    void pointsLandInTheRightPlace();
    void movingThePicture();
    void pointsWithTheMouse();
    void areasWithTheMouse();
    void outlinesWithTheMouse();
    void drawing();
    void withTheKeyboard();
    void areasWithTheKeyboard();
    void arrowKeysOnSliders();
    void twoWindows();
    void everythingHasATip();
    void nothingIsCutOff_data();
    void nothingIsCutOff();
    void pictures();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<GlowStandIn> m_glow;
    std::unique_ptr<GuidesApp> m_app;
    QMap<QString, QMap<QString, QString>> m_tips;

    void start(bool advanced, bool service = true);
    void open(const QString &name = "M 42_glow.fit");
    void unfold(bool points = false);
    QVariant js(const QString &code) const;
    QVariant viewer(const QString &code) const { return js("shell.viewerManager.reusedViewer." + code); }
    QQuickItem *item(const QString &name) const { return seek(m_app->window()->contentItem(), name); }
    static QQuickItem *seek(QQuickItem *from, const QString &name);
    static void all(QQuickItem *from, const std::function<void(QQuickItem *)> &visit);
    void reveal(QQuickItem *one) const;
    void press(const QString &name);
    QPoint spot(double x, double y) const;
    void drag(const QPoint &from, const QPoint &to);
    void shown() const;
    QVariantMap last(const QVariantList &list) const { return list.isEmpty() ? QVariantMap() : list.last().toMap(); }
    QVariantMap byId(const QVariantList &list, int id) const;
    void shot(const QString &name);
};

void TestGlowPanel::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_glowpanel");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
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

    using namespace SyntheticFits;
    const int W = 540, H = 960;
    for (const char *kind : { "M 42_glow", "M 42_clean", "M 42_only", "M 31_glow", "M 31_clean", "M 31_only" }) {
        const QString name = kind;
        QRandomGenerator random(5);
        std::vector<std::array<float, 3>> px(size_t(W) * H);
        const bool light = !name.contains("clean"), stars = !name.contains("only");
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                for (int c = 0; c < 3; ++c) {
                    const double u = double(x) / W, v = double(y) / H;
                    const double far = std::hypot(x - W * 0.5, (y - H * 0.5)) / 60.0;
                    const double tint[3] = { 1.5, 0.8, 1.0 }, lamp[3] = { 900, 520, 260 };
                    double value = 800 + (light ? lamp[c] * (0.25 * v + std::exp(-(u * u + (1 - v) * (1 - v)) * 3.5)) : 0);
                    if (stars) value += tint[c] * 700 * std::exp(-far * far) * (1 + 0.4 * std::sin(x * 0.09) * std::cos(y * 0.07)) + (random.generateDouble() + random.generateDouble() - 1) * 24;
                    if (x < 14 || y < 18) value = 0;
                    px[size_t(y) * W + x][size_t(c)] = float(value);
                }
        for (int n = 0; stars && n < 260; ++n) {
            const double sx = random.generateDouble() * W, sy = random.generateDouble() * H, peak = 300 + 9000 * std::pow(random.generateDouble(), 5);
            for (int y = std::max(18, int(sy) - 5); y < std::min(H, int(sy) + 6); ++y)
                for (int x = std::max(14, int(sx) - 5); x < std::min(W, int(sx) + 6); ++x)
                    for (int c = 0; c < 3; ++c) px[size_t(y) * W + x][size_t(c)] += float(peak * std::exp(-((x - sx) * (x - sx) + (y - sy) * (y - sy)) / 2.6));
        }
        QByteArray header = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", "3") + numberCard("NAXIS1", QString::number(W))
                          + numberCard("NAXIS2", QString::number(H)) + numberCard("NAXIS3", "3") + textCard("ROWORDER", "TOP-DOWN")
                          + textCard("OBJECT", name.left(4)) + numberCard("STACKCNT", "80") + textCard("CREATOR", "Meridian") + card("END");
        padToBlock(header, ' ');
        QByteArray data(qsizetype(W) * H * 12, Qt::Uninitialized);
        for (int c = 0; c < 3; ++c)
            for (size_t i = 0; i < px.size(); ++i) qToBigEndian<float>(px[i][size_t(c)], data.data() + (size_t(c) * px.size() + i) * 4);
        padToBlock(data, '\0');
        QFile file(m_dir.filePath(name + ".fit"));
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(header + data) > 0);
    }
    QImage jpeg(300, 200, QImage::Format_RGB32);
    jpeg.fill(QColor(20, 20, 40));
    QVERIFY(jpeg.save(m_dir.filePath("M 42.jpg")));
}

void TestGlowPanel::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    GlowPictures::clear();
}

void TestGlowPanel::cleanup()
{
    m_app.reset();
    m_glow.reset();
}

void TestGlowPanel::start(bool advanced, bool service)
{
    m_app.reset();
    QSettings().clear();
    {
        QSettings kept;
        kept.setValue("firstRun/consentAccepted", true);
        kept.setValue("firstRun/consentVersion", 3);
        kept.setValue("location/pinned", true);
        kept.setValue("location/latitude", 35.2);
        kept.setValue("location/longitude", -111.65);
        kept.setValue("app/tipsSeen", QStringList { "guides-off" });
    }
    m_glow = std::make_unique<GlowStandIn>();
    m_app = std::make_unique<GuidesApp>(QString(), [&](QQmlApplicationEngine &engine) {
        engine.addImageProvider(QStringLiteral("fitsprovider"), new GlowPictures);
        if (service) engine.rootContext()->setContextProperty("skyGlow", m_glow.get());
    });
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    m_app->appSettings.setAdvanced(advanced);
    m_app->appSettings.setLanguage("en");
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
    m_app->window()->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_app->window()));
}

void TestGlowPanel::open(const QString &name)
{
    js(QString("shell.viewerManager.openInList('%1', ['%1', '%2'])").arg(m_dir.filePath(name), m_dir.filePath("M 31_glow.fit")));
    QTRY_VERIFY(item("viewerPicture"));
    shown();
}

void TestGlowPanel::shown() const
{
    QTest::qWait(20);
    QTRY_VERIFY(item("viewerImage") && item("viewerImage")->property("current").toBool());
    QTest::qWait(20);
}

void TestGlowPanel::unfold(bool points)
{
    if (!item("glowSection")) press("glowTools");
    QTRY_VERIFY(item("glowSection"));
    if (!points) return;
    if (!item("glowPoints")->property("checked").toBool()) press("glowPoints");
    shown();
    QTRY_VERIFY(item("glowOverlay"));
}

QVariant TestGlowPanel::js(const QString &code) const
{
    QObject *root = m_app->engine.rootObjects().first();
    QQmlExpression expression(qmlContext(root), root, code);
    const QVariant value = expression.evaluate();
    if (expression.hasError()) QTest::qFail(qPrintable(code + ": " + expression.error().toString()), __FILE__, __LINE__);
    return value;
}

void TestGlowPanel::all(QQuickItem *from, const std::function<void(QQuickItem *)> &visit)
{
    if (!from->isVisible()) return;
    visit(from);
    for (QQuickItem *child : from->childItems()) all(child, visit);
}

QQuickItem *TestGlowPanel::seek(QQuickItem *from, const QString &name)
{
    QQuickItem *found = nullptr;
    all(from, [&](QQuickItem *one) { if (!found && one->objectName() == name) found = one; });
    return found;
}

void TestGlowPanel::reveal(QQuickItem *one) const
{
    for (QQuickItem *view = one->parentItem(); view; view = view->parentItem()) {
        if (!view->inherits("QQuickFlickable")) continue;
        const double top = one->mapToItem(view->property("contentItem").value<QQuickItem *>(), QPointF()).y();
        const double most = std::max(0.0, view->property("contentHeight").toDouble() - view->height());
        view->setProperty("contentY", std::clamp(top - (view->height() - one->height()) / 2, 0.0, most));
        QTest::qWait(20);
        return;
    }
}

void TestGlowPanel::press(const QString &name)
{
    QQuickItem *one = item(name);
    QVERIFY2(one, qPrintable(name));
    QPointF at;
    for (int still = 0, tries = 0; still < 2 && tries < 50; ++tries) {
        reveal(one);
        QTest::qWait(15);
        const QPointF now = one->mapToScene({ std::min(20.0, one->width() / 2), one->height() / 2 });
        still = now == at ? still + 1 : 0;
        at = now;
    }
    for (QQuickItem *view = one->parentItem(); view; view = view->parentItem())
        if (view->clip()) QVERIFY2(view->contains(view->mapFromScene(at)), qPrintable(name + " is out of sight"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, at.toPoint());
    QTest::qWait(20);
}

QPoint TestGlowPanel::spot(double x, double y) const
{
    QQuickItem *picture = item("viewerImage");
    return picture->mapToScene({ x * picture->width(), y * picture->height() }).toPoint();
}

void TestGlowPanel::drag(const QPoint &from, const QPoint &to)
{
    QQuickWindow *window = m_app->window();
    QTest::mouseMove(window, from);
    QTest::mousePress(window, Qt::LeftButton, {}, from);
    for (int n = 1; n <= 12; ++n) {
        QTest::mouseMove(window, from + (to - from) * n / 12.0);
        QTest::qWait(4);
    }
    QTest::mouseRelease(window, Qt::LeftButton, {}, to);
    QTest::qWait(20);
}

QVariantMap TestGlowPanel::byId(const QVariantList &list, int id) const
{
    for (const QVariant &one : list) if (one.toMap()["id"].toInt() == id) return one.toMap();
    return {};
}

void TestGlowPanel::shot(const QString &name)
{
    const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS");
    if (folder.isEmpty()) return;
    QTest::qWait(250);
    QVERIFY(m_app->window()->grabWindow().save(folder + '/' + name + ".png"));
}

void TestGlowPanel::hiddenWithoutTheService()
{
    start(true, false);
    open();
    for (const char *name : { "glowMode-off", "glowBefore", "glowSave", "glowTools", "glowReason" }) QVERIFY2(!item(name), name);
    QCOMPARE(viewer("look").toString(), QString("auto=1&d=0&b=0.000&c=1.000&g=1.000&s=1.000"));
    press("finishPicture");
    QVERIFY(item("glow"));
    QCOMPARE(viewer("look").toString(), QString("auto=1&d=0&b=0.000&c=1.000&g=1.000&s=1.000&f=1&fg=1.00&fn=1.00&fs=0.120"));
    shown();
}

void TestGlowPanel::simpleChoice()
{
    start(false);
    open();
    QCOMPARE(m_glow->path(), m_dir.filePath("M 42_glow.fit"));
    QVERIFY(item("glowMode-off")->property("checked").toBool());
    QVERIFY(!item("glowReason") && !item("glowTools") && !item("glowSection"));
    QVERIFY(!item("glowBefore")->isEnabled() && !item("glowSave")->isEnabled());
    QCOMPARE(viewer("look").toString(), QString("auto=1&d=0&b=0.000&c=1.000&g=1.000&s=1.000"));

    const QMap<QString, QString> looks { { "auto", "gl=1" }, { "gentle", "gl=2" }, { "strong", "gl=3" } };
    for (auto it = looks.cbegin(); it != looks.cend(); ++it) {
        press("glowMode-" + it.key());
        QCOMPARE(m_glow->mode(), it.key());
        for (const char *other : { "off", "auto", "gentle", "strong" }) QCOMPARE(item(QString("glowMode-") + other)->property("checked").toBool(), it.key() == other);
        shown();
        QVERIFY(GlowPictures::list().last().contains("&fg=1.00&" + it.value() + "&gk="));
        QCOMPARE(item("glowReason") != nullptr, it.key() == "auto");
        QVERIFY(item("glowBefore")->isEnabled() && item("glowSave")->isEnabled());
    }
    press("glowMode-strong");
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(item("glowMode-strong")->property("checked").toBool());

    QVERIFY(!item("glowWarning"));
    m_glow->warning = "Part of this glow has a sharp edge.";
    m_glow->fresh();
    QTRY_VERIFY(item("glowWarning"));
    item("glowMode-off")->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(m_app->window(), Qt::Key_Return);
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(!item("glowWarning"));
    QTest::keyClick(m_app->window(), Qt::Key_Tab);
    QTest::keyClick(m_app->window(), Qt::Key_Space);
    QCOMPARE(m_glow->mode(), QString("gentle"));
}

void TestGlowPanel::finishingTurnsItOn()
{
    start(false);
    open();
    press("finishPicture");
    QCOMPARE(m_glow->calls.last(), QString("finish 1"));
    QCOMPARE(m_glow->mode(), QString("auto"));
    QCOMPARE(m_glow->keptMode(), QString("off"));
    QVERIFY(m_glow->calls.filter("mode ").isEmpty());
    QVERIFY(viewer("look").toString().contains("&f=1&fg=1.00&fn=1.00&fs=0.120&gl=1&gk="));
    QVERIFY(!item("glow"));
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(!viewer("look").toString().contains("gl="));

    press("finishPicture");
    press("glowMode-off");
    QVERIFY(viewer("finish").toBool());
    QVERIFY(viewer("look").toString().contains("&f=1") && viewer("look").toString().contains("&gl=0"));
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("off"));

    press("finishPicture");
    press("glowMode-strong");
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("strong"));
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("strong"));
    press("glowMode-gentle");
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("gentle"));
    press("glowMode-off");
    press("finishPicture");
    press("glowMode-auto");
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("auto"));
}

void TestGlowPanel::finishedInTwoWindows_data()
{
    QTest::addColumn<bool>("turnedOff");
    QTest::newRow("automatic") << false;
    QTest::newRow("turned off by hand") << true;
}

void TestGlowPanel::finishedInTwoWindows()
{
    QFETCH(bool, turnedOff);
    start(false);
    open();
    press("finishPicture");
    if (turnedOff) press("glowMode-off");
    shown();
    js("appSettings.reuseViewerWindow = false");
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(m_dir.filePath("M 31_glow.fit")));
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 31_glow.fit"));
    QCOMPARE(m_glow->mode(), QString("off"));
    m_app->window()->requestActivate();
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 42_glow.fit"));
    QCOMPARE(m_glow->mode(), QString(turnedOff ? "off" : "auto"));
    QCOMPARE(m_glow->keptMode(), QString("off"));
}

void TestGlowPanel::leavingAFinishedPicture()
{
    start(false);
    open();
    press("finishPicture");
    shown();
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 31_glow.fit"));
    shown();
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(!viewer("finish").toBool());
    press("finishPicture");
    press("glowMode-strong");
    QTest::keyClick(m_app->window(), Qt::Key_Left);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 42_glow.fit"));
    shown();
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(!viewer("look").toString().contains("gl="));
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    shown();
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(viewer("look").toString().contains("gl=3"));

    m_glow->setMode("off");
    press("finishPicture");
    QCOMPARE(m_glow->mode(), QString("auto"));
    m_glow->set("shape", "straight");
    QTest::keyClick(m_app->window(), Qt::Key_Left);
    shown();
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    shown();
    QCOMPARE(m_glow->mode(), QString("gentle"));
}

void TestGlowPanel::resetPutsItBack()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold(true);
    m_glow->set("amount", 0.4);
    QVERIFY(viewer("look").toString().contains("fg=0.40"));
    m_glow->addPoint(0.3, 0.3);
    const auto points = m_glow->points();
    press("resetLook");
    QCOMPARE(m_glow->mode(), QString("off"));
    QCOMPARE(m_glow->settings()["amount"].toDouble(), 1.0);
    QCOMPARE(m_glow->points(), points);
    QVERIFY(!item("glowOverlay"));
    QCOMPARE(viewer("look").toString(), QString("auto=1&d=0&b=0.000&c=1.000&g=1.000&s=1.000"));
}

void TestGlowPanel::beforeAndAfter()
{
    start(false);
    open();
    press("glowMode-gentle");
    shown();
    QQuickItem *button = item("glowBefore");
    reveal(button);
    QVERIFY(!item("viewerBefore"));
    const QPoint at = button->mapToScene({ 20, 10 }).toPoint();
    QTest::mousePress(m_app->window(), Qt::LeftButton, {}, at);
    QTRY_VERIFY(item("viewerBefore"));
    QVERIFY(!GlowPictures::list().last().contains("gl="));
    QCOMPARE(item("viewerBefore")->size(), item("viewerImage")->size());
    QTest::mouseRelease(m_app->window(), Qt::LeftButton, {}, at);
    QTRY_VERIFY(!item("viewerBefore"));

    button->forceActiveFocus(Qt::TabFocusReason);
    QTest::qWait(150);
    for (const Qt::Key key : { Qt::Key_Space, Qt::Key_Return }) {
        QTest::keyPress(m_app->window(), key);
        QTRY_VERIFY(item("viewerBefore"));
        for (int n = 0; n < 3; ++n) {
            QKeyEvent up(QEvent::KeyRelease, key, {}, QString(), true), down(QEvent::KeyPress, key, {}, QString(), true);
            QCoreApplication::sendEvent(m_app->window(), &up);
            QVERIFY(item("viewerBefore"));
            QCoreApplication::sendEvent(m_app->window(), &down);
        }
        QTest::keyRelease(m_app->window(), key);
        QVERIFY(!item("viewerBefore"));
    }
    QTest::keyPress(m_app->window(), Qt::Key_Space);
    QTRY_VERIFY(item("viewerBefore"));
    QTest::keyClick(m_app->window(), Qt::Key_Tab);
    QTRY_VERIFY(!item("viewerBefore"));
    press("finishPicture");
    shown();
    QTest::mousePress(m_app->window(), Qt::LeftButton, {}, item("glowBefore")->mapToScene({ 20, 10 }).toPoint());
    QTRY_VERIFY(item("viewerBefore"));
    QVERIFY(GlowPictures::list().last().contains("f=1") && GlowPictures::list().last().contains("gl=0"));
    QTest::mouseRelease(m_app->window(), Qt::LeftButton, {}, at);
}

void TestGlowPanel::jpegsAreGreyedOut()
{
    start(true);
    open("M 42.jpg");
    QTRY_VERIFY(item("glowMode-auto"));
    QVERIFY(!item("glowMode-auto")->isEnabled() && !item("glowSave")->isEnabled() && !item("glowBefore")->isEnabled());
    QVERIFY(item("glowReason")->property("text").toString().contains("FITS files only"));
    QVERIFY(item("glowMode-auto")->property("tip").toString().contains("FITS files only"));
    QVERIFY(!item("glowTools"));
    QVERIFY(!item("finishPicture"));
}

void TestGlowPanel::saving()
{
    start(true);
    open();
    press("glowMode-strong");
    press("glowSave");
    QCOMPARE(m_glow->calls.last(), QString("save 0 ''"));
    QTRY_VERIFY(item("glowSaving") && item("glowStop"));
    QVERIFY(!item("glowSave"));
    press("glowStop");
    QCOMPARE(m_glow->calls.last(), QString("cancelSave"));
    QTRY_VERIFY(item("glowSave") && !item("glowStop"));
    unfold();
    press("glowAlsoGlow");
    press("glowSave");
    QCOMPARE(m_glow->calls.last(), QString("save 1 ''"));
    m_glow->saving = false;
    m_glow->savedPath = "/photos/M 42_no-glow.fit";
    m_glow->savedGlowPath = "/photos/M 42_glow.fit";
    m_glow->fresh();
    QTRY_VERIFY(item("glowSaved"));
    QCOMPARE(item("glowSaved")->property("text").toString(), QString("Saved to /photos/M 42_no-glow.fit\nThe glow: /photos/M 42_glow.fit"));
    m_glow->lastError = "There is not enough room.";
    m_glow->fresh();
    QCOMPARE(item("glowSaved")->property("text").toString(), m_glow->lastError);
    m_app->appSettings.setAdvanced(false);
    press("glowSave");
    QCOMPARE(m_glow->calls.last(), QString("save 0 ''"));
}

void TestGlowPanel::savingFromTheTelescope()
{
    start(false);
    open();
    QVERIFY(!item("glowNeedsFolder"));
    m_glow->needsFolder = true;
    press("glowMode-auto");
    QTRY_VERIFY(item("glowNeedsFolder"));
    QCOMPARE(item("glowSave")->property("text").toString(), QString::fromUtf8("Choose another folder…"));
    m_glow->folder.clear();
    press("glowSave");
    QCOMPARE(m_glow->calls.last(), QString("chooseFolder"));
    m_glow->folder = "/tmp/elsewhere";
    press("glowSave");
    QCOMPARE(m_glow->calls.last(), QString("save 0 '/tmp/elsewhere'"));
}

void TestGlowPanel::toolsFold()
{
    start(false);
    open();
    QVERIFY(!item("glowTools"));
    m_app->appSettings.setAdvanced(true);
    QTRY_VERIFY(item("glowTools"));
    QVERIFY(!item("glowSection"));
    unfold();
    QVERIFY(item("glowToolsOff"));
    for (const char *name : { "glowView-glow", "glowPoints", "glowPlaceAgain", "glow-count", "glowCircle", "glowShape-curve", "glow-amount", "glowWay-divide", "glowSameShape", "glowUndo", "glowCopy", "glowReset", "glowAlsoGlow" })
        QVERIFY2(!item(name)->isEnabled(), name);
    press("glowMode-strong");
    QVERIFY(!item("glowToolsOff"));
    unfold(true);
    press("glowTools");
    QVERIFY(!item("glowSection") && !item("glowOverlay"));
    unfold(true);
    m_app->appSettings.setAdvanced(false);
    QTRY_VERIFY(!item("glowSection") && !item("glowOverlay"));
    for (const char *name : { "finishPicture", "trimEdges", "autoStretch", "brightness", "resetLook", "savePicture", "viewerSiril", "viewerReject" }) QVERIFY2(item(name), name);
    m_app->appSettings.setAdvanced(true);
    press("finishPicture");
    for (const char *name : { "green", "skyLevel", "glow-amount" }) QVERIFY2(item(name), name);
}

void TestGlowPanel::roomForTheTools_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("small") << QSize(800, 500);
    QTest::newRow("900x600") << QSize(900, 600);
    QTest::newRow("1280x800") << QSize(1280, 800);
}

void TestGlowPanel::roomForTheTools()
{
    QFETCH(QSize, size);
    start(false);
    m_app->window()->resize(size);
    open();
    const auto place = [&](const char *name) { QQuickItem *one = item(name); return one->mapRectToScene(QRectF(0, 0, one->width(), one->height())); };
    const auto apart = [&] { return place("viewerControls").bottom() <= place("viewerActions").top(); };
    QTRY_VERIFY(apart());
    const QRectF simpleControls = place("viewerControls"), simpleActions = place("viewerActions");

    m_app->appSettings.setAdvanced(true);
    QTRY_VERIFY(item("glowTools") && item("moveRejected"));
    QTRY_VERIFY(apart() && place("viewerActions").height() > simpleActions.height());
    QTRY_VERIFY(place("viewerActions").bottom() == simpleActions.bottom());
    QTest::qWait(50);
    const QRectF controls = place("viewerControls"), actions = place("viewerActions");
    reveal(item("resetLook"));
    QCOMPARE(place("viewerActions"), actions);

    press("glowMode-strong");
    unfold(true);
    QTRY_COMPARE(place("viewerControls").bottom(), actions.bottom());
    QCOMPARE(place("viewerControls").top(), controls.top());
    QCOMPARE(place("viewerActions").width(), actions.width());
    QVERIFY(place("viewerActions").top() >= place("resetLook").bottom());
    QQuickItem *group = item("viewerActions");
    int buttons = 0;
    for (QQuickItem *one : group->childItems()) {
        if (!one->isVisible() || !one->inherits("QQuickAbstractButton")) continue;
        reveal(one);
        QVERIFY2(place("viewerControls").contains(one->mapRectToScene(QRectF(0, 0, one->width(), one->height()))), qPrintable(one->property("text").toString()));
        QVERIFY(!one->property("tip").toString().isEmpty());
        ++buttons;
    }
    QVERIFY(buttons >= 5);
    press("viewerReject");
    QTRY_VERIFY(viewer("isRejected").toBool());
    press("viewerReject");
    QTRY_VERIFY(!viewer("isRejected").toBool());

    press("glowTools");
    QTRY_VERIFY(!item("glowSection"));
    QTRY_COMPARE(place("viewerActions"), actions);
    QTRY_COMPARE(place("viewerControls"), controls);
    unfold();
    QTRY_COMPARE(place("viewerControls").bottom(), actions.bottom());
    m_app->appSettings.setAdvanced(false);
    QTRY_COMPARE(place("viewerActions"), simpleActions);
    QTRY_COMPARE(place("viewerControls"), simpleControls);
}

void TestGlowPanel::tabbingThroughThePanel()
{
    start(true);
    m_app->window()->resize(900, 600);
    open();
    press("glowMode-strong");
    QQuickWindow *window = m_app->window();
    const auto walk = [&](bool back) {
        QStringList names;
        item(back ? "viewerReject" : "resetLook")->forceActiveFocus(back ? Qt::BacktabFocusReason : Qt::TabFocusReason);
        for (int n = 0; n < 30; ++n) {
            QQuickItem *now = window->activeFocusItem();
            names << now->property("text").toString();
            if (now == item(back ? "resetLook" : "viewerReject")) break;
            QTest::keyClick(window, Qt::Key_Tab, back ? Qt::ShiftModifier : Qt::NoModifier);
        }
        return names;
    };
    const QStringList down = walk(false), up = walk(true);
    QVERIFY(down.size() > 3 && down.size() < 30);
    unfold();
    QCOMPARE(walk(false), down);
    QCOMPARE(walk(true), up);

    item("finishPicture")->forceActiveFocus(Qt::TabFocusReason);
    QQuickItem *view = item("viewerControls");
    int seen = 0;
    for (int n = 0; n < 80; ++n) {
        QQuickItem *now = window->activeFocusItem();
        if (view->isAncestorOf(now)) {
            const QRectF there = now->mapRectToItem(view, QRectF(0, 0, now->width(), now->height()));
            QVERIFY2(there.top() >= 0 && there.bottom() <= view->height(), qPrintable(now->objectName() + ' ' + now->property("text").toString()));
            ++seen;
        }
        if (now == item("viewerReject")) break;
        QTest::keyClick(window, Qt::Key_Tab);
    }
    QVERIFY(item("viewerReject")->hasActiveFocus());
    QVERIFY(seen > 20);
}

void TestGlowPanel::everyToolDoesItsJob()
{
    start(true);
    open();
    press("glowMode-gentle");
    unfold();
    const QList<QPair<QString, QString>> presses {
        { "glowPlaceAgain", "placeAgain" }, { "glowUndo", "undo" }, { "glowRedo", "redo" }, { "glowShape-straight", "set shape straight" },
        { "glowShape-flexible", "set shape flexible" }, { "glowShape-curve", "set shape curve" }, { "glowWay-divide", "set divide true" },
        { "glowWay-subtract", "set divide false" }, { "glowSameShape", "set sameShape true" }, { "glowCopy", "copySettings" }, { "glowUseCopied", "useCopied" } };
    QVERIFY(!item("glowUndo")->isEnabled() && !item("glowRedo")->isEnabled() && !item("glowUseCopied")->isEnabled());
    for (const auto &[name, call] : presses) {
        press(name);
        QVERIFY2(m_glow->calls.last() == call, qPrintable(name + ": " + m_glow->calls.last()));
    }
    press("glowSameShape");
    QCOMPARE(m_glow->calls.last(), QString("set sameShape false"));
    QVERIFY(!item("glowSameShape")->property("checked").toBool());

    QVERIFY(!item("glow-smoothness")->isEnabled());
    QVERIFY(item("glow-smoothness")->property("tip").toString().contains("Only for the shape Flexible"));
    press("glowShape-flexible");
    QCOMPARE(m_glow->mode(), QString("strong"));
    for (const char *key : { "count", "tolerance", "smoothness", "amount" }) {
        QQuickItem *slider = item(QString("glow-") + key);
        QVERIFY2(slider && slider->isEnabled(), key);
        reveal(slider);
        const QPoint from = slider->mapToScene({ 12 + slider->property("position").toDouble() * (slider->width() - 24), slider->height() / 2 }).toPoint();
        const int before = m_glow->calls.size();
        drag(from, slider->mapToScene({ 0.25 * slider->width(), slider->height() / 2 }).toPoint());
        QVERIFY2(m_glow->calls.size() > before + 2, key);
        QVERIFY2(std::abs(m_glow->settings()[key].toDouble() - 0.22) < 0.08, qPrintable(QString("%1 %2").arg(key).arg(m_glow->settings()[key].toDouble())));
        QCOMPARE(slider->property("value").toDouble(), m_glow->settings()[key].toDouble());
    }
    QVERIFY(viewer("look").toString().contains(QString("&fg=%1&gl=3").arg(m_glow->settings()["amount"].toDouble(), 0, 'f', 2)));
}

void TestGlowPanel::backToAutomaticAsksFirst()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    QVERIFY(!item("glowReset")->isEnabled());
    m_glow->set("amount", 0.3);
    press("glowReset");
    QTRY_VERIFY(item("glowSureYes"));
    QVERIFY(!m_glow->calls.contains("reset"));
    QTest::keyClick(m_app->window(), Qt::Key_Escape);
    QTRY_VERIFY(!item("glowSureYes"));
    QVERIFY(!m_glow->calls.contains("reset"));
    press("glowReset");
    QTRY_VERIFY(item("glowSureYes"));
    press("glowSureYes");
    QTRY_VERIFY(m_glow->calls.contains("reset"));
    QTRY_VERIFY(!item("glowSureYes"));
}

void TestGlowPanel::glowOnly()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    press("glowView-glow");
    shown();
    QVERIFY(GlowPictures::list().last().endsWith("&gv=1"));
    QVERIFY(!viewer("look").toString().contains("gv="));
    press("glowView-picture");
    shown();
    QVERIFY(!GlowPictures::list().last().contains("gv="));
    press("glowView-glow");
    press("glowMode-off");
    shown();
    QVERIFY(!GlowPictures::list().last().contains("gv="));
    QVERIFY(item("glowView-picture")->property("checked").toBool());
}

void TestGlowPanel::sideBySide()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    shown();
    QVERIFY(!item("viewerBeforeSide"));
    press("glowView-both");
    QTRY_VERIFY(item("viewerBeforeSide"));
    shown();
    QQuickItem *left = item("viewerBeforeSide"), *right = item("viewerPicture");
    QCOMPARE(left->width(), right->width());
    QVERIFY(left->mapToScene({ left->width(), 0 }).x() <= right->mapToScene({}).x());
    QVERIFY(!item("glowBefore")->isEnabled());
    QTRY_VERIFY(item("viewerImage")->width() <= right->width() && item("viewerImage")->height() <= right->height());
    for (int n = 0; n < 6; ++n) js("shell.viewerManager.reusedViewer.zoomLevel += 0.5");
    QTRY_VERIFY(right->property("contentWidth").toDouble() > right->width());
    QCOMPARE(left->property("contentWidth").toDouble(), right->property("contentWidth").toDouble());
    for (QQuickItem *side : { left, right }) {
        right->setProperty("contentX", 300);
        right->setProperty("contentY", 400);
        QCOMPARE(left->property("contentX").toDouble(), 300.0);
        const QPoint mid = side->mapToScene({ side->width() / 2, side->height() / 2 }).toPoint();
        const double x = right->property("contentX").toDouble(), y = right->property("contentY").toDouble();
        drag(mid, mid - QPoint(70, 60));
        QTRY_VERIFY(!side->property("moving").toBool());
        QVERIFY(right->property("contentX").toDouble() > x + 30 && right->property("contentY").toDouble() > y + 20);
        QCOMPARE(left->property("contentX").toDouble(), right->property("contentX").toDouble());
        QCOMPARE(left->property("contentY").toDouble(), right->property("contentY").toDouble());
    }
    press("glowView-picture");
    QTRY_VERIFY(!item("viewerBeforeSide"));
    QCOMPARE(right->width(), right->parentItem()->width());
}

void TestGlowPanel::zoomStaysWhenTheLookChanges()
{
    start(true);
    open();
    press("glowMode-strong");
    shown();
    js("shell.viewerManager.reusedViewer.zoomLevel = 2.5");
    QQuickItem *view = item("viewerPicture");
    view->setProperty("contentX", 300);
    view->setProperty("contentY", 500);
    m_glow->set("amount", 0.5);
    shown();
    js("shell.viewerManager.reusedViewer.brightness = 0.1");
    shown();
    QCOMPARE(viewer("zoomLevel").toDouble(), 2.5);
    QCOMPARE(view->property("contentX").toDouble(), 300.0);
    QCOMPARE(view->property("contentY").toDouble(), 500.0);
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    shown();
    QVERIFY(viewer("zoomLevel").toDouble() < 1.5);
}

void TestGlowPanel::onlyTheNewestPictureCounts()
{
    start(true);
    open();
    press("glowMode-strong");
    shown();
    GlowPictures::clear();
    bool blank = false;
    for (int n = 0; n < 60; ++n) {
        m_glow->set("amount", n / 100.0);
        QTest::qWait(2);
        blank = blank || !item("viewerImage")->property("ready").toBool();
    }
    shown();
    QVERIFY(!blank);
    QVERIFY(GlowPictures::list().last().contains("fg=0.59"));
    QVERIFY2(GlowPictures::list().size() < 45, qPrintable(QString::number(GlowPictures::list().size())));
}

void TestGlowPanel::pointsLandInTheRightPlace_data()
{
    QTest::addColumn<double>("zoom");
    QTest::addColumn<bool>("trim");
    QTest::addColumn<bool>("both");
    QTest::newRow("fitted") << 0.0 << false << false;
    QTest::newRow("zoomed and moved") << 2.0 << false << false;
    QTest::newRow("trimmed") << 0.0 << true << false;
    QTest::newRow("trimmed and zoomed") << 1.5 << true << false;
    QTest::newRow("side by side") << 0.0 << false << true;
    QTest::newRow("side by side and zoomed") << 1.5 << true << true;
}

void TestGlowPanel::pointsLandInTheRightPlace()
{
    QFETCH(double, zoom);
    QFETCH(bool, trim);
    QFETCH(bool, both);
    start(true);
    open();
    press("glowMode-strong");
    shown();
    const QSize whole = item("viewerImage")->property("sourceSize").toSize();
    if (trim) {
        press("trimEdges");
        shown();
        QVERIFY(item("viewerImage")->property("sourceSize").toSize().width() < whole.width());
    }
    unfold(true);
    shown();
    QCOMPARE(item("viewerImage")->property("sourceSize").toSize(), whole);
    QCOMPARE(item("glowWhole") != nullptr, trim);
    if (both) { press("glowView-both"); shown(); }
    QQuickItem *view = item("viewerPicture");
    if (zoom > 0) {
        js(QString("shell.viewerManager.reusedViewer.zoomLevel = %1").arg(zoom));
        view->setProperty("contentX", 120);
        view->setProperty("contentY", 420);
        QTest::qWait(20);
    }
    const QRectF seen = view->mapRectToScene(QRectF(0, 0, view->width(), view->height()));
    int looked = 0;
    for (const QVariant &one : m_glow->points()) {
        const QVariantMap fact = one.toMap();
        QQuickItem *mark = item(QString("glowPoint-%1").arg(fact["id"].toInt()));
        QVERIFY(mark);
        const QPointF centre = mark->mapToScene({ mark->width() / 2, mark->height() / 2 }), wanted = spot(fact["x"].toDouble(), fact["y"].toDouble());
        QVERIFY((centre - wanted).manhattanLength() < 2);
        looked += seen.contains(centre);
    }
    QVERIFY(looked >= 1);

    const double x = zoom > 0 ? 0.42 : 0.3, y = zoom > 0 ? 0.44 : 0.7;
    m_glow->removeArea(1);
    QTest::qWait(20);
    QVERIFY(seen.contains(spot(x, y)));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, spot(x, y));
    QCOMPARE(m_glow->calls.last(), QString("addPoint"));
    const double near = 2.0 / item("viewerImage")->width();
    QVERIFY(std::abs(last(m_glow->points())["x"].toDouble() - x) < near && std::abs(last(m_glow->points())["y"].toDouble() - y) < near);
    if (trim) {
        press("glowPoints");
        shown();
        QVERIFY(item("viewerImage")->property("sourceSize").toSize().width() < whole.width());
        QVERIFY(viewer("look").toString().contains("t=1"));
    }
}

void TestGlowPanel::movingThePicture()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    shown();
    m_glow->removeArea(1);
    js("shell.viewerManager.reusedViewer.zoomLevel = 2.5");
    QQuickItem *view = item("viewerPicture");
    for (const bool points : { false, true }) {
        if (points) unfold(true);
        view->setProperty("contentX", 200);
        view->setProperty("contentY", 800);
        QTest::qWait(30);
        const int calls = m_glow->calls.size();
        const auto x = view->property("contentX").toDouble();
        const QPoint from = view->mapToScene({ view->width() / 2, view->height() / 2 }).toPoint() + QPoint(35, 47);
        drag(from, from - QPoint(120, 0));
        QTRY_VERIFY(!view->property("moving").toBool());
        QVERIFY2(view->property("contentX").toDouble() > x + 60, points ? "with points" : "without points");
        QCOMPARE(m_glow->calls.size(), calls);
        QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, from);
        QCOMPARE(m_glow->calls.size(), calls + int(points));
    }
}

void TestGlowPanel::pointsWithTheMouse()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold(true);
    const QVariantMap first = m_glow->points().first().toMap();
    const int id = first["id"].toInt(), count = int(m_glow->points().size());
    const QPoint from = spot(first["x"].toDouble(), first["y"].toDouble());
    drag(from, from + QPoint(40, 30));
    QCOMPARE(m_glow->calls.count("movePoint"), 1);
    QVariantMap moved = byId(m_glow->points(), id);
    QVERIFY((spot(moved["x"].toDouble(), moved["y"].toDouble()) - from - QPoint(40, 30)).manhattanLength() <= 3);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, from + QPoint(40, 30));
    QCOMPARE(m_glow->calls.last(), QString("removePoint"));
    QCOMPARE(int(m_glow->points().size()), count - 1);
    QVERIFY(byId(m_glow->points(), id).isEmpty());
    QTest::keyClick(m_app->window(), Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(int(m_glow->points().size()), count);
    QTest::keyClick(m_app->window(), Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(int(m_glow->points().size()), count - 1);

    const QVariantMap edge = m_glow->points().last().toMap();
    const QPoint corner = spot(edge["x"].toDouble(), edge["y"].toDouble());
    drag(corner, corner + QPoint(200, 0));
    QVERIFY(byId(m_glow->points(), edge["id"].toInt())["x"].toDouble() <= 1.0);
}

void TestGlowPanel::areasWithTheMouse()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold(true);
    const double width = item("viewerImage")->width();
    const QPoint mid = spot(0.5, 0.5);
    drag(mid, mid + QPoint(20, -25));
    QCOMPARE(m_glow->calls.last(), QString("moveArea"));
    QVariantMap area = byId(m_glow->areas(), 1);
    QVERIFY((spot(area["x"].toDouble(), area["y"].toDouble()) - mid - QPoint(20, -25)).manhattanLength() <= 3);
    const QPoint now = spot(area["x"].toDouble(), area["y"].toDouble()), edge = now + QPoint(qRound(0.13 * width), 0);
    drag(edge, edge + QPoint(15, 0));
    QCOMPARE(m_glow->calls.last(), QString("resizeArea"));
    area = byId(m_glow->areas(), 1);
    QVERIFY(std::abs(area["r"].toDouble() * width - 0.13 * width - 15) < 3);
    const int points = int(m_glow->points().size());
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, now);
    QCOMPARE(int(m_glow->points().size()), points);
    QTest::keyClick(m_app->window(), Qt::Key_Delete);
    QCOMPARE(m_glow->calls.last(), QString("removeArea"));
    QVERIFY(m_glow->areas().isEmpty());
}

void TestGlowPanel::drawing()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    press("glowCircle");
    shown();
    QTRY_VERIFY(item("glowPaper"));
    QVERIFY(item("glowPoints")->property("checked").toBool());
    const double width = item("viewerImage")->width();
    drag(spot(0.25, 0.25), spot(0.25, 0.25) + QPoint(30, 0));
    QCOMPARE(m_glow->calls.last(), QString("addCircle"));
    QVariantMap made = last(m_glow->areas());
    QVERIFY(std::abs(made["x"].toDouble() - 0.25) < 0.01 && std::abs(made["y"].toDouble() - 0.25) < 0.01);
    QVERIFY(std::abs(made["r"].toDouble() - 30 / width) < 0.01);
    QTRY_VERIFY(!item("glowPaper"));

    press("glowCircle");
    QTRY_VERIFY(item("glowPaper"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, spot(0.3, 0.8));
    QCOMPARE(last(m_glow->areas())["r"].toDouble(), 0.08);
    press("glowCircle");
    QTRY_VERIFY(item("glowPaper"));
    const int count = int(m_glow->areas().size());
    QTest::keyClick(m_app->window(), Qt::Key_Escape);
    QTRY_VERIFY(!item("glowPaper"));
    QCOMPARE(int(m_glow->areas().size()), count);
    press("glowFree");
    QTRY_VERIFY(item("glowPaper"));
    press("glowFree");
    QTRY_VERIFY(!item("glowPaper"));
    press("glowFree");
    press("glowPoints");
    QTRY_VERIFY(!item("glowOverlay"));
    press("glowPoints");
    QTRY_VERIFY(item("glowOverlay"));
    QVERIFY(!item("glowPaper"));
}

void TestGlowPanel::outlinesWithTheMouse()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold(true);
    m_glow->removeArea(1);
    press("glowFree");
    QTRY_VERIFY(item("glowPaper"));
    QQuickWindow *window = m_app->window();
    const QPoint mid = spot(0.5, 0.5);
    const auto round = [&](double turn, double far) { return mid + QPoint(qRound(far * std::cos(turn)), qRound(0.7 * far * std::sin(turn))); };
    QTest::mousePress(window, Qt::LeftButton, {}, round(0, 60));
    for (int n = 1; n < 60; ++n) QTest::mouseMove(window, round(n * 0.105, 60));
    QTest::mouseRelease(window, Qt::LeftButton, {}, round(6.2, 60));
    QCOMPARE(m_glow->calls.last(), QString("addOutline"));
    const int id = last(m_glow->areas())["id"].toInt();
    const qsizetype corners = last(m_glow->areas())["outline"].toList().size();
    QVERIFY(corners >= 20 && corners <= 60);
    QTest::qWait(20);
    drag(mid, mid + QPoint(15, 20));
    QCOMPARE(m_glow->calls.last(), QString("moveArea"));
    QVariantMap area = byId(m_glow->areas(), id);
    const QPoint now = spot(area["x"].toDouble(), area["y"].toDouble());
    QVERIFY((now - mid - QPoint(15, 20)).manhattanLength() <= 5);
    drag(now + QPoint(60, 0), now + QPoint(90, 0));
    QCOMPARE(m_glow->calls.last(), QString("resizeArea"));
    area = byId(m_glow->areas(), id);
    QVERIFY2(std::abs(area["r"].toDouble() - 0.15) < 0.012, qPrintable(area["r"].toString()));
    const int count = int(m_glow->points().size());
    QTest::mouseClick(window, Qt::LeftButton, {}, now + QPoint(84, 58));
    QCOMPARE(int(m_glow->points().size()), count + 1);
}

void TestGlowPanel::withTheKeyboard()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold(true);
    m_glow->removeArea(1);
    QQuickWindow *window = m_app->window();
    QQuickItem *overlay = item("glowOverlay");
    bool reached = false;
    for (int n = 0; n < 60 && !reached; ++n) {
        QTest::keyClick(window, Qt::Key_Tab);
        reached = overlay->hasActiveFocus();
    }
    QVERIFY(reached);
    const auto chosen = [&] { return overlay->property("chosen").toInt(); };
    const QVariantList points = m_glow->points();
    QCOMPARE(chosen(), points[0].toMap()["id"].toInt());
    QTest::keyClick(window, Qt::Key_Tab);
    QCOMPARE(chosen(), points[1].toMap()["id"].toInt());
    QTest::keyClick(window, Qt::Key_Tab, Qt::ShiftModifier);
    QCOMPARE(chosen(), points[0].toMap()["id"].toInt());
    auto *tipped = overlay->property("currentItem").value<QQuickItem *>();
    QVERIFY(tipped && !tipped->property("tip").toString().isEmpty());

    const QString photo = viewer("filePath").toString();
    for (int n = 0; n < 5; ++n) QTest::keyClick(window, Qt::Key_Right);
    QTest::keyClick(window, Qt::Key_Down, Qt::ShiftModifier);
    QTRY_COMPARE(m_glow->calls.count("movePoint"), 1);
    const QVariantMap moved = byId(m_glow->points(), chosen());
    QVERIFY(std::abs((moved["x"].toDouble() - points[0].toMap()["x"].toDouble()) * overlay->width() - 30) < 0.5);
    QVERIFY(std::abs((moved["y"].toDouble() - points[0].toMap()["y"].toDouble()) * overlay->height() - 1) < 0.5);
    QCOMPARE(viewer("filePath").toString(), photo);

    QTest::keyClick(window, Qt::Key_Left);
    QTest::keyClick(window, Qt::Key_Delete);
    QCOMPARE(m_glow->calls.last(), QString("removePoint"));
    QCOMPARE(chosen(), points[1].toMap()["id"].toInt());
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(m_glow->calls.last(), QString("addPoint"));
    QVERIFY(std::abs(last(m_glow->points())["x"].toDouble() - 0.5) < 0.02 && std::abs(last(m_glow->points())["y"].toDouble() - 0.5) < 0.02);
    QCOMPARE(chosen(), last(m_glow->points())["id"].toInt());
    QTest::keyClick(window, Qt::Key_Tab);
    QVERIFY(!overlay->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab, Qt::ShiftModifier);
    QVERIFY(overlay->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(item("glowPoints")->hasActiveFocus());
}

void TestGlowPanel::areasWithTheKeyboard()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    m_glow->removeArea(1);
    QQuickWindow *window = m_app->window();
    item("glowCircle")->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(item("glowPaper"));
    QTRY_VERIFY(item("glowOverlay")->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(m_glow->calls.last(), QString("addCircle"));
    QTRY_VERIFY(!item("glowPaper"));
    QCOMPARE(item("glowOverlay")->property("kind").toString(), QString("area"));
    QTest::keyClick(window, Qt::Key_Plus);
    QCOMPARE(m_glow->calls.last(), QString("resizeArea"));
    QVERIFY(std::abs(last(m_glow->areas())["r"].toDouble() - 0.132) < 1e-6);
    QTest::keyClick(window, Qt::Key_Up);
    QTRY_COMPARE(m_glow->calls.last(), QString("moveArea"));
    QTest::keyClick(window, Qt::Key_Backspace);
    QCOMPARE(m_glow->calls.last(), QString("removeArea"));
    QVERIFY(m_glow->areas().isEmpty());
}

void TestGlowPanel::arrowKeysOnSliders()
{
    start(true);
    open();
    press("glowMode-strong");
    unfold();
    const QString photo = viewer("filePath").toString();
    for (const char *name : { "glow-amount", "brightness" }) {
        QQuickItem *slider = item(name);
        slider->forceActiveFocus(Qt::TabFocusReason);
        const double before = slider->property("value").toDouble();
        QTest::keyClick(m_app->window(), Qt::Key_Left);
        QVERIFY(std::abs(slider->property("value").toDouble() - before + 0.01) < 1e-6);
        QCOMPARE(viewer("filePath").toString(), photo);
    }
    item("glowMode-strong")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    QTRY_VERIFY(viewer("filePath").toString() != photo);
}

void TestGlowPanel::twoWindows()
{
    start(false);
    open();
    press("glowMode-strong");
    shown();
    const QString look = viewer("look").toString();
    js("appSettings.reuseViewerWindow = false");
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(m_dir.filePath("M 31_glow.fit")));
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 31_glow.fit"));
    QCOMPARE(viewer("look").toString(), look);
    QVERIFY(!item("glowMode-strong")->isEnabled());
    m_glow->setMode("gentle");
    QCOMPARE(viewer("look").toString(), look);
    m_app->window()->requestActivate();
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("M 42_glow.fit"));
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(item("glowMode-strong")->isEnabled() && item("glowMode-strong")->property("checked").toBool());
}

void TestGlowPanel::everythingHasATip()
{
    start(true);
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    m_app->window()->resize(800, 600);
    open();
    QQmlComponent component(&m_app->engine, QUrl("qrc:/qt/qml/Meridian/qml/components/TipBubble.qml"));
    std::unique_ptr<QObject> made(component.create());
    auto *paper = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(paper);
    QStringList wrong;
    int looked = 0;
    const auto look = [&](const QString &when) {
        QList<QQuickItem *> controls;
        all(m_app->window()->contentItem(), [&](QQuickItem *one) {
            if (one->objectName().startsWith("glow") && (one->inherits("QQuickControl") || one->objectName().startsWith("glowPoint-") || one->objectName().startsWith("glowArea-") || one->objectName() == "glowOverlay" || one->objectName() == "glowPaper"))
                controls << one;
        });
        for (QQuickItem *one : controls) {
            ++looked;
            QString tip = one->property("tip").toString();
            if (one->objectName().startsWith("glowArea-") && tip.isEmpty()) tip = one->property("about").toString();
            const QString place = when + " " + one->objectName();
            if (tip.isEmpty() || tip.contains("undefined")) wrong << place + " has no tip";
            if (tip == one->property("text").toString()) wrong << place + " only repeats the label";
            if (one->inherits("QQuickControl") && QQmlProperty::read(one, "Accessible.description", qmlContext(one)).toString() != tip) wrong << place + " is not told to a screen reader";
            if (!one->inherits("QQuickControl")) continue;
            reveal(one);
            Tips::fit(paper, tip, one, nullptr);
            if (!QRectF(0, 0, 800, 600).contains(QRectF(paper->position(), QSizeF(paper->width(), paper->height())))) wrong << place + " outside the window";
            m_tips[one->objectName()][one->isEnabled() ? "on" : "off"] = tip;
        }
    };
    unfold();
    look("off");
    press("glowMode-strong");
    unfold(true);
    look("on");
    m_glow->needsFolder = true;
    m_glow->addPoint(0.3, 0.3);
    m_glow->copySettings();
    look("changed");
    press("glowCircle");
    look("drawing");
    press("glowView-both");
    m_glow->saving = true;
    m_glow->fresh();
    look("saving");
    for (auto it = m_tips.cbegin(); it != m_tips.cend(); ++it)
        if (it->size() == 2 && it->value("on") == it->value("off")) wrong << it.key() + " says the same when greyed out";
    QVERIFY(looked > 150);
    QVERIFY2(wrong.isEmpty(), qPrintable("\n" + wrong.join('\n')));
}

void TestGlowPanel::nothingIsCutOff_data()
{
    QTest::addColumn<QString>("language");
    QTest::addColumn<QString>("font");
    QTest::addColumn<int>("wider");
    for (const char *code : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" }) {
        QTest::addRow("%s", code) << QString(code) << QString() << 100;
        QTest::addRow("%s DejaVu", code) << QString(code) << QString("DejaVu Sans") << 100;
    }
    QTest::newRow("30 percent more") << QString("en") << QString() << 130;
    QTest::newRow("30 percent more DejaVu") << QString("en") << QString("DejaVu Sans") << 130;
}

void TestGlowPanel::nothingIsCutOff()
{
    QFETCH(QString, language);
    QFETCH(QString, font);
    QFETCH(int, wider);
    const QFont before = QGuiApplication::font();
    const auto back = qScopeGuard([&] { QGuiApplication::setFont(before); });
    if (!font.isEmpty()) {
        if (!QFontDatabase::families().contains(font)) QSKIP("DejaVu Sans is not installed");
        QGuiApplication::setFont(QFont(font));
    }
    const WiderText wide(wider);
    start(true);
    m_app->appSettings.setLanguage(language);
    open();
    QStringList wrong;
    for (const QSize size : { QSize(800, 600), QSize(1200, 800) }) {
        m_app->window()->resize(size);
        for (const char *mode : { "off", "auto", "strong" }) {
            m_glow->setMode(mode);
            m_glow->warning = "Part of this glow has a sharp edge. It comes from some of the photos; combining again without them helps.";
            m_glow->needsFolder = mode == QLatin1String("auto");
            m_glow->savedPath = "/home/someone/Pictures/Astronomy/M 42/Stacked_M_42_80f_sigma_color_no-glow.fit";
            m_glow->fresh();
            unfold(mode != QLatin1String("off"));
            QTest::qWait(60);
            QQuickItem *panel = item("glowTools")->parentItem();
            const QRectF room = panel->mapRectToScene(QRectF(0, 0, panel->width(), panel->height()));
            QVERIFY(panel->width() > 150);
            all(panel, [&](QQuickItem *one) {
                if (!one->inherits("QQuickText")) return;
                const QString text = one->property("text").toString();
                if (text.isEmpty()) return;
                const QRectF area = one->mapRectToScene(QRectF(0, 0, one->width(), one->height()));
                const QString place = QString("%1 %2: %3").arg(size.width()).arg(mode, text);
                if (one->property("truncated").toBool()) wrong << place + " is cut off";
                if (one->property("contentWidth").toDouble() > one->width() + 1) wrong << place + " is too wide";
                if (area.left() < room.left() - 1 || area.right() > room.right() + 1) wrong << place + " sticks out";
            });
        }
    }
    wrong.removeDuplicates();
    QVERIFY2(wrong.isEmpty(), qPrintable("\n" + wrong.join('\n')));
}

void TestGlowPanel::pictures()
{
    if (qEnvironmentVariable("MERIDIAN_SHOTS").isEmpty()) QSKIP("Only when pictures are asked for");
    for (const QSize size : { QSize(800, 600), QSize(1200, 800) }) {
        const QString name = QString("%1x%2-").arg(size.width()).arg(size.height());
        start(false);
        m_app->window()->resize(size);
        open();
        shot(name + "1-simple-off");
        press("glowMode-auto");
        shown();
        shot(name + "2-simple-automatic");
        m_app->appSettings.setAdvanced(true);
        press("glowMode-strong");
        unfold(true);
        reveal(item("glowTools"));
        shot(name + "3-advanced-points");
        reveal(item("glowShape-curve"));
        m_glow->addPoint(0.28, 0.62);
        m_glow->addCircle(0.25, 0.3, 0.1);
        shown();
        shot(name + "4-advanced-areas");
        press("glowPoints");
        press("glowView-glow");
        shown();
        shot(name + "5-glow-only");
        press("glowView-both");
        shown();
        QTest::qWait(300);
        shot(name + "6-side-by-side");
        reveal(item("glowAlsoGlow"));
        shot(name + "7-advanced-end");
    }
}

QTEST_MAIN(TestGlowPanel)
#include "tst_glowpanel.moc"
