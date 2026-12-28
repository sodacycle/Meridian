#include "guidesapp.h"
#include "../madeupstars.h"

#include <QApplication>
#include <QFileDialog>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestCurvePage : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void emptyPageOnlyWithAdvanced();
    void choosingStarsAndNights();
    void pointingAtTheGraph();
    void fitsInEveryLanguage_data();
    void fitsInEveryLanguage();
    void advancedControls();
    void advancedFitsSmallWindows_data() { fitsInEveryLanguage_data(); }
    void advancedFitsSmallWindows();
    void savingWithTheFileWindow_data();
    void savingWithTheFileWindow();
    void pictures();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<QTemporaryDir> m_files;
    std::unique_ptr<GuidesApp> m_app;

    QStringList write();
    void load(const QStringList &files);
    QQuickItem *item(const QString &name) const;
    QVariant js(const QString &code) const;
    void save(const QString &name);
    void answerDialog(const QString &path);
    QString m_suggested;
};

void TestCurvePage::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_curvepage");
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

void TestCurvePage::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    QSettings().clear();
    m_files.reset(new QTemporaryDir);
    {
        QSettings kept;
        kept.setValue("firstRun/consentAccepted", true);
        kept.setValue("firstRun/consentVersion", 3);
        kept.setValue("location/pinned", true);
        kept.setValue("location/latitude", 35.2);
        kept.setValue("location/longitude", -111.65);
        kept.setValue("app/tipsSeen", QStringList { "guides-off" });
    }
    m_app.reset(new GuidesApp);
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
    m_app->appSettings.setLanguage("en");
}

void TestCurvePage::cleanup()
{
    m_app.reset();
    m_files.reset();
}

QVariant TestCurvePage::js(const QString &code) const
{
    QObject *root = m_app->engine.rootObjects().first();
    QQmlExpression expression(qmlContext(root), root, code);
    const QVariant value = expression.evaluate();
    if (expression.hasError()) qWarning() << expression.error();
    return value;
}

QQuickItem *TestCurvePage::item(const QString &name) const
{
    QList<QQuickItem *> items { m_app->window()->contentItem() };
    while (!items.isEmpty()) {
        QQuickItem *one = items.takeLast();
        if (!one->isVisible()) continue;
        if (one->objectName() == name) return one;
        items << one->childItems();
    }
    return nullptr;
}

QStringList TestCurvePage::write()
{
    using namespace MadeUpStars;
    QStringList files;
    const auto put = [&](const QString &name, const QByteArray &text) {
        files << m_files->filePath(name + ".csv");
        QFile file(files.last());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    };
    Night quiet;
    quiet.name = "HD 12345";
    quiet.start = QDateTime(QDate(2026, 11, 3), QTime(3, 0), QTimeZone::utc());
    put(quiet.name, file(quiet));

    Night dimming;
    dimming.name = "Algol";
    dimming.start = QDateTime(QDate(2026, 11, 29), QTime(2, 30), QTimeZone::utc());
    dimming.hours = 6;
    dimming.level = [](double hour) { return 7.4 + dip(hour, 3.0, 2.3, 0.65); };
    dimming.cloud = [](double hour) { return dip(hour, 4.9, 0.25, 1.0); };
    put(dimming.name, file(dimming));

    QByteArray rr = heading();
    for (int i = 0; i < 3; ++i) {
        Night night;
        night.name = "RR Lyr";
        night.start = QDateTime(QDate(2026, 11, 21), QTime(3, 30), QTimeZone::utc()).addDays(i * 2);
        night.hours = 5.0 - i;
        night.seed = 7 + i;
        night.shift = i * 0.06;
        night.level = [i](double hour) { return 7.2 + sawtooth(hour + i * 5.0, 13.6, 0.8); };
        rr += rows(night);
    }
    put("RR Lyr", rr);
    return files;
}

void TestCurvePage::load(const QStringList &files)
{
    QSignalSpy done(&m_app->lightCurves, &LightCurves::changed);
    m_app->lightCurves.setFiles(files);
    QVERIFY(done.wait(20000));
}

void TestCurvePage::save(const QString &name)
{
    QTest::qWait(250);
    const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS");
    if (!folder.isEmpty()) QVERIFY(m_app->window()->grabWindow().save(folder + '/' + name + ".png"));
}

void TestCurvePage::emptyPageOnlyWithAdvanced()
{
    js("shell.setAdvanced(false)");
    QVERIFY(!js("shell.pagesIn('photos').some(function(p) { return p.key === 'lightcurves' })").toBool());
    js("shell.setAdvanced(true); shell.go('lightcurves')");
    QTRY_VERIFY(item("curvesCopy"));
    QVERIFY(!item("curveGraph"));
    js("shell.setAdvanced(false)");
    QTRY_COMPARE(js("shell.page").toString(), QStringLiteral("objects"));
    load(write());
    QVERIFY(js("shell.pagesIn('photos').some(function(p) { return p.key === 'lightcurves' })").toBool());
    js("shell.go('lightcurves')");
    QTRY_VERIFY(item("curveGraph"));
    QVERIFY(!item("curvesCopy"));
}

void TestCurvePage::choosingStarsAndNights()
{
    load(write());
    js("shell.go('lightcurves')");
    QTRY_VERIFY(item("curveGraph"));
    QQuickItem *graph = item("curveGraph");
    QTRY_COMPARE(graph->property("star").toString(), QStringLiteral("algol|0"));
    QVERIFY(!item("curveNight"));
    QTRY_VERIFY(item("curveStar-1"));
    QQuickItem *second = item("curveStar-1");
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, second->mapToScene({ 40, 90 }).toPoint());
    QTRY_COMPARE(graph->property("star").toString(), QStringLiteral("rr lyr|0"));
    QTRY_VERIFY(item("curveNight"));
    QQuickItem *choice = item("curveNight");
    QCOMPARE(choice->property("count").toInt(), 4);
    QCOMPARE(choice->property("currentIndex").toInt(), 0);
    choice->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    QTRY_COMPARE(graph->property("night").toString(), QStringLiteral("2026-11-24"));
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    QTRY_COMPARE(graph->property("night").toString(), QStringLiteral("2026-11-22"));
    item("curveStars")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    QTRY_COMPARE(graph->property("star").toString(), QStringLiteral("hd 12345|0"));
    QCOMPARE(graph->property("night").toString(), QString());
    load({});
    QTRY_VERIFY(item("curvesCopy") || js("shell.page").toString() != "lightcurves");
}

void TestCurvePage::pointingAtTheGraph()
{
    load(write());
    js("shell.go('lightcurves')");
    QTRY_VERIFY(item("curveGraph"));
    auto *graph = qobject_cast<LightCurveView *>(item("curveGraph"));
    QVERIFY(graph);
    QTest::qWait(200);
    QTest::mouseMove(m_app->window(), graph->mapToScene(graph->placeOf(0, 500)).toPoint());
    QTRY_VERIFY(item("curvePointed"));
    QTest::mouseMove(m_app->window(), { 5, 5 });
    QTRY_VERIFY(!item("curvePointed"));
}

void TestCurvePage::fitsInEveryLanguage_data()
{
    QTest::addColumn<QString>("code");
    for (const char *code : { "en", "de", "es", "fr", "it", "ja", "pt_BR", "zh_CN" }) QTest::newRow(code) << QString::fromLatin1(code);
}

void TestCurvePage::fitsInEveryLanguage()
{
    QFETCH(QString, code);
    m_app->appSettings.setLanguage(code);
    load(write());
    js("shell.go('lightcurves')");
    for (const QSize size : { QSize(800, 600), QSize(1200, 800) }) {
        m_app->window()->resize(size);
        for (int star = 0; star < 3; ++star) {
            QTest::qWait(150);
            QTRY_VERIFY(item(QStringLiteral("curveStar-%1").arg(star)) || star == 2);
            item("curveStars")->forceActiveFocus();
            if (star > 0) QTest::keyClick(m_app->window(), Qt::Key_Down);
            QTest::qWait(100);
            const QRectF room(0, 0, size.width(), size.height());
            QQuickItem *graph = item("curveGraph"), *sentence = item("curveSentence");
            QVERIFY(graph && sentence);
            const QRectF drawn = graph->mapRectToScene(graph->boundingRect()), said = sentence->mapRectToScene(sentence->boundingRect());
            QVERIFY2(room.contains(drawn), qPrintable(QStringLiteral("%1 %2").arg(size.width()).arg(star)));
            QVERIFY2(room.contains(said), qPrintable(QStringLiteral("%1 %2: %3").arg(size.width()).arg(star).arg(said.bottom())));
            QVERIFY2(graph->height() > 120, qPrintable(QStringLiteral("%1 %2: %3 high").arg(size.width()).arg(star).arg(graph->height())));
            QVERIFY(!said.intersects(drawn));
        }
    }
}

void TestCurvePage::advancedControls()
{
    load(write());
    js("shell.setAdvanced(false); shell.go('lightcurves')");
    QTRY_VERIFY(item("curveGraph"));
    for (const char *name : { "curveView", "curveAdjust", "curveSave" }) QVERIFY2(!item(name), name);
    js("shell.setAdvanced(true)");
    QTRY_VERIFY(item("curveView"));
    auto *graph = item("curveGraph");

    const auto click = [&](const char *name) {
        QQuickItem *one = item(name);
        QVERIFY2(one, name);
        QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, one->mapToScene({ 12, one->height() / 2 }).toPoint());
    };
    const auto choose = [&](const char *name, int key) {
        QQuickItem *one = item(name);
        QVERIFY2(one, name);
        one->forceActiveFocus();
        QTest::keyClick(m_app->window(), Qt::Key(key));
    };
    click("curveAdjust");
    QTRY_VERIFY(item("curveMinutes"));
    QTest::qWait(150);
    choose("curveMinutes", Qt::Key_Down);
    QTRY_COMPARE(graph->property("minutes").toInt(), 10);
    click("curveBars");
    QTRY_VERIFY(graph->property("errorBars").toBool());
    click("curveHide");
    QTRY_VERIFY(graph->property("hideWeak").toBool());
    const int weak = m_app->lightCurves.weakPoints("algol|0", {});
    QVERIFY(weak > 0);
    choose("curveError", Qt::Key_Up);
    QTRY_VERIFY(m_app->lightCurves.weakPoints("algol|0", {}) > weak);
    choose("curveSignal", Qt::Key_Down);
    QTRY_COMPARE(m_app->lightCurves.limits().signal, 20.0);
    QCOMPARE(graph->property("star").toString(), QStringLiteral("algol|0"));
    QTest::keyClick(m_app->window(), Qt::Key_Escape);
    QTRY_VERIFY(!item("curveMinutes"));

    choose("curveView", Qt::Key_Down);
    QTRY_VERIFY(item("curveTable"));
    QCOMPARE(item("curveTable")->property("count").toInt(), m_app->lightCurves.pointCount("algol|0", {}));
    QVERIFY(!item("curveGraph"));
    choose("curveView", Qt::Key_Down);
    QTRY_VERIFY(item("curveGraph"));
    QVERIFY(graph->property("position").toBool());

    js("shell.setAdvanced(false)");
    QTRY_VERIFY(!item("curveView"));
    QVERIFY(!graph->property("position").toBool());
    QVERIFY(!graph->property("errorBars").toBool());
    QVERIFY(!graph->property("hideWeak").toBool());
    QCOMPARE(graph->property("minutes").toInt(), 5);
    QCOMPARE(m_app->lightCurves.weakPoints("algol|0", {}), weak);
    js("shell.setAdvanced(true)");
    QTRY_COMPARE(graph->property("minutes").toInt(), 10);
}

void TestCurvePage::advancedFitsSmallWindows()
{
    QFETCH(QString, code);
    m_app->appSettings.setLanguage(code);
    load(write());
    js("shell.setAdvanced(true); shell.go('lightcurves')");
    for (const QSize size : { QSize(800, 600), QSize(1200, 800) }) {
        m_app->window()->resize(size);
        QTest::qWait(200);
        const QRectF room(0, 0, size.width(), size.height());
        for (int star = 0; star < 2; ++star) {
            item("curveStars")->forceActiveFocus();
            if (star > 0) QTest::keyClick(m_app->window(), Qt::Key_Down);
            QTest::qWait(100);
            QQuickItem *graph = item("curveGraph");
            QVERIFY(graph);
            QVERIFY2(graph->height() > 100, qPrintable(QStringLiteral("%1 %2: %3 high").arg(size.width()).arg(star).arg(graph->height())));
            for (const char *name : { "curveView", "curveAdjust", "curveSave", "curveSentence", "curveGraph" }) {
                QQuickItem *one = item(name);
                QVERIFY2(one && room.contains(one->mapRectToScene(one->boundingRect())), name);
            }
        }
        QTest::keyClick(m_app->window(), Qt::Key_Up);
        QQuickItem *adjust = item("curveAdjust");
        QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, adjust->mapToScene({ 12, 12 }).toPoint());
        QTRY_VERIFY(item("curveError"));
        QTest::qWait(150);
        for (const char *name : { "curveMinutes", "curveHide", "curveError" }) {
            QQuickItem *one = item(name);
            const QRectF at = one->mapRectToScene(one->boundingRect());
            QVERIFY2(room.contains(at), qPrintable(QStringLiteral("%1 %2: %3 %4").arg(size.width()).arg(name).arg(at.right()).arg(at.bottom())));
        }
        QTest::keyClick(m_app->window(), Qt::Key_Escape);
        QTRY_VERIFY(!item("curveError"));

        item("curveView")->forceActiveFocus();
        QTest::keyClick(m_app->window(), Qt::Key_Down);
        QTRY_VERIFY(item("curveTable"));
        QTest::qWait(150);
        QStringList cut;
        QList<QQuickItem *> look { item("curveStars"), item("curveTable")->parentItem() };
        while (!look.isEmpty()) {
            QQuickItem *one = look.takeLast();
            if (!one->isVisible()) continue;
            if (one->property("truncated").toBool()) cut << one->property("text").toString();
            look << one->childItems();
        }
        QVERIFY2(cut.isEmpty(), qPrintable(QStringLiteral("%1: %2").arg(size.width()).arg(cut.join(" | "))));
        QTest::keyClick(m_app->window(), Qt::Key_Up);
        QTRY_VERIFY(item("curveGraph"));
    }
}

void TestCurvePage::answerDialog(const QString &path)
{
    m_suggested.clear();
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, timer, path] {
        const auto windows = QApplication::topLevelWidgets();
        for (QWidget *one : windows) {
            auto *dialog = qobject_cast<QFileDialog *>(one);
            if (!dialog || !dialog->isVisible()) continue;
            timer->stop();
            timer->deleteLater();
            auto *name = dialog->findChild<QLineEdit *>("fileNameEdit");
            m_suggested = dialog->directory().filePath(name ? name->text() : QString());
            if (path.isEmpty()) { dialog->reject(); return; }
            if (name) name->setText(path);
            QMetaObject::invokeMethod(dialog, "accept", Qt::DirectConnection);
            return;
        }
    });
    timer->start(5);
}

void TestCurvePage::savingWithTheFileWindow_data()
{
    QTest::addColumn<QString>("entry");
    QTest::addColumn<QString>("ending");
    QTest::newRow("picture") << "Graph as a picture…" << ".png";
    QTest::newRow("spreadsheet") << "Table for a spreadsheet…" << ".csv";
    QTest::newRow("VStar") << "File for VStar…" << ".txt";
}

void TestCurvePage::savingWithTheFileWindow()
{
    QFETCH(QString, entry);
    QFETCH(QString, ending);
    load(write());
    js("shell.setAdvanced(true); shell.go('lightcurves')");
    QTRY_VERIFY(item("curveSave"));
    QTRY_COMPARE(item("curveGraph")->property("star").toString(), QStringLiteral("algol|0"));
    const int points = m_app->lightCurves.pointCount("algol|0", {});
    QVERIFY(points > 100);
    QTemporaryDir folder;
    QVERIFY(folder.isValid());

    const auto labelled = [&](const QString &text) {
        QQuickItem *found = nullptr;
        QList<QQuickItem *> items { m_app->window()->contentItem() };
        while (!items.isEmpty()) {
            QQuickItem *one = items.takeLast();
            if (!one->isVisible()) continue;
            if (one->inherits("QQuickMenuItem") && one->property("text").toString() == text) found = one;
            items << one->childItems();
        }
        return found;
    };
    const auto choose = [&](const QString &answer) {
        QQuickItem *button = item("curveSave");
        QVERIFY(button);
        QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, button->mapToScene({ 12, button->height() / 2 }).toPoint());
        QTRY_VERIFY(labelled(entry));
        QTest::qWait(150);
        QQuickItem *line = labelled(entry);
        answerDialog(answer);
        QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, line->mapToScene({ 40, line->height() / 2 }).toPoint());
        QTRY_VERIFY(!m_suggested.isEmpty());
        QTRY_VERIFY(!labelled(entry));
    };
    const auto isGood = [&](const QString &path) {
        if (ending == ".png") return QImage(path).size() == QSize(1920, 1080);
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        const QString text = QString::fromUtf8(file.readAll());
        if (ending == ".csv") return text.startsWith("Star,Start UTC,") && text.count('\n') == points + 1;
        return text.startsWith("# Algol\n") && text.count('\n') > 100;
    };
    const auto files = [&] { return QDir(folder.path()).entryList(QDir::Files, QDir::Name); };
    const auto saved = [&](const QString &path) {
        QTRY_VERIFY(item("curveNote"));
        QCOMPARE(item("curveNote")->property("text").toString(), "Saved: " + QDir::toNativeSeparators(path));
        QVERIFY2(isGood(path), qPrintable(path));
    };

    choose({});
    QVERIFY(QFileInfo(m_suggested).fileName().startsWith("Algol 2026-11-"));
    QVERIFY(m_suggested.endsWith(ending));
    QVERIFY(!item("curveNote"));

    choose(folder.filePath("first" + ending));
    saved(folder.filePath("first" + ending));
    QCOMPARE(files(), QStringList { "first" + ending });

    choose(folder.filePath("plain"));
    QCOMPARE(QFileInfo(m_suggested).absolutePath(), QFileInfo(folder.path()).absoluteFilePath());
    saved(folder.filePath("plain" + ending));
    choose(folder.filePath("plain"));
    saved(folder.filePath("plain 2" + ending));
    QCOMPARE(files().size(), 3);

    choose({});
    QTRY_VERIFY(!item("curveNote"));
    QCOMPARE(files().size(), 3);
    QVERIFY(isGood(folder.filePath("first" + ending)));
}

void TestCurvePage::pictures()
{
    load(write());
    js("shell.setAdvanced(false); shell.go('lightcurves')");
    QTRY_VERIFY(item("curveGraph"));
    save("1-dip");
    auto *graph = qobject_cast<LightCurveView *>(item("curveGraph"));
    QTest::mouseMove(m_app->window(), graph->mapToScene(graph->placeOf(0, 880)).toPoint());
    save("2-pointing");
    QTest::mouseMove(m_app->window(), { 5, 5 });
    item("curveStars")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    save("3-three-nights");
    item("curveNight")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    save("4-one-night");
    item("curveStars")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    save("5-quiet");
    js("shell.setAdvanced(true)");
    item("curveStars")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Up);
    QTest::keyClick(m_app->window(), Qt::Key_Up);
    QTRY_VERIFY(item("curveAdjust"));
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, item("curveAdjust")->mapToScene({ 12, 12 }).toPoint());
    QTRY_VERIFY(item("curveBars"));
    QTest::qWait(150);
    QTest::mouseClick(m_app->window(), Qt::LeftButton, {}, item("curveBars")->mapToScene({ 12, 12 }).toPoint());
    save("8-adjust");
    QTest::keyClick(m_app->window(), Qt::Key_Escape);
    QTest::qWait(200);
    item("curveView")->forceActiveFocus();
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    save("9-table");
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    save("10-movement");
    if (const QString folder = qEnvironmentVariable("MERIDIAN_SHOTS"); !folder.isEmpty()) {
        item("curveView")->forceActiveFocus();
        QTest::keyClick(m_app->window(), Qt::Key_Up);
        QTest::keyClick(m_app->window(), Qt::Key_Up);
        QTest::qWait(150);
        QVERIFY(graph->picture({ 1920, 1080 }, QColor("#1a2127"), Qt::white).save(folder + "/11-saved.png"));
    }
    m_app->window()->resize(800, 600);
    save("6-small-window");
    m_app->window()->resize(1200, 800);
    js("shell.setAdvanced(true)");
    load({});
    save("7-empty");
}

QTEST_MAIN(TestCurvePage)
#include "tst_curvepage.moc"
