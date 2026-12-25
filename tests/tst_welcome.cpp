#include "appsettings.h"
#include "language.h"
#include "metadatamodel.h"
#include "objectpictures.h"
#include "updateservice.h"
#include "webstore.h"
#include "worldclock.h"

#include <QDir>
#include <QPalette>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickView>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

class TestWelcome : public QObject
{
    Q_OBJECT

public:
    static void initMain() { QQuickStyle::setStyle(QStringLiteral("Fusion")); }

private slots:
    void initTestCase();
    void init();
    void choicesWorkFromTheKeyboard_data();
    void choicesWorkFromTheKeyboard();
    void choicesWorkWithTheMouse();
    void welcomeCanBeSkipped_data();
    void welcomeCanBeSkipped();
    void answerIsKeptWhenTheWindowClosesTheWelcome_data();
    void answerIsKeptWhenTheWindowClosesTheWelcome();
    void agreeingNeedsADeliberateStep();
    void fullPrivacyTextIsOneStepAway();
    void changedPrivacyAsksAgain();
    void privacyReviewOnlyCloses();
    void privacyAsksAboutUpdates();
    void preferencesKeepUpdates();
    void everythingFits_data();
    void everythingFits();
    void preferencesKeepAdvancedInStep();
    void preferencesSaveLanguageAndClock();
    void preferencesKeepWebData();
    void tipsShowOneSectionAtATime();
    void tipsFollowThePage();
    void tipsCanBeTurnedOffAndOn();
    void tipsChangeWithAdvanced();
    void tipsFit_data();
    void tipsFit();
    void jpegListComesAndGoes();
    void updateWindowSaysWhatHappened();

private:
    QTemporaryDir m_dir;
    std::unique_ptr<AppSettings> m_settings;
    std::unique_ptr<Language>    m_language;
    std::unique_ptr<WorldClock>  m_clock;
    std::unique_ptr<WebStore>    m_web;
    std::unique_ptr<ObjectPictures> m_pictures;
    std::unique_ptr<UpdateService> m_updates;
    std::unique_ptr<QQuickView>  m_view;

    QQuickItem *show(const QString &name, const QSize &size = QSize(800, 600));
    QQuickItem *button(const QString &text) const;
    void press(Qt::Key key) { QTest::keyClick(m_view.get(), key); }
    void picture(const QString &name);
};

void TestWelcome::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_welcome");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
}

void TestWelcome::init()
{
    QTest::failOnWarning(QRegularExpression(".*\\.qml.*"));
    m_view.reset();
    m_updates.reset();
    m_pictures.reset();
    m_web.reset();
    m_clock.reset();
    m_language.reset();
    m_settings.reset();
    QSettings().clear();
    m_settings = std::make_unique<AppSettings>();
    m_settings->setWelcomePending(true);
    m_language = std::make_unique<Language>(m_settings.get(), QStringLiteral(":/test-i18n"));
    m_clock = std::make_unique<WorldClock>();
    m_web = std::make_unique<WebStore>();
    m_web->clear();
    m_pictures = std::make_unique<ObjectPictures>(nullptr);
    m_updates = std::make_unique<UpdateService>();
}

QQuickItem *TestWelcome::show(const QString &name, const QSize &size)
{
    m_view = std::make_unique<QQuickView>();
    m_view->rootContext()->setContextProperty("appSettings", m_settings.get());
    m_view->rootContext()->setContextProperty("language", m_language.get());
    m_view->rootContext()->setContextProperty("worldClock", m_clock.get());
    m_view->rootContext()->setContextProperty("webStore", m_web.get());
    m_view->rootContext()->setContextProperty("objectPictures", m_pictures.get());
    m_view->rootContext()->setContextProperty("updateService", m_updates.get());
    connect(m_language.get(), &Language::changed, m_view->engine(), &QQmlEngine::retranslate);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(size);
    m_view->loadFromModule("Meridian", name);
    m_view->show();
    if (!QTest::qWaitForWindowExposed(m_view.get())) return nullptr;
    m_view->requestActivate();
    if (!QTest::qWaitForWindowActive(m_view.get())) return nullptr;
    return m_view->rootObject();
}

QQuickItem *TestWelcome::button(const QString &text) const
{
    QList<QQuickItem *> items { m_view->rootObject() };
    while (!items.isEmpty()) {
        QQuickItem *item = items.takeFirst();
        if (item->isVisible() && item->inherits("QQuickAbstractButton") && item->property("text").toString() == text)
            return item;
        items.append(item->childItems());
    }
    return nullptr;
}

void TestWelcome::picture(const QString &name)
{
    const QString folder = qEnvironmentVariable("MERIDIAN_PICTURES");
    if (folder.isEmpty()) return;
    QTest::qWait(200);
    QVERIFY(m_view->grabWindow().save(QDir(folder).filePath(name + ".png")));
}

void TestWelcome::choicesWorkFromTheKeyboard_data()
{
    QTest::addColumn<QList<Qt::Key>>("keys");
    QTest::addColumn<QString>("choice");
    QTest::newRow("first") << QList<Qt::Key> { Qt::Key_Return } << "telescope";
    QTest::newRow("tab") << QList<Qt::Key> { Qt::Key_Tab, Qt::Key_Space } << "photos";
    QTest::newRow("down") << QList<Qt::Key> { Qt::Key_Down, Qt::Key_Enter } << "nothing";
    QTest::newRow("across and down") << QList<Qt::Key> { Qt::Key_Right, Qt::Key_Down, Qt::Key_Return } << "experienced";
}

void TestWelcome::choicesWorkFromTheKeyboard()
{
    QFETCH(QList<Qt::Key>, keys);
    QFETCH(QString, choice);
    QQuickItem *view = show("WelcomeView");
    QVERIFY(view);
    QSignalSpy finished(view, SIGNAL(finished(QString)));
    QSignalSpy skipped(view, SIGNAL(skipped()));
    for (int i = 0; i < keys.size(); ++i) {
        if (i == keys.size() - 1 && keys.size() > 1) {
            QVERIFY(m_view->activeFocusItem()->property("visualFocus").toBool());
            picture("welcome-keyboard-" + choice);
        }
        press(keys.at(i));
    }
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().toString(), choice);
    QCOMPARE(skipped.count(), 0);
    QVERIFY(!m_settings->welcomePending());
    QCOMPARE(m_settings->advanced(), choice == "experienced");
}

void TestWelcome::choicesWorkWithTheMouse()
{
    QQuickItem *view = show("WelcomeView");
    QVERIFY(view);
    QSignalSpy finished(view, SIGNAL(finished(QString)));
    QQuickItem *card = button("I already do astrophotography");
    QVERIFY(card);
    QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, card->mapToScene(card->boundingRect().center()).toPoint());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().toString(), QString("experienced"));
    QVERIFY(m_settings->advanced());
}

void TestWelcome::welcomeCanBeSkipped_data()
{
    QTest::addColumn<QList<Qt::Key>>("keys");
    QTest::newRow("escape") << QList<Qt::Key> { Qt::Key_Escape };
    QTest::newRow("button") << QList<Qt::Key> { Qt::Key_Backtab, Qt::Key_Return };
    QTest::newRow("arrows") << QList<Qt::Key> { Qt::Key_Down, Qt::Key_Down, Qt::Key_Return };
}

void TestWelcome::welcomeCanBeSkipped()
{
    QFETCH(QList<Qt::Key>, keys);
    QQuickItem *view = show("WelcomeView");
    QVERIFY(view);
    m_settings->setAdvanced(true);
    QSignalSpy finished(view, SIGNAL(finished(QString)));
    QSignalSpy skipped(view, SIGNAL(skipped()));
    for (const Qt::Key key : keys)
        press(key);
    QCOMPARE(skipped.count(), 1);
    QCOMPARE(finished.count(), 0);
    QVERIFY(!m_settings->welcomePending());
    QVERIFY(m_settings->advanced());
}

void TestWelcome::answerIsKeptWhenTheWindowClosesTheWelcome_data()
{
    QTest::addColumn<int>("key");
    QTest::newRow("answered") << int(Qt::Key_Return);
    QTest::newRow("skipped") << int(Qt::Key_Escape);
}

void TestWelcome::answerIsKeptWhenTheWindowClosesTheWelcome()
{
    QFETCH(int, key);
    m_view = std::make_unique<QQuickView>();
    m_view->rootContext()->setContextProperty("appSettings", m_settings.get());
    QQmlComponent component(m_view->engine());
    component.setData("import QtQuick\nimport Meridian\n"
                      "FocusScope { width: 800; height: 600; focus: true; property alias open: host.active\n"
                      "Loader { id: host; anchors.fill: parent; focus: true; sourceComponent: page }\n"
                      "Component { id: page; WelcomeView { onFinished: host.active = false; onSkipped: host.active = false } } }",
                      QUrl());
    auto *root = qobject_cast<QQuickItem *>(component.create());
    QVERIFY2(root, qPrintable(component.errorString()));
    m_view->setContent(QUrl(), &component, root);
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
    press(static_cast<Qt::Key>(key));
    QVERIFY(!root->property("open").toBool());
    QVERIFY(!m_settings->welcomePending());
}

void TestWelcome::agreeingNeedsADeliberateStep()
{
    QQuickItem *view = show("PrivacyView");
    QVERIFY(view);
    QSignalSpy accepted(view, SIGNAL(accepted()));
    QSignalSpy declined(view, SIGNAL(declined()));
    press(Qt::Key_Escape);
    press(Qt::Key_Return);
    press(Qt::Key_Escape);
    QCOMPARE(accepted.count() + declined.count(), 0);
    press(Qt::Key_Tab);
    press(Qt::Key_Return);
    QCOMPARE(declined.count(), 1);
    press(Qt::Key_Tab);
    picture("privacy-keyboard");
    press(Qt::Key_Return);
    QCOMPARE(accepted.count(), 1);
    QCOMPARE(declined.count(), 1);
}

void TestWelcome::fullPrivacyTextIsOneStepAway()
{
    QQuickItem *view = show("PrivacyView");
    QVERIFY(view);
    press(Qt::Key_Return);
    QVERIFY(view->property("showEverything").toBool());
    const QString text = view->property("fullText").toString();
    for (const char *part : { "ipinfo.io", "Open-Meteo", "Minor Planet Center", "Wikipedia", "GitHub", ".mrj", "Trash" })
        QVERIFY2(text.contains(QLatin1String(part)), part);

    QQuickItem *page = m_view->activeFocusItem();
    QVERIFY(page && page->property("contentY").isValid());
    QCOMPARE(page->property("contentY").toDouble(), 0.0);
    QTRY_VERIFY(page->property("contentHeight").toDouble() > page->height() + 200.0);
    press(Qt::Key_PageDown);
    QVERIFY(page->property("contentY").toDouble() > 100.0);
    press(Qt::Key_End);
    QCOMPARE(page->property("contentY").toDouble(),
             page->property("contentHeight").toDouble() - page->height());
    press(Qt::Key_Escape);
    QVERIFY(!view->property("showEverything").toBool());
}

void TestWelcome::changedPrivacyAsksAgain()
{
    QQuickItem *view = show("PrivacyView");
    QVERIFY(view);
    view->setProperty("changed", true);
    QSignalSpy accepted(view, SIGNAL(accepted()));
    QVERIFY(button("Agree & Continue"));
    QVERIFY(button("I Do Not Agree"));
    QVERIFY(!button("Done"));
    picture("privacy-changed");
    press(Qt::Key_Escape);
    QCOMPARE(accepted.count(), 0);
    press(Qt::Key_Tab);
    press(Qt::Key_Tab);
    press(Qt::Key_Return);
    QCOMPARE(accepted.count(), 1);
}

void TestWelcome::privacyReviewOnlyCloses()
{
    QQuickItem *view = show("PrivacyView");
    QVERIFY(view);
    view->setProperty("review", true);
    QSignalSpy closed(view, SIGNAL(closed()));
    QVERIFY(!button("Agree & Continue"));
    QVERIFY(!button("I Do Not Agree"));
    QVERIFY(button("Done"));
    picture("privacy-review");
    press(Qt::Key_Escape);
    QCOMPARE(closed.count(), 1);
    press(Qt::Key_Tab);
    press(Qt::Key_Return);
    QCOMPARE(closed.count(), 2);
}

void TestWelcome::privacyAsksAboutUpdates()
{
    QQuickItem *view = show("PrivacyView", QSize(1200, 800));
    QVERIFY(view);
    QCOMPARE(view->property("updates").toString(), QString("all"));
    for (const auto &[name, value] : { std::pair { "Only big updates", "big" }, std::pair { "Don't check", "off" }, std::pair { "All updates", "all" } }) {
        QQuickItem *choice = button(name);
        QVERIFY(choice);
        QTest::mouseClick(m_view.get(), Qt::LeftButton, {}, choice->mapToScene(choice->boundingRect().center()).toPoint());
        QCOMPARE(view->property("updates").toString(), QString(value));
        QVERIFY(choice->property("checked").toBool());
        int chosen = 0;
        for (const char *other : { "Only big updates", "Don't check", "All updates" }) chosen += button(other)->property("checked").toBool();
        QCOMPARE(chosen, 1);
    }
    button("Don't check")->forceActiveFocus(Qt::TabFocusReason);
    press(Qt::Key_Space);
    QCOMPARE(view->property("updates").toString(), QString("off"));
    view->setProperty("review", true);
    QVERIFY(!button("Don't check"));
}

void TestWelcome::preferencesKeepUpdates()
{
    m_updates->setMode("big");
    QQuickItem *page = show("SettingsPage", QSize(900, 700));
    QVERIFY(page);
    auto *picker = page->findChild<QQuickItem *>("updatesPicker");
    QVERIFY(picker);
    page->setVisible(false);
    page->setVisible(true);
    QCOMPARE(picker->property("displayText").toString(), QString("Only big updates"));
    picker->forceActiveFocus();
    press(Qt::Key_Down);
    QCOMPARE(m_updates->mode(), QString("big"));
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QCOMPARE(m_updates->mode(), QString("off"));
    QVERIFY(QMetaObject::invokeMethod(page, "loadDefaultsIntoDraft"));
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QCOMPARE(m_updates->mode(), QString("off"));
    QSignalSpy wanted(page, SIGNAL(updatesWanted()));
    QVERIFY(QMetaObject::invokeMethod(page->findChild<QQuickItem *>("checkUpdates"), "click"));
    QCOMPARE(wanted.count(), 1);
}

void TestWelcome::everythingFits_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<bool>("everything");
    for (const QSize &size : { QSize(800, 600), QSize(1200, 800), QSize(1920, 1080) }) {
        const QByteArray tag = QByteArray::number(size.width()) + 'x' + QByteArray::number(size.height());
        QTest::newRow(("welcome-" + tag).constData()) << "WelcomeView" << size << false;
        QTest::newRow(("privacy-" + tag).constData()) << "PrivacyView" << size << false;
        QTest::newRow(("privacy-full-" + tag).constData()) << "PrivacyView" << size << true;
    }
}

void TestWelcome::everythingFits()
{
    QFETCH(QString, name);
    QFETCH(QSize, size);
    QFETCH(bool, everything);
    QQuickItem *view = show(name, size);
    QVERIFY(view);
    if (everything)
        press(Qt::Key_Return);
    QTest::qWait(50);
    picture(QTest::currentDataTag());

    QList<QQuickItem *> items { view };
    while (!items.isEmpty()) {
        QQuickItem *item = items.takeFirst();
        if (!item->isVisible()) continue;
        items.append(item->childItems());
        if (!item->inherits("QQuickText") || item->property("text").toString().isEmpty()) continue;
        const QRectF box = item->mapRectToScene(item->boundingRect());
        const QString text = item->property("text").toString().left(40);
        QVERIFY2(item->property("font").value<QFont>().pixelSize() >= 14, qPrintable(text));
        QVERIFY2(!item->property("truncated").toBool(), qPrintable(text));
        QVERIFY2(box.left() >= 0 && box.right() <= size.width(), qPrintable(text));
        if (!everything)
            QVERIFY2(box.top() >= 0 && box.bottom() <= size.height(), qPrintable(text));
    }
}

void TestWelcome::preferencesKeepAdvancedInStep()
{
    QQuickItem *page = show("SettingsPage", QSize(900, 700));
    QVERIFY(page);
    picture("settings");
    m_settings->setAdvanced(true);
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QVERIFY(m_settings->advanced());
    m_settings->setAdvanced(false);
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QVERIFY(!m_settings->advanced());
}

void TestWelcome::preferencesSaveLanguageAndClock()
{
    QQuickItem *page = show("SettingsPage", QSize(900, 700));
    QVERIFY(page);
    auto *languages = page->findChild<QQuickItem *>("languagePicker");
    auto *clocks = page->findChild<QQuickItem *>("clockPicker");
    QVERIFY(languages && clocks);
    const auto shown = [](QQuickItem *picker) { return picker->property("displayText").toString(); };
    const auto pick = [this, languages, clocks] {
        languages->forceActiveFocus();
        press(Qt::Key_Down);
        press(Qt::Key_Down);
        clocks->forceActiveFocus();
        press(Qt::Key_Down);
    };

    QCOMPARE(languages->property("count").toInt(), 4);
    QCOMPARE(shown(languages), QString("Same as this computer"));
    QCOMPARE(shown(clocks), QString("Automatic"));

    pick();
    QCOMPARE(shown(languages), QString::fromUtf8("Español"));
    QCOMPARE(shown(clocks), QString("This computer's clock"));
    QCOMPARE(m_language->current(), QString());
    QCOMPARE(m_clock->choice(), QString());

    page->setVisible(false);
    page->setVisible(true);
    QCOMPARE(shown(languages), QString("Same as this computer"));
    QCOMPARE(shown(clocks), QString("Automatic"));

    pick();
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QCOMPARE(m_language->current(), QString("es"));
    QCOMPARE(m_clock->choice(), QString("computer"));
    QTest::qWait(50);
    QCOMPARE(shown(languages), QString::fromUtf8("Español"));
    QCOMPARE(shown(clocks), QString("This computer's clock"));

    m_clock->setChoice("Asia/Tokyo");
    page->setVisible(false);
    page->setVisible(true);
    QCOMPARE(shown(clocks), QString("Asia/Tokyo"));

    QVERIFY(QMetaObject::invokeMethod(page, "loadDefaultsIntoDraft"));
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QCOMPARE(m_language->current(), QString());
    QCOMPARE(m_clock->choice(), QString());
    QTest::qWait(50);
    QCOMPARE(shown(languages), QString("Same as this computer"));
    QCOMPARE(shown(clocks), QString("Automatic"));
}

void TestWelcome::preferencesKeepWebData()
{
    WebStore::keep("one", QByteArray(2500000, 'x'));
    QQuickItem *page = show("SettingsPage", QSize(900, 700));
    QVERIFY(page);
    auto *keep = page->findChild<QQuickItem *>("keepWeb");
    auto *clear = page->findChild<QQuickItem *>("clearWeb");
    auto *size = page->findChild<QQuickItem *>("webSize");
    auto *choice = page->findChild<QQuickItem *>("picturesPicker");
    QVERIFY(keep && clear && size && choice);
    page->setVisible(false);
    page->setVisible(true);
    QCOMPARE(size->property("text").toString(), QString("Uses 3 MB on this computer"));
    QVERIFY(QMetaObject::invokeMethod(clear, "clicked"));
    QCOMPARE(m_web->bytes(), 0.0);
    QVERIFY(!clear->isEnabled());
    QCOMPARE(size->property("text").toString(), QString("Nothing is kept right now"));

    WebStore::keep("one", "first");
    QVERIFY(keep->property("checked").toBool());
    keep->forceActiveFocus();
    press(Qt::Key_Space);
    choice->forceActiveFocus();
    press(Qt::Key_Down);
    QCOMPARE(choice->property("displayText").toString(), QString("Always Wikipedia"));
    QVERIFY(m_web->enabled());
    QCOMPARE(m_pictures->choice(), QString("mine"));
    page->setVisible(false);
    page->setVisible(true);
    QVERIFY(keep->property("checked").toBool());
    QCOMPARE(choice->property("displayText").toString(), QString("My own stacks first, then Wikipedia"));

    keep->forceActiveFocus();
    press(Qt::Key_Space);
    choice->forceActiveFocus();
    press(Qt::Key_Down);
    press(Qt::Key_Down);
    m_view->resize(900, 1900);
    picture("settings-web");
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QVERIFY(!m_web->enabled());
    QVERIFY(!WebStore::findAny("one"));
    QCOMPARE(m_pictures->choice(), QString("none"));

    QVERIFY(QMetaObject::invokeMethod(page, "loadDefaultsIntoDraft"));
    QVERIFY(QMetaObject::invokeMethod(page, "commitDraft"));
    QVERIFY(m_web->enabled());
    QCOMPARE(m_pictures->choice(), QString("mine"));
}

void TestWelcome::tipsShowOneSectionAtATime()
{
    QQuickItem *tips = show("SectionTips");
    QVERIFY(tips);
    QVERIFY(!tips->property("shown").toBool());
    QCOMPARE(tips->implicitHeight(), 0.0);

    for (const QString &section : { QString("photos"), QString("tonight"), QString("ready"), QString("create"), QString("tools") }) {
        tips->setProperty("section", section);
        QVERIFY(tips->property("shown").toBool());
        QVERIFY(tips->implicitHeight() > 0);
        QCOMPARE(tips->property("at").toInt(), 0);
        const int steps = tips->property("steps").toList().size();
        QVERIFY(steps >= 2 && steps <= 4);
        for (int i = 0; i < steps; ++i) {
            QVERIFY2(tips->property("shown").toBool(), qPrintable(section));
            QCOMPARE(tips->property("at").toInt(), i);
            QQuickItem *next = tips->findChild<QQuickItem *>("tipsNext");
            QVERIFY(next);
            QCOMPARE(next->property("text").toString(), i == steps - 1 ? QString("Got it") : QString("Next"));
            QVERIFY(QMetaObject::invokeMethod(next, "clicked"));
        }
        QVERIFY(!tips->property("shown").toBool());
        QVERIFY(AppSettings().tipsSeen().contains(section));
    }
    QCOMPARE(m_settings->tipsSeen().size(), 5);
    tips->setProperty("section", "settings");
    QVERIFY(!tips->property("shown").toBool());
}

void TestWelcome::tipsFollowThePage()
{
    QQuickItem *tips = show("SectionTips");
    QVERIFY(tips);
    QSignalSpy wanted(tips, SIGNAL(pageWanted(QString)));
    tips->setProperty("section", "photos");
    tips->setProperty("page", "objects");
    QTRY_COMPARE(tips->property("at").toInt(), 0);
    QQuickItem *showMe = tips->findChild<QQuickItem *>("tipsShow");
    QVERIFY(showMe && !showMe->isVisible());
    QCOMPARE(tips->property("pointsAt").toString(), QString());

    QVERIFY(QMetaObject::invokeMethod(tips, "next"));
    QVERIFY(showMe->isVisible());
    QCOMPARE(tips->property("pointsAt").toString(), QString("nights"));
    QVERIFY(QMetaObject::invokeMethod(showMe, "clicked"));
    QCOMPARE(wanted.count(), 1);
    QCOMPARE(wanted.first().first().toString(), QString("nights"));
    tips->setProperty("page", "nights");
    QVERIFY(!showMe->isVisible());
    QCOMPARE(tips->property("pointsAt").toString(), QString());

    tips->setProperty("page", "viewer");
    QTRY_COMPARE(tips->property("at").toInt(), 2);

    tips->setProperty("section", "tonight");
    tips->setProperty("page", "plan");
    QTRY_COMPARE(tips->property("at").toInt(), 2);
    tips->setProperty("section", "photos");
    tips->setProperty("page", "paths");
    QTest::qWait(20);
    QCOMPARE(tips->property("at").toInt(), 2);
    QVERIFY(m_settings->tipsSeen().isEmpty());
}

void TestWelcome::tipsCanBeTurnedOffAndOn()
{
    QQuickItem *tips = show("SectionTips");
    QVERIFY(tips);
    tips->setProperty("section", "create");
    QVERIFY(QMetaObject::invokeMethod(tips, "next"));
    QVERIFY(QMetaObject::invokeMethod(tips->findChild<QQuickItem *>("tipsOff"), "clicked"));
    for (const QString &section : { QString("ready"), QString("photos"), QString("create"), QString("tonight"), QString("tools") }) {
        tips->setProperty("section", section);
        QVERIFY(!tips->property("shown").toBool());
    }
    QCOMPARE(AppSettings().tipsSeen().size(), 5);

    m_settings->setTipsSeen({});
    QVERIFY(AppSettings().tipsSeen().isEmpty());
    tips->setProperty("section", "create");
    QVERIFY(tips->property("shown").toBool());
    QCOMPARE(tips->property("at").toInt(), 0);

    m_settings->setTipsSeen({ "ready" });
    QCOMPARE(AppSettings().tipsSeen(), QStringList({ "ready" }));
    QQuickItem *page = show("SettingsPage", QSize(900, 700));
    QVERIFY(page);
    QQuickItem *again = page->findChild<QQuickItem *>("tipsAgain");
    QVERIFY(again && again->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(again, "clicked"));
    QVERIFY(m_settings->tipsSeen().isEmpty());
    QVERIFY(!again->isEnabled());
}

void TestWelcome::tipsChangeWithAdvanced()
{
    QQuickItem *tips = show("SectionTips");
    QVERIFY(tips);
    tips->setProperty("section", "tools");
    tips->setProperty("page", "reports");
    QVERIFY(QMetaObject::invokeMethod(tips, "next"));
    QCOMPARE(tips->property("pointsAt").toString(), QString("advanced"));
    m_settings->setAdvanced(true);
    QCOMPARE(tips->property("pointsAt").toString(), QString("filetools"));
    tips->setProperty("section", "create");
    for (int i = 0; i < 3; ++i) QVERIFY(QMetaObject::invokeMethod(tips, "next"));
    QCOMPARE(tips->property("at").toInt(), 3);
    m_settings->setAdvanced(false);
    QCOMPARE(tips->property("at").toInt(), 1);
}

void TestWelcome::tipsFit_data()
{
    QTest::addColumn<int>("width");
    QTest::addColumn<QString>("section");
    for (const int width : { 516, 616, 992, 1700 })
        for (const char *section : { "ready", "photos", "create", "tonight", "tools" })
            QTest::newRow(qPrintable(QString("%1 %2").arg(section).arg(width))) << width << section;
}

void TestWelcome::tipsFit()
{
    QFETCH(int, width);
    QFETCH(QString, section);
    m_settings->setAdvanced(true);
    QQuickItem *tips = show("SectionTips", QSize(width, 220));
    QVERIFY(tips);
    tips->setProperty("section", section);
    const int steps = tips->property("steps").toList().size();
    for (int i = 0; i < steps; ++i) {
        QTest::qWait(20);
        QVERIFY2(tips->implicitHeight() <= 170, qPrintable(QString::number(tips->implicitHeight())));
        QList<QQuickItem *> items { tips };
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible()) continue;
            items.append(item->childItems());
            if (!item->inherits("QQuickText") || item->property("text").toString().isEmpty()) continue;
            const QRectF box = item->mapRectToScene(item->boundingRect());
            QVERIFY2(box.left() >= 0 && box.right() <= width + 1, qPrintable(item->property("text").toString()));
            QVERIFY2(!item->property("truncated").toBool(), qPrintable(item->property("text").toString()));
        }
        if (i < steps - 1) QVERIFY(QMetaObject::invokeMethod(tips, "next"));
    }
}

void TestWelcome::jpegListComesAndGoes()
{
    MetadataTableModel photos;
    QVariantList rows, jpegs;
    for (int i = 0; i < 400; ++i) {
        rows << QVariantMap { { "File", QString("a%1.fit").arg(i) }, { "Path", QString("/x/a%1.fit").arg(i) } };
        jpegs << QVariantMap { { "File", QString("b%1.jpg").arg(i) }, { "Path", QString("/x/b%1.jpg").arg(i) } };
    }
    photos.setData(rows, { "File" });
    const QPalette colours;
    const QVariantMap window { { "sysPal", QVariantMap { { "base", colours.base().color() }, { "windowText", colours.windowText().color() },
                                                         { "highlight", colours.highlight().color() }, { "highlightedText", colours.highlightedText().color() },
                                                         { "alternateBase", colours.alternateBase().color() }, { "placeholderText", colours.placeholderText().color() } } } };
    const auto lists = [](QQuickItem *root) {
        QList<QQuickItem *> found, items { root };
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (item->inherits("QQuickListView")) found << item;
            items.append(item->childItems());
        }
        return found;
    };
    m_view = std::make_unique<QQuickView>();
    m_view->rootContext()->setContextProperty("metadataModel", &photos);
    m_view->rootContext()->setContextProperty("window", window);
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(900, 600);
    m_view->loadFromModule("Meridian", "FileDetailsView");
    m_view->show();
    QVERIFY(QTest::qWaitForWindowExposed(m_view.get()));
    QQuickItem *page = m_view->rootObject();
    QVERIFY(page);
    QTest::qWait(50);
    QHash<QQuickItem *, bool> photoLists;
    for (QQuickItem *list : lists(page)) photoLists[list] = list->property("model").value<QObject *>() == &photos;
    for (int round = 0; round < 12; ++round) {
        page->setVisible(round % 3 == 0);
        for (QQuickItem *list : lists(page))
            if (list->property("model").value<QObject *>() == &photos) list->setProperty("contentY", 3000 + 100 * round);
        QVERIFY(QMetaObject::invokeMethod(page, "setJpgRows", Q_ARG(QVariant, QVariant(jpegs.mid(0, 1 + round * 7)))));
        QCOMPARE(page->property("displayCount").toInt(), 1 + round * 7);
        for (QQuickItem *list : lists(page)) QCOMPARE(list->property("model").value<QObject *>() == &photos, photoLists.value(list));
        QTest::qWait(round % 2 * 20);
        QVERIFY(QMetaObject::invokeMethod(page, "showFits"));
        QCOMPARE(page->property("displayCount").toInt(), 400);
        QTest::qWait(round % 3 * 20);
    }
    m_view.reset();
}

void TestWelcome::updateWindowSaysWhatHappened()
{
    QQmlPropertyMap state;
    for (const char *name : { "version", "current", "error", "state" }) state.insert(name, "1.1.2");
    state.insert("busy", false);
    state.insert("installs", true);
    state.insert("bytes", 5e6);
    state.insert("received", 1e6);
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("updateService", &state);
    QQmlComponent component(&engine);
    component.loadFromModule("Meridian", "UpdateDialog");
    const std::unique_ptr<QObject> dialog(component.create());
    QVERIFY2(dialog, qPrintable(component.errorString()));
    QSet<QString> titles;
    for (const char *name : { "looking", "available", "downloading", "testing", "waiting", "ready", "replaced", "failed", "none" }) {
        state.insert("state", name);
        titles << dialog->property("title").toString();
    }
    QCOMPARE(titles.size(), 9);
    state.insert("state", "replaced");
    QVERIFY(!dialog->property("title").toString().contains("did not work"));
}

QTEST_MAIN(TestWelcome)
#include "tst_welcome.moc"
