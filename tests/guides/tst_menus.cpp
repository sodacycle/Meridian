#include "guidesapp.h"

#include <QAccessible>
#include <QApplication>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

class TestMenus : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup() { m_app.reset(); }
    void headingsOpenAndClose();
    void itemsWorkOnce();
    void itemsInsideItems();
    void switchedOffItemsStayOff();
    void keysStillWork();
    void labelsReachScreenReaders();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<GuidesApp> m_app;

    QVariant js(const QString &code) const;
    QAccessibleInterface *find(const QString &name) const;
    bool press(const QString &name) const;
    bool open(const QString &heading, const QString &item) const;
};

void TestMenus::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("HOME", m_dir.path().toUtf8());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setOrganizationDomain("tests.invalid");
    QCoreApplication::setApplicationName("tst_menus");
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
    QAccessible::setActive(true);
}

void TestMenus::init()
{
    for (const QStorageInfo &volume : QStorageInfo::mountedVolumes())
        if (SeestarService::isTelescope(volume.name(), QString::fromUtf8(volume.device())))
            QSKIP("A real telescope is connected to this computer, and these tests must not touch it");
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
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
    m_app.reset(new GuidesApp);
    QVERIFY(m_app->window());
    m_app->appSettings.setWelcomePending(false);
    js("window.page = ''; window.entered = true");
    QTRY_VERIFY(js("shell !== null").toBool());
    m_app->appSettings.setLanguage("en");
    QTRY_VERIFY(find("File"));
}

QVariant TestMenus::js(const QString &code) const
{
    QObject *root = m_app->engine.rootObjects().first();
    QQmlExpression expression(qmlContext(root), root, code);
    const QVariant value = expression.evaluate();
    if (expression.hasError()) qWarning() << expression.error();
    return value;
}

QAccessibleInterface *TestMenus::find(const QString &name) const
{
    QList<QAccessibleInterface *> left { QAccessible::queryAccessibleInterface(m_app->window()) };
    while (!left.isEmpty()) {
        QAccessibleInterface *one = left.takeFirst();
        if (!one || one->state().invisible) continue;
        if (one->role() == QAccessible::MenuItem && one->text(QAccessible::Name) == name) return one;
        const bool menus = one->role() == QAccessible::MenuBar || one->role() == QAccessible::PopupMenu || one->role() == QAccessible::Window;
        for (int i = 0; menus && i < one->childCount(); ++i) left.append(one->child(i));
    }
    return nullptr;
}

bool TestMenus::press(const QString &name) const
{
    QAccessibleInterface *one = find(name);
    if (!one || !one->actionInterface() || !one->actionInterface()->actionNames().contains(QAccessibleActionInterface::pressAction())) return false;
    one->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    return true;
}

bool TestMenus::open(const QString &heading, const QString &item) const
{
    return press(heading) && QTest::qWaitFor([&] { return find(item) != nullptr; });
}

void TestMenus::headingsOpenAndClose()
{
    for (const auto &[heading, item] : { std::pair("File", "Exit"), std::pair("Go", "Sky Map"), std::pair("View", "Photo Calendar"), std::pair("Help", "Meridian Help") }) {
        QVERIFY2(!find(item), item);
        QVERIFY2(open(heading, item), heading);
        QVERIFY2(press(heading), heading);
        QTRY_VERIFY2(!find(item), item);
    }
}

void TestMenus::itemsWorkOnce()
{
    QVERIFY(open("Help", "About Meridian…"));
    QVERIFY(press("About Meridian…"));
    QTRY_VERIFY(js("shell.aboutDialog.opened").toBool());
    QTRY_VERIFY(!find("About Meridian…"));
    js("shell.aboutDialog.close()");
    QTRY_VERIFY(!js("shell.aboutDialog.visible").toBool());

    QVERIFY(!m_app->appSettings.advanced());
    for (const bool wanted : { true, false }) {
        QSignalSpy changes(&m_app->appSettings, &AppSettings::advancedChanged);
        QVERIFY(open("View", "Show Advanced Tools"));
        QVERIFY(press("Show Advanced Tools"));
        QTRY_VERIFY(!find("Show Advanced Tools"));
        QCOMPARE(m_app->appSettings.advanced(), wanted);
        QCOMPARE(changes.size(), 1);
    }
}

void TestMenus::itemsInsideItems()
{
    QVERIFY(open("View", "Photo Calendar"));
    QVERIFY(open("Photo Calendar", "Week"));
    QVERIFY(press("Week"));
    QTRY_COMPARE(js("shell.calendar.density").toString(), "Normal");
    QTRY_VERIFY(!find("Photo Calendar"));
}

void TestMenus::switchedOffItemsStayOff()
{
    const QString name = QStringLiteral("Look for New Photos");
    QVERIFY(open("File", name));
    QVERIFY(find(name)->state().disabled);
    press(name);
    QTest::qWait(300);
    QVERIFY(find(name));
}

void TestMenus::keysStillWork()
{
    QVERIFY(QTest::qWaitForWindowActive(m_app->window()));
    QTest::keyClick(m_app->window(), Qt::Key_H, Qt::AltModifier);
    QTRY_VERIFY(find("Meridian Help"));
    QTest::keyClick(m_app->window(), Qt::Key_Down);
    QTRY_VERIFY(find("Meridian Help")->state().focused);
    QTest::keyClick(m_app->window(), Qt::Key_Return);
    QTRY_COMPARE(js("shell.page").toString(), "help");
    QTRY_VERIFY(!find("Meridian Help"));
}

void TestMenus::labelsReachScreenReaders()
{
    m_app->appSettings.setAdvanced(true);
    QStringList silent;
    QSet<QString> kinds;
    for (const char *page : { "ready", "photos", "create", "tonight", "tools", "settings", "help", "files", "plan", "nights", "stack", "check", "lightcurves", "sky", "blink", "horizon" }) {
        js(QStringLiteral("shell.go('%1')").arg(page));
        QTest::qWait(150);
        const QList<QQuickItem *> items = m_app->window()->findChildren<QQuickItem *>();
        for (QQuickItem *item : items) {
            const QString label = item->property("text").toString();
            if (!item->isVisible() || !item->inherits("QQuickAbstractButton") || label.isEmpty()) continue;
            for (const char *kind : { "QQuickButton", "QQuickCheckBox", "QQuickRadioButton" }) if (item->inherits(kind)) kinds.insert(kind);
            QAccessibleInterface *one = QAccessible::queryAccessibleInterface(item);
            if (!one || one->text(QAccessible::Name).isEmpty()) silent << QStringLiteral("%1: %2").arg(page, label);
        }
    }
    silent.removeDuplicates();
    QVERIFY2(silent.isEmpty(), qPrintable(silent.join('\n')));
    QCOMPARE(kinds.size(), 3);
}

QTEST_MAIN(TestMenus)
#include "tst_menus.moc"
