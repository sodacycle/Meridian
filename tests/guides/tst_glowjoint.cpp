#include "guidesapp.h"
#include "../syntheticfits.h"
#include "fitspixelreader.h"
#include "skyglowservice.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QQmlProperty>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtTest>
#include <random>

static bool alike(const QImage &one, const QImage &other)
{
    if (one.size() != other.size()) return false;
    for (int y = 0; y < one.height(); ++y)
        for (int x = 0; x < one.width(); ++x) {
            const QRgb a = one.pixel(x, y), b = other.pixel(x, y);
            if (std::abs(qRed(a) - qRed(b)) > 2 || std::abs(qGreen(a) - qGreen(b)) > 2 || std::abs(qBlue(a) - qBlue(b)) > 2) return false;
        }
    return true;
}

struct Kind { bool place = true, topDown = true, border = false; double u = 0.36, v = 0.3; int width = 540, height = 960, seed = 3; };

static Kind kind(void (*change)(Kind &)) { Kind made; change(made); return made; }

class TestGlowJoint : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void everyModeChangesThePicture_data();
    void everyModeChangesThePicture();
    void automaticSaysWhatItChose();
    void finishAndUndo();
    void nextPhotoAndBack();
    void choicesComeBackLater();
    void twoWindows();
    void everySlider();
    void otherTools();
    void pointsByHand();
    void areasByHand();
    void outlineByHand();
    void marksSitOnTheSky_data();
    void marksSitOnTheSky();
    void nothingVanishesWhileBusy();
    void copiedSettings();
    void savingBesideThePhoto();
    void savingFromTheTelescope();
    void savingWhereNothingCanBeWritten();
    void stoppingASave();
    void tinyAndJpeg();
    void pictures();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<SkyGlowService> m_glow;
    std::unique_ptr<GuidesApp> m_app;

    void photo(const QString &name, const Kind &kind);
    void start(bool advanced, bool fresh = true);
    void open(const QString &name = "placed.fit");
    void settled() const;
    void mode(const QString &name);
    void unfold(bool points = false);
    void slide(const QString &name, double to);
    QImage look() const;
    double light(double u, double v) const;
    double slope() const { return light(0.12, 0.9) - light(0.88, 0.1); }
    int used() const;
    QVariant js(const QString &code) const;
    QVariant viewer(const QString &code) const { return js("shell.viewerManager.reusedViewer." + code); }
    QQuickItem *item(const QString &name) const { return seek(m_app->window()->contentItem(), name); }
    static QQuickItem *seek(QQuickItem *from, const QString &name);
    static void all(QQuickItem *from, const std::function<void(QQuickItem *)> &visit);
    void reveal(QQuickItem *one) const;
    void press(const QString &name);
    QPoint spot(double x, double y) const;
    void drag(const QPoint &from, const QPoint &to);
    QVariantMap byId(const QVariantList &list, int id) const;
    void shot(const QString &name);
};

void TestGlowJoint::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_glowjoint");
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


    photo("placed.fit", {});
    photo("next.fit", kind([](Kind &k) { k.u = 0.6; k.v = 0.65; k.seed = 4; }));
    photo("lost.fit", kind([](Kind &k) { k.place = false; }));
    photo("upside.fit", kind([](Kind &k) { k.topDown = false; }));
    photo("edges.fit", kind([](Kind &k) { k.border = true; }));
    photo("edges-upside.fit", kind([](Kind &k) { k.topDown = false; k.border = true; }));
    photo("tiny.fit", kind([](Kind &k) { k.place = false; k.width = 40; k.height = 30; }));
    QImage jpeg(300, 200, QImage::Format_RGB32);
    jpeg.fill(QColor(20, 20, 40));
    QVERIFY(jpeg.save(m_dir.filePath("finished.jpg")));
}

void TestGlowJoint::photo(const QString &name, const Kind &kind)
{
    using namespace SyntheticFits;
    const int W = kind.width, H = kind.height;
    std::mt19937 random(kind.seed);
    std::normal_distribution<double> grain(0.0, 12.0);
    std::uniform_real_distribution<double> anywhere(0.0, 1.0);
    std::vector<float> px[3];
    const double lamp[3] = { 900, 560, 300 }, tint[3] = { 1.2, 0.8, 1.0 };
    for (int c = 0; c < 3; ++c) px[c].resize(size_t(W) * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const double u = double(x) / W, v = double(y) / H, far = std::hypot(x - kind.u * W, y - kind.v * H) / 45.0;
            for (int c = 0; c < 3; ++c)
                px[c][size_t(y) * W + x] = float(1000 + lamp[c] * (0.25 * v + 0.8 * std::exp(-(u * u + (1 - v) * (1 - v)) * 3.0)) + tint[c] * 500 * std::exp(-far * far) + grain(random));
        }
    for (int n = 0; n < W * H / 2000; ++n) {
        const double sx = anywhere(random) * W, sy = anywhere(random) * H, peak = 300 + 9000 * std::pow(anywhere(random), 5);
        for (int y = std::max(0, int(sy) - 5); y < std::min(H, int(sy) + 6); ++y)
            for (int x = std::max(0, int(sx) - 5); x < std::min(W, int(sx) + 6); ++x)
                for (int c = 0; c < 3; ++c) px[c][size_t(y) * W + x] += float(peak * std::exp(-((x - sx) * (x - sx) + (y - sy) * (y - sy)) / 2.6));
    }
    if (kind.border)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (x < 40 || y < 70 || x >= W - 10) for (int c = 0; c < 3; ++c) px[c][size_t(y) * W + x] = 0.0f;

    QByteArray h = numberCard("SIMPLE", "T") + numberCard("BITPIX", "-32") + numberCard("NAXIS", "3") + numberCard("NAXIS1", QString::number(W))
                 + numberCard("NAXIS2", QString::number(H)) + numberCard("NAXIS3", "3") + textCard("ROWORDER", kind.topDown ? "TOP-DOWN" : "BOTTOM-UP");
    if (kind.place) h += numberCard("CRVAL1", "148.888") + numberCard("CRVAL2", "69.065") + numberCard("CRPIX1", QString::number(kind.u * W + 0.5))
                       + numberCard("CRPIX2", QString::number((kind.topDown ? kind.v : 1 - kind.v) * H + 0.5)) + numberCard("CD1_1", "-0.003")
                       + numberCard("CD1_2", "0") + numberCard("CD2_1", "0") + numberCard("CD2_2", "0.003") + textCard("CTYPE1", "RA---TAN") + textCard("CTYPE2", "DEC--TAN");
    h += textCard("OBJECT", "M 81") + numberCard("STACKCNT", "80") + textCard("CREATOR", "Meridian") + card("END");
    padToBlock(h, ' ');
    QByteArray data(qsizetype(W) * H * 12, Qt::Uninitialized);
    for (int c = 0; c < 3; ++c)
        for (int y = 0; y < H; ++y)
            qToBigEndian<float>(px[c].data() + size_t(kind.topDown ? y : H - 1 - y) * W, W, data.data() + (size_t(c) * H + y) * W * 4);
    padToBlock(data, '\0');
    QFile file(m_dir.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(h + data) > 0);
}

void TestGlowJoint::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
}

void TestGlowJoint::cleanup()
{
    m_app.reset();
    m_glow.reset();
}

void TestGlowJoint::start(bool advanced, bool fresh)
{
    m_app.reset();
    m_glow.reset();
    if (fresh) {
        QSettings().clear();
        for (const auto place : { QStandardPaths::AppDataLocation, QStandardPaths::AppLocalDataLocation, QStandardPaths::CacheLocation }) {
            const QString folder = QStandardPaths::writableLocation(place);
            if (folder.contains("tst_glowjoint")) QDir(folder).removeRecursively();
        }
    }
    {
        QSettings kept;
        kept.setValue("firstRun/consentAccepted", true);
        kept.setValue("firstRun/consentVersion", 3);
        kept.setValue("location/pinned", true);
        kept.setValue("location/latitude", 35.2);
        kept.setValue("location/longitude", -111.65);
        kept.setValue("app/tipsSeen", QStringList { "guides-off" });
    }
    m_glow = std::make_unique<SkyGlowService>();
    m_app = std::make_unique<GuidesApp>(QString(), [&](QQmlApplicationEngine &engine) { engine.rootContext()->setContextProperty("skyGlow", m_glow.get()); });
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    m_app->appSettings.setAdvanced(advanced);
    m_app->appSettings.setLanguage("en");
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
    m_app->window()->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_app->window()));
}

void TestGlowJoint::open(const QString &name)
{
    js(QString("shell.viewerManager.openInList('%1', ['%1', '%2'])").arg(m_dir.filePath(name), m_dir.filePath("next.fit")));
    QTRY_VERIFY(item("viewerPicture"));
    settled();
}

void TestGlowJoint::settled() const
{
    QTest::qWait(30);
    QTRY_VERIFY_WITH_TIMEOUT(!m_glow->busy(), 20000);
    QTest::qWait(10);
    QTRY_VERIFY_WITH_TIMEOUT(item("viewerImage") && item("viewerImage")->property("current").toBool(), 20000);
    QTest::qWait(30);
}

void TestGlowJoint::mode(const QString &name)
{
    press("glowMode-" + name);
    QCOMPARE(m_glow->mode(), name);
    settled();
}

void TestGlowJoint::unfold(bool points)
{
    if (!item("glowSection")) press("glowTools");
    QTRY_VERIFY(item("glowSection"));
    if (!points) return;
    if (!item("glowPoints")->property("checked").toBool()) press("glowPoints");
    settled();
    QTRY_VERIFY(item("glowOverlay"));
}

void TestGlowJoint::slide(const QString &name, double to)
{
    QQuickItem *slider = item(name);
    QVERIFY2(slider && slider->isEnabled(), qPrintable(name));
    for (int n = 0; n < 4; ++n) { reveal(slider); QTest::qWait(15); }
    const auto at = [&](double share) { return slider->mapToScene({ 12 + share * (slider->width() - 24), slider->height() / 2 }).toPoint(); };
    drag(at(slider->property("position").toDouble()), at(to));
    settled();
    QVERIFY2(std::abs(slider->property("value").toDouble() - to) < 0.06, qPrintable(QString("%1 %2").arg(name).arg(slider->property("value").toDouble())));
}

QImage TestGlowJoint::look() const
{
    QTest::mouseMove(m_app->window(), QPoint(m_app->window()->width() / 2, 4));
    QTest::qWait(250);
    QQuickItem *view = item("viewerPicture");
    return m_app->window()->grabWindow().copy(view->mapRectToScene(QRectF(0, 0, view->width(), view->height())).toRect());
}

double TestGlowJoint::light(double u, double v) const
{
    const QImage all = m_app->window()->grabWindow();
    const QPoint mid = spot(u, v);
    std::vector<int> seen;
    for (int y = -9; y <= 9; ++y)
        for (int x = -9; x <= 9; ++x) seen.push_back(qGray(all.pixel(mid + QPoint(x, y))));
    std::nth_element(seen.begin(), seen.begin() + seen.size() / 2, seen.end());
    return seen[seen.size() / 2];
}

int TestGlowJoint::used() const
{
    int count = 0;
    for (const QVariant &one : m_glow->points()) count += one.toMap()["used"].toBool();
    return count;
}

QVariant TestGlowJoint::js(const QString &code) const
{
    QObject *root = m_app->engine.rootObjects().first();
    QQmlExpression expression(qmlContext(root), root, code);
    const QVariant value = expression.evaluate();
    if (expression.hasError()) QTest::qFail(qPrintable(code + ": " + expression.error().toString()), __FILE__, __LINE__);
    return value;
}

void TestGlowJoint::all(QQuickItem *from, const std::function<void(QQuickItem *)> &visit)
{
    if (!from->isVisible()) return;
    visit(from);
    for (QQuickItem *child : from->childItems()) all(child, visit);
}

QQuickItem *TestGlowJoint::seek(QQuickItem *from, const QString &name)
{
    QQuickItem *found = nullptr;
    all(from, [&](QQuickItem *one) { if (!found && one->objectName() == name) found = one; });
    return found;
}

void TestGlowJoint::reveal(QQuickItem *one) const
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

void TestGlowJoint::press(const QString &name)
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

QPoint TestGlowJoint::spot(double x, double y) const
{
    QQuickItem *picture = item("viewerImage");
    return picture->mapToScene({ x * picture->width(), y * picture->height() }).toPoint();
}

void TestGlowJoint::drag(const QPoint &from, const QPoint &to)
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

QVariantMap TestGlowJoint::byId(const QVariantList &list, int id) const
{
    for (const QVariant &one : list) if (one.toMap()["id"].toInt() == id) return one.toMap();
    return {};
}

void TestGlowJoint::shot(const QString &name)
{
    const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS");
    if (folder.isEmpty()) return;
    QTest::qWait(250);
    QVERIFY(m_app->window()->grabWindow().save(folder + '/' + name + ".png"));
}

void TestGlowJoint::everyModeChangesThePicture_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name : { "placed.fit", "lost.fit", "upside.fit", "edges.fit" }) QTest::newRow(name) << QString(name);
}

void TestGlowJoint::everyModeChangesThePicture()
{
    QFETCH(QString, name);
    start(false);
    open(name);
    const QImage before = look();
    const double glowing = slope();
    QVERIFY2(glowing > 40, qPrintable(QString::number(glowing)));
    QMap<QString, QImage> seen;
    for (const char *kind : { "auto", "gentle", "strong" }) {
        mode(kind);
        seen[kind] = look();
        QVERIFY2(seen[kind] != before, kind);
        QVERIFY2(std::abs(slope()) < glowing * (m_glow->mode() == "strong" ? 0.33 : 0.6), qPrintable(QString("%1: %2 of %3").arg(kind).arg(slope()).arg(glowing)));
    }
    QVERIFY(seen["gentle"] != seen["strong"]);
    mode("off");
    QVERIFY(alike(look(), before));
}

void TestGlowJoint::automaticSaysWhatItChose()
{
    start(false);
    for (const char *name : { "placed.fit", "lost.fit" }) {
        open(name);
        mode("auto");
        const QString chosen = m_glow->chosen(), other = chosen == "strong" ? "gentle" : "strong";
        qInfo() << name << chosen << m_glow->reason() << m_glow->warning();
        QVERIFY(!chosen.isEmpty());
        QCOMPARE(item("glowReason")->property("text").toString(), m_glow->reason());
        QVERIFY(m_glow->reason().contains(chosen, Qt::CaseInsensitive));
        const QImage automatic = look();
        mode(chosen);
        QVERIFY(!item("glowReason"));
        QVERIFY(alike(look(), automatic));
        mode("auto");
        mode(other);
        QVERIFY(look() != automatic);
    }
}

void TestGlowJoint::finishAndUndo()
{
    start(false);
    open();
    const QImage before = look();
    press("finishPicture");
    settled();
    QCOMPARE(m_glow->mode(), QString("auto"));
    QVERIFY(item("glowReason"));
    const QImage finished = look();
    QVERIFY(finished != before);
    press("finishPicture");
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(alike(look(), before));

    press("finishPicture");
    settled();
    mode("strong");
    press("finishPicture");
    settled();
    QCOMPARE(m_glow->mode(), QString("strong"));
    mode("off");
    press("finishPicture");
    settled();
    mode("off");
    QVERIFY(look() != finished);
    QVERIFY(slope() > 25);
    press("finishPicture");
    settled();
    QVERIFY(alike(look(), before));
}

void TestGlowJoint::nextPhotoAndBack()
{
    start(false);
    open();
    mode("strong");
    const QImage strong = look();
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("next.fit"));
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(slope() > 40);
    press("finishPicture");
    settled();
    QTest::keyClick(m_app->window(), Qt::Key_Left);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("placed.fit"));
    settled();
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(alike(look(), strong));
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("next.fit"));
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
}

void TestGlowJoint::choicesComeBackLater()
{
    start(true);
    open();
    mode("strong");
    unfold(true);
    slide("glow-amount", 0.5);
    m_glow->addPoint(0.7, 0.4);
    settled();
    const QVariantList points = m_glow->points();
    press("glowPoints");
    settled();
    const QImage kept = look();
    start(true, false);
    open();
    QCOMPARE(m_glow->mode(), QString("strong"));
    unfold(true);
    QCOMPARE(m_glow->points(), points);
    press("glowPoints");
    settled();
    QVERIFY(alike(look(), kept));
    QCOMPARE(item("glow-amount")->property("value").toDouble(), m_glow->settings()["amount"].toDouble());
}

void TestGlowJoint::twoWindows()
{
    start(false);
    open();
    press("finishPicture");
    settled();
    const QImage first = look();
    js("appSettings.reuseViewerWindow = false");
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(m_dir.filePath("next.fit")));
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("next.fit"));
    QTRY_VERIFY(!m_glow->busy());
    QCOMPARE(m_glow->mode(), QString("off"));
    m_glow->setMode("strong");
    QTRY_VERIFY(!m_glow->busy());
    QTest::qWait(100);
    QTRY_VERIFY(alike(look(), first));
    m_app->window()->requestActivate();
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("placed.fit"));
    settled();
    QCOMPARE(m_glow->mode(), QString("auto"));
    QTRY_VERIFY(alike(look(), first));
    press("finishPicture");
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
}

void TestGlowJoint::everySlider()
{
    start(true);
    open();
    mode("strong");
    unfold();
    const QImage whole = look();
    slide("glow-count", 0.1);
    const auto few = m_glow->points().size();
    slide("glow-count", 0.95);
    QVERIFY2(m_glow->points().size() > few * 2, qPrintable(QString("%1 %2").arg(few).arg(m_glow->points().size())));
    slide("glow-count", 0.5);
    slide("glow-tolerance", 0.05);
    const int strict = used();
    slide("glow-tolerance", 0.95);
    QVERIFY2(used() > strict, qPrintable(QString("%1 %2").arg(strict).arg(used())));
    slide("glow-tolerance", 0.5);
    slide("glow-smoothness", 0.02);
    const QImage rough = look();
    slide("glow-smoothness", 0.98);
    QVERIFY(look() != rough);
    slide("glow-amount", 0.0);
    const double all = slope();
    slide("glow-amount", 0.5);
    const double half = slope();
    slide("glow-amount", 1.0);
    const double none = slope();
    QVERIFY2(all > 40 && half < all - 8 && std::abs(none) < half, qPrintable(QString("%1 %2 %3").arg(all).arg(half).arg(none)));
    slide("glow-smoothness", 0.5);
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(!whole.isNull());
}

void TestGlowJoint::otherTools()
{
    start(true);
    open();
    mode("gentle");
    unfold();
    const QImage gentle = look();
    press("glowWay-divide");
    settled();
    QVERIFY(m_glow->settings()["divide"].toBool() && look() != gentle);
    press("glowWay-subtract");
    settled();
    QVERIFY(alike(look(), gentle));
    press("glowSameShape");
    settled();
    QVERIFY(look() != gentle);
    press("glowSameShape");
    settled();
    press("glowShape-straight");
    settled();
    QCOMPARE(m_glow->mode(), QString("gentle"));
    QVERIFY(look() != gentle && item("glowShape-straight")->property("checked").toBool());
    press("glowShape-flexible");
    settled();
    QCOMPARE(m_glow->mode(), QString("strong"));
    QVERIFY(item("glow-smoothness")->isEnabled());
    press("glowShape-curve");
    settled();
    QCOMPARE(m_glow->mode(), QString("gentle"));
    QVERIFY(alike(look(), gentle));
    press("glowView-glow");
    settled();
    QVERIFY(light(0.12, 0.9) > light(0.88, 0.1) + 60);
    press("glowView-both");
    settled();
    QTest::qWait(300);
    QVERIFY(std::abs(slope()) < 65);
    QVERIFY(item("viewerBeforeSide"));
    press("glowView-picture");
    settled();
    slide("glow-count", 0.8);
    press("glowReset");
    QTRY_VERIFY(item("glowSureYes"));
    press("glowSureYes");
    QTRY_VERIFY(!m_glow->changedByHand());
    settled();
    QCOMPARE(m_glow->mode(), QString("auto"));
    QVERIFY(!item("glowReset")->isEnabled());
}

void TestGlowJoint::pointsByHand()
{
    start(true);
    open();
    mode("strong");
    unfold(true);
    const QVariantList automatic = m_glow->points();
    QVERIFY(automatic.size() > 20);
    QPointF free;
    double widest = 0;
    const auto shielded = [&](double u, double v) {
        for (const QVariant &one : m_glow->areas())
            if (std::hypot((one.toMap()["x"].toDouble() - u) * 540, (one.toMap()["y"].toDouble() - v) * 960) < 540 * one.toMap()["r"].toDouble() + 40) return true;
        return false;
    };
    for (double v = 0.05; v < 0.96; v += 0.01)
        for (double u = 0.06; u < 0.95; u += 0.01) {
            double near = 1e9;
            for (const QVariant &one : automatic) near = std::min(near, std::hypot((one.toMap()["x"].toDouble() - u) * 540, (one.toMap()["y"].toDouble() - v) * 960));
            if (shielded(u, v)) continue;
            if (near > widest) { widest = near; free = { u, v }; }
        }
    js(QString("shell.viewerManager.reusedViewer.zoomLevel = 1.6"));
    QQuickItem *view = item("viewerPicture");
    QTest::qWait(30);
    view->setProperty("contentX", std::clamp(free.x() * 540 * 1.6 - view->width() / 2, 0.0, std::max(0.0, 540 * 1.6 - view->width())));
    view->setProperty("contentY", std::clamp(free.y() * 960 * 1.6 - view->height() / 2, 0.0, std::max(0.0, 960 * 1.6 - view->height())));
    QTest::qWait(30);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, spot(free.x(), free.y()));
    QCOMPARE(m_glow->points().size(), automatic.size() + 1);
    const int id = m_glow->points().last().toMap()["id"].toInt();
    settled();
    QVERIFY(byId(m_glow->points(), id)["own"].toBool() && item(QString("glowPoint-%1").arg(id)));
    const QPoint from = spot(byId(m_glow->points(), id)["x"].toDouble(), byId(m_glow->points(), id)["y"].toDouble());
    drag(from, from + QPoint(4, 6));
    settled();
    const QVariantMap moved = byId(m_glow->points(), id);
    QVERIFY((spot(moved["x"].toDouble(), moved["y"].toDouble()) - from - QPoint(4, 6)).manhattanLength() <= 3);
    press("glowUndo");
    settled();
    QVERIFY((spot(byId(m_glow->points(), id)["x"].toDouble(), byId(m_glow->points(), id)["y"].toDouble()) - from).manhattanLength() <= 2);
    press("glowRedo");
    settled();
    QCOMPARE(byId(m_glow->points(), id), moved);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, from + QPoint(4, 6));
    settled();
    QVERIFY(byId(m_glow->points(), id).isEmpty());

    const QRectF seen = view->mapRectToScene(QRectF(20, 20, view->width() - 40, view->height() - 40));
    QVariantMap one;
    for (const QVariant &each : automatic) if (seen.contains(spot(each.toMap()["x"].toDouble(), each.toMap()["y"].toDouble()))) one = each.toMap();
    QVERIFY(!one.isEmpty());
    const int known = one["id"].toInt();
    const QPoint at = spot(one["x"].toDouble(), one["y"].toDouble());
    drag(at, at + QPoint(8, -9));
    settled();
    QVERIFY(byId(m_glow->points(), known)["own"].toBool());
    QCOMPARE(m_glow->points().size(), automatic.size());
    QTest::keyClick(m_app->window(), Qt::Key_Delete);
    settled();
    QVERIFY(byId(m_glow->points(), known).isEmpty());
    int strangers = 0;
    for (const QVariant &each : m_glow->points()) strangers += byId(automatic, each.toMap()["id"].toInt()).isEmpty();
    QVERIFY2(strangers == 0, qPrintable(QString::number(strangers)));
    QCOMPARE(m_glow->points().size(), automatic.size() - 1);
    press("glowPlaceAgain");
    settled();
    QCOMPARE(m_glow->points(), automatic);
    press("glowUndo");
    settled();
    QCOMPARE(m_glow->points().size(), automatic.size() - 1);
}

void TestGlowJoint::areasByHand()
{
    start(true);
    open();
    mode("strong");
    unfold(true);
    const auto areas = m_glow->areas();
    QVERIFY(!areas.isEmpty());
    const auto inside = [&](const QVariantMap &area) {
        int count = 0;
        for (const QVariant &one : m_glow->points())
            count += one.toMap()["used"].toBool() && std::hypot((one.toMap()["x"].toDouble() - area["x"].toDouble()) * 540, (one.toMap()["y"].toDouble() - area["y"].toDouble()) * 960) < 540 * area["r"].toDouble() * 0.9;
        return count;
    };
    const QVariantMap wanted { { "x", 0.65 }, { "y", 0.7 }, { "r", 60 / item("viewerImage")->width() } };
    QVERIFY(inside(wanted) > 2);
    press("glowCircle");
    QTRY_VERIFY(item("glowPaper"));
    drag(spot(0.65, 0.7), spot(0.65, 0.7) + QPoint(60, 0));
    settled();
    QCOMPARE(m_glow->areas().size(), areas.size() + 1);
    const int id = m_glow->areas().last().toMap()["id"].toInt();
    QVERIFY2(std::abs(byId(m_glow->areas(), id)["r"].toDouble() - wanted["r"].toDouble()) < 0.01, qPrintable(byId(m_glow->areas(), id)["r"].toString()));
    QCOMPARE(inside(byId(m_glow->areas(), id)), 0);
    QPoint at = spot(0.65, 0.7);
    drag(at, at + QPoint(-30, 20));
    settled();
    QVariantMap area = byId(m_glow->areas(), id);
    QVERIFY((spot(area["x"].toDouble(), area["y"].toDouble()) - at - QPoint(-30, 20)).manhattanLength() <= 3);
    at = spot(area["x"].toDouble(), area["y"].toDouble());
    const double width = item("viewerImage")->width();
    const int edge = qRound(area["r"].toDouble() * width);
    drag(at + QPoint(0, edge), at + QPoint(0, edge - 25));
    settled();
    QVERIFY(std::abs(byId(m_glow->areas(), id)["r"].toDouble() * width - edge + 25) < 3);
    press("glowUndo");
    settled();
    QVERIFY(std::abs(byId(m_glow->areas(), id)["r"].toDouble() * width - edge) < 2);
    press("glowRedo");
    settled();
    QVERIFY(std::abs(byId(m_glow->areas(), id)["r"].toDouble() * width - edge + 25) < 3);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, at);
    QTest::keyClick(m_app->window(), Qt::Key_Delete);
    settled();
    QCOMPARE(m_glow->areas(), areas);

    const QVariantMap known = areas.first().toMap();
    at = spot(known["x"].toDouble(), known["y"].toDouble());
    drag(at, at + QPoint(12, 15));
    settled();
    QCOMPARE(m_glow->areas().size(), areas.size());
    const QVariantMap mine = byId(m_glow->areas(), known["id"].toInt());
    QVERIFY(mine["own"].toBool());
    QCOMPARE(mine["r"], known["r"]);
    QTest::keyClick(m_app->window(), Qt::Key_Delete);
    settled();
    QCOMPARE(m_glow->areas().size(), areas.size() - 1);
    press("glowUndo");
    press("glowUndo");
    settled();
    QCOMPARE(m_glow->areas(), areas);
}

void TestGlowJoint::outlineByHand()
{
    start(true);
    open("upside.fit");
    mode("strong");
    unfold();
    press("glowFree");
    settled();
    QTRY_VERIFY(item("glowPaper"));
    QQuickWindow *window = m_app->window();
    const QPoint mid = spot(0.6, 0.7);
    const auto round = [&](double turn) { return mid + QPoint(qRound(50 * std::cos(turn)), qRound(35 * std::sin(turn))); };
    QTest::mousePress(window, Qt::LeftButton, {}, round(0));
    for (int n = 1; n < 60; ++n) QTest::mouseMove(window, round(n * 0.105));
    QTest::mouseRelease(window, Qt::LeftButton, {}, round(6.2));
    const int id = m_glow->areas().last().toMap()["id"].toInt();
    const double width = item("viewerImage")->width();
    settled();
    QVariantMap area = byId(m_glow->areas(), id);
    QCOMPARE(area["kind"].toString(), QString("free"));
    QVERIFY((spot(area["x"].toDouble(), area["y"].toDouble()) - mid).manhattanLength() <= 4);
    QVERIFY(std::abs(area["r"].toDouble() * width - 50) < 4);
    for (const QVariant &one : m_glow->points()) {
        const QPoint far = spot(one.toMap()["x"].toDouble(), one.toMap()["y"].toDouble()) - mid;
        QVERIFY(!one.toMap()["used"].toBool() || std::hypot(far.x() / 45.0, far.y() / 31.0) > 1);
    }
    drag(mid, mid + QPoint(-20, -30));
    settled();
    area = byId(m_glow->areas(), id);
    const QPoint now = spot(area["x"].toDouble(), area["y"].toDouble());
    QVERIFY((now - mid - QPoint(-20, -30)).manhattanLength() <= 5);
    drag(now + QPoint(50, 0), now + QPoint(75, 0));
    settled();
    area = byId(m_glow->areas(), id);
    QVERIFY2(std::abs(area["r"].toDouble() * width - 75) < 6, qPrintable(QString::number(area["r"].toDouble() * width)));
    QTest::keyClick(window, Qt::Key_Delete);
    settled();
    QVERIFY(byId(m_glow->areas(), id).isEmpty());
}

void TestGlowJoint::marksSitOnTheSky_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("trim");
    QTest::newRow("top down") << "placed.fit" << false;
    QTest::newRow("bottom up") << "upside.fit" << false;
    QTest::newRow("top down, trimmed") << "edges.fit" << true;
    QTest::newRow("bottom up, trimmed") << "edges-upside.fit" << true;
}

void TestGlowJoint::marksSitOnTheSky()
{
    QFETCH(QString, name);
    QFETCH(bool, trim);
    start(true);
    open(name);
    mode("strong");
    const QSize whole = item("viewerImage")->property("sourceSize").toSize();
    if (trim) {
        press("trimEdges");
        settled();
        QVERIFY(item("viewerImage")->property("sourceSize").toSize().width() < whole.width());
    }
    unfold(true);
    QCOMPARE(item("viewerImage")->property("sourceSize").toSize(), whole);
    const double object = light(0.36, 0.3), mirrored = light(0.36, 0.7);
    QVERIFY2(object > mirrored + 30, qPrintable(QString("%1 %2").arg(object).arg(mirrored)));
    QVariantMap area;
    for (const QVariant &one : m_glow->areas()) if (std::abs(one.toMap()["x"].toDouble() - 0.36) < 0.02 && std::abs(one.toMap()["y"].toDouble() - 0.3) < 0.02) area = one.toMap();
    QVERIFY(!area.isEmpty() && !area["own"].toBool());
    QQuickItem *mark = item(QString("glowArea-%1").arg(area["id"].toInt()));
    QVERIFY(mark && (mark->mapToScene({ mark->width() / 2, mark->height() / 2 }) - QPointF(spot(0.36, 0.3))).manhattanLength() < 12);
    const double room = std::sqrt(item("viewerImage")->width() * item("viewerImage")->height() / m_glow->points().size());
    int near = 0, border = 0;
    for (const QVariant &one : m_glow->points()) {
        const QVariantMap point = one.toMap();
        QQuickItem *dot = item(QString("glowPoint-%1").arg(point["id"].toInt()));
        QVERIFY(dot && (dot->mapToScene({ dot->width() / 2, dot->height() / 2 }) - QPointF(spot(point["x"].toDouble(), point["y"].toDouble()))).manhattanLength() < 3);
        QVERIFY2(dot->width() < 0.8 * room, qPrintable(QString("%1 of %2").arg(dot->width()).arg(room)));
        near += point["used"].toBool() && std::hypot((point["x"].toDouble() - 0.36) * 540, (point["y"].toDouble() - 0.3) * 960) < 45;
        border += trim && point["used"].toBool() && (point["x"].toDouble() * 540 < 38 || point["y"].toDouble() * 960 < 68);
    }
    QCOMPARE(near, 0);
    QCOMPARE(border, 0);
    if (!trim) return;
    press("glowPoints");
    settled();
    QVERIFY(item("viewerImage")->property("sourceSize").toSize().width() < whole.width());
}

void TestGlowJoint::nothingVanishesWhileBusy()
{
    start(true);
    open();
    mode("strong");
    unfold(true);
    int busy = 0, bare = 0, blank = 0, missing = 0, black = 0;
    connect(m_glow.get(), &SkyGlowService::changed, this, [&] {
        busy += m_glow->busy();
        bare += m_glow->points().isEmpty() || (m_glow->areas().isEmpty() && m_glow->mode() == "strong" && !m_glow->busy());
    });
    const auto watch = [&] {
        blank += !item("viewerImage")->property("ready").toBool();
        missing += !item("glowOverlay");
    };
    for (const char *key : { "count", "tolerance", "smoothness", "amount" })
        for (int n = 1; n < 40; ++n) {
            m_glow->set(key, n / 40.0);
            QTest::qWait(8);
            watch();
        }
    m_glow->set("amount", 1.0);
    settled();
    QVERIFY(busy > 30);
    QCOMPARE(bare, 0);
    QVERIFY(!m_glow->areas().isEmpty());
    for (int round = 0; round < 3; ++round)
        for (const char *name : { "gentle", "strong", "auto" }) {
            press(QString("glowMode-") + name);
            for (int n = 0; n < 12; ++n) {
                watch();
                black += light(0.36, 0.3) < 20;
                QTest::qWait(3);
            }
        }
    settled();
    m_glow->disconnect(this);
    QVERIFY2(bare == 0 && blank == 0 && missing == 0 && black == 0, qPrintable(QString("lists empty %1, picture empty %2, marks gone %3, black %4").arg(bare).arg(blank).arg(missing).arg(black)));
}

void TestGlowJoint::copiedSettings()
{
    start(true);
    open();
    mode("strong");
    unfold(true);
    QVERIFY(!item("glowUseCopied")->isEnabled());
    slide("glow-smoothness", 0.8);
    m_glow->addPoint(0.7, 0.4);
    press("glowCopy");
    const QVariantMap copied = m_glow->settings();
    item("glowSection")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Right);
    QTRY_COMPARE(m_glow->path(), m_dir.filePath("next.fit"));
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
    press("glowUseCopied");
    settled();
    QCOMPARE(m_glow->mode(), QString("strong"));
    QCOMPARE(m_glow->settings(), copied);
    for (const QVariant &one : m_glow->points()) QVERIFY(!one.toMap()["own"].toBool());
    QVERIFY(std::abs(slope()) < 25);
}

static QByteArray sumOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1) : QByteArray();
}

void TestGlowJoint::savingBesideThePhoto()
{
    QTemporaryDir place;
    const QString path = place.filePath("mine.fit");
    QVERIFY(QFile::copy(m_dir.filePath("placed.fit"), path));
    const QByteArray before = sumOf(path);
    start(true);
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(path));
    QTRY_VERIFY(item("viewerPicture"));
    settled();
    mode("strong");
    unfold();
    press("glowAlsoGlow");
    press("glowSave");
    QTRY_VERIFY(!m_glow->saving());
    QTRY_VERIFY(item("glowSaved"));
    QVERIFY(QFileInfo(m_glow->savedPath()).dir() == QDir(place.path()) && QFileInfo::exists(m_glow->savedPath()) && QFileInfo::exists(m_glow->savedGlowPath()));
    QVERIFY(item("glowSaved")->property("text").toString().contains(QFileInfo(m_glow->savedPath()).fileName()));
    QVERIFY(item("glowSaved")->property("text").toString().contains(QFileInfo(m_glow->savedGlowPath()).fileName()));
    QCOMPARE(sumOf(path), before);
    QCOMPARE(QDir(place.path()).entryList(QDir::Files).size(), 3);
    const QString saved = m_glow->savedPath();
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(saved));
    QTRY_COMPARE(m_glow->path(), saved);
    settled();
    QCOMPARE(m_glow->mode(), QString("off"));
    QVERIFY(std::abs(slope()) < 25);
}

void TestGlowJoint::savingFromTheTelescope()
{
    QTemporaryDir telescope;
    const QString path = telescope.filePath("mine.fit");
    QVERIFY(QFile::copy(m_dir.filePath("placed.fit"), path));
    start(false);
    m_glow->setTelescope(telescope.path());
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(path));
    QTRY_VERIFY(item("viewerPicture"));
    settled();
    mode("gentle");
    press("glowSave");
    QTRY_VERIFY(!m_glow->saving());
    QVERIFY(m_glow->needsFolder());
    QTRY_VERIFY(item("glowSaved"));
    QCOMPARE(item("glowSaved")->property("text").toString(), m_glow->lastError());
    QVERIFY(!item("glowNeedsFolder"));
    QCOMPARE(item("glowSave")->property("text").toString(), QString::fromUtf8("Choose another folder…"));
    QCOMPARE(QDir(telescope.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
    QTemporaryDir elsewhere;
    m_glow->save(false, elsewhere.path());
    QTRY_VERIFY(!m_glow->saving());
    QVERIFY(QFileInfo::exists(m_glow->savedPath()) && !m_glow->needsFolder());
    QTRY_COMPARE(item("glowSave")->property("text").toString(), QString("Save for Siril"));
}

void TestGlowJoint::savingWhereNothingCanBeWritten()
{
    QTemporaryDir place;
    const QString path = place.filePath("mine.fit");
    QVERIFY(QFile::copy(m_dir.filePath("placed.fit"), path));
    start(false);
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(path));
    QTRY_VERIFY(item("viewerPicture"));
    settled();
    mode("gentle");
    m_glow->save(false, place.filePath("missing"));
    QTRY_VERIFY(!m_glow->saving());
    QVERIFY(m_glow->needsFolder() && !m_glow->lastError().isEmpty());
    QTRY_VERIFY(item("glowSaved"));
    QVERIFY(!item("glowNeedsFolder"));
}

void TestGlowJoint::stoppingASave()
{
    QTemporaryDir place;
    const QString path = place.filePath("large.fit");
    photo("large.fit", kind([](Kind &k) { k.width = 2160; k.height = 3840; }));
    QVERIFY(QFile::rename(m_dir.filePath("large.fit"), path));
    start(false);
    js(QString("shell.viewerManager.openInList('%1', ['%1'])").arg(path));
    QTRY_VERIFY(item("viewerPicture"));
    settled();
    mode("strong");
    QQuickItem *save = item("glowSave");
    reveal(save);
    QTest::qWait(60);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, save->mapToScene({ 20, 10 }).toPoint());
    QVERIFY(m_glow->saving());
    QTRY_VERIFY(item("glowStop") && item("glowSaving"));
    const QPoint stop = item("glowStop")->mapToScene({ 20, 10 }).toPoint();
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, stop);
    QTRY_VERIFY(!m_glow->saving());
    QVERIFY2(m_glow->savedPath().isEmpty(), "the save was faster than the click");
    QCOMPARE(QDir(place.path()).entryList(QDir::Files | QDir::Hidden).size(), 1);
    QTRY_VERIFY(item("glowSaved") && item("glowSave"));
    QCOMPARE(item("glowSaved")->property("text").toString(), m_glow->lastError());
}

void TestGlowJoint::tinyAndJpeg()
{
    start(true);
    for (const char *name : { "tiny.fit", "finished.jpg" }) {
        open(name);
        QTRY_VERIFY(item("glowReason"));
        QVERIFY(!m_glow->available() && !m_glow->whyNot().isEmpty());
        QCOMPARE(item("glowReason")->property("text").toString(), m_glow->whyNot());
        QVERIFY(!item("glowMode-auto")->isEnabled() && !item("glowSave")->isEnabled());
        QCOMPARE(item("glowMode-auto")->property("tip").toString(), m_glow->whyNot());
    }
    open("tiny.fit");
    press("finishPicture");
    settled();
    QVERIFY(!viewer("look").toString().contains("gl="));
    press("finishPicture");
    settled();
}

void TestGlowJoint::pictures()
{
    if (qEnvironmentVariable("MERIDIAN_SHOTS").isEmpty()) QSKIP("Only when pictures are asked for");
    const QString language = qEnvironmentVariable("MERIDIAN_SHOTS_LANGUAGE");
    for (const QSize size : { QSize(900, 600), QSize(1280, 800) }) {
        const QString name = QString("%1x%2-").arg(size.width()).arg(size.height());
        start(false);
        m_app->window()->resize(size);
        if (!language.isEmpty()) m_app->appSettings.setLanguage(language);
        open();
        shot(name + "1-simple-off");
        mode("auto");
        shot(name + "2-simple-automatic");
        m_app->appSettings.setAdvanced(true);
        mode("strong");
        unfold(true);
        for (int n = 0; n < 4; ++n) { reveal(item("glowTools")); QTest::qWait(20); }
        shot(name + "3-advanced-points");
        press("glowPoints");
        press("glowView-glow");
        settled();
        shot(name + "4-advanced-glow-only");
        press("glowView-both");
        settled();
        QTest::qWait(400);
        shot(name + "5-advanced-side-by-side");
        press("glowView-picture");
        press("glowPoints");
        reveal(item("glowShape-curve"));
        settled();
        shot(name + "7-advanced-shape");
        reveal(item("savePicture"));
        shot(name + "8-advanced-end");
    }
    start(false);
    m_app->window()->resize(1280, 800);
    open("upside.fit");
    press("finishPicture");
    settled();
    shot("1280x800-6-finished");
}

QTEST_MAIN(TestGlowJoint)
#include "tst_glowjoint.moc"
