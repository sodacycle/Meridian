#include "appsettings.h"
#include "lightcurveview.h"
#include "madeupstars.h"
#include "movingobjectsmodel.h"
#include "objectorder.h"
#include "photogallerymodel.h"
#include "syntheticfits.h"
#include "tips.h"
#include "tonightpicksmodel.h"

#include <QPointer>
#include <QAbstractNetworkCache>
#include <QBuffer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>
#include <QtTest>

#include <functional>
#include <memory>

namespace {

std::unique_ptr<QTemporaryDir> home;

const bool prepared = [] {
    home = std::make_unique<QTemporaryDir>();
    const auto at = [](const char *name) { QDir(home->path()).mkpath(name); return home->filePath(name).toUtf8(); };
    qputenv("HOME", home->path().toUtf8());
    qputenv("CFFIXED_USER_HOME", home->path().toUtf8());
    qputenv("XDG_CONFIG_HOME", at("config"));
    qputenv("XDG_DATA_HOME", at("data"));
    qputenv("XDG_CACHE_HOME", at("cache"));
    qputenv("APPDATA", at("config"));
    qputenv("LOCALAPPDATA", at("data"));
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, "127.0.0.1", 9));
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName("Meridian");
    QCoreApplication::setOrganizationName("Meridian");
    QCoreApplication::setOrganizationDomain("meridian.app");
    const QString saved = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!saved.startsWith(home->path()) && !saved.contains("/qttest/")) return false;
    for (const char *name : { "session.db", "session.db-wal", "session.db-shm" }) QFile::remove(QDir(saved).filePath(name));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home->filePath("config"));
    QSettings settings;
    if (!settings.fileName().startsWith(home->path())) return false;
    settings.setValue("firstRun/consentAccepted", true);
    settings.setValue("firstRun/consentVersion", 3);
    settings.setValue("location/pinned", true);
    settings.setValue("location/latitude", 35.2);
    settings.setValue("location/longitude", -111.65);
    settings.setValue("app/lastScreen", "reports");
    settings.setValue("app/language", "en");
    settings.setValue("app/astroFolder", home->filePath("photos"));
    settings.setValue("updates/mode", "off");
    settings.sync();
    return settings.status() == QSettings::NoError;
}();

struct Excused {
    const char *file;
    const char *piece;
    const char *why;
};

const Excused notShownHere[] = {
    { "ProgressIndicator.qml", "", "no page uses it" },
    { "PictureCredit.qml",     "", "only appears with a picture from the internet" },
    { "GlowChoice.qml",        "", "needs the light pollution service, tst_glowpanel looks at it" },
    { "GlowOverlay.qml",       "", "needs the light pollution service, tst_glowpanel looks at it" },
    { "GlowPanel.qml",         "", "needs the light pollution service, tst_glowpanel looks at it" },
    { "GlowShare.qml",         "", "needs the light pollution service, tst_glowpanel looks at it" },
};

const char *const ownBubble = "curveGraph";

const Excused noTipNeeded[] = {
    { "components/AppMenu.qml",   "AppMenuItem",        "takes the tip of the action it shows" },
    { "PlanCalendar.qml",         "AppMenu",            "opens at the pointer and has no button of its own" },
    { "LightCurvesPage.qml",      "AppMenu",            "opens from the Save button, which has the tip" },
    { "PrivacyView.qml",          "MouseArea",          "covers the page behind it, does nothing" },
    { "style/",                   "",                   "the look of a control, not a control" },
};

const Excused sameWhenOff[] = {
    { "style/", "", "the look of a control, not a control" },
};

const char *const plainWords[] = { "–", "·", "/", "%", "⚠", "✓", "▲", "▼", "—" };

class Weather : public QAbstractNetworkCache
{
public:
    explicit Weather(QObject *parent) : QAbstractNetworkCache(parent) {}

    QNetworkCacheMetaData metaData(const QUrl &url) override
    {
        QNetworkCacheMetaData found;
        if (!url.host().contains("open-meteo")) return found;
        found.setUrl(url);
        found.setExpirationDate(QDateTime::currentDateTimeUtc().addDays(1));
        found.setLastModified(QDateTime::currentDateTimeUtc().addDays(-1));
        found.setSaveToDisk(true);
        QNetworkCacheMetaData::AttributesMap facts;
        facts.insert(QNetworkRequest::HttpStatusCodeAttribute, 200);
        facts.insert(QNetworkRequest::HttpReasonPhraseAttribute, "OK");
        found.setAttributes(facts);
        found.setRawHeaders({ { "Content-Type", "application/json" } });
        return found;
    }

    QIODevice *data(const QUrl &url) override
    {
        const QUrlQuery asked(url);
        QDate from = QDate::fromString(asked.queryItemValue("start_date"), Qt::ISODate);
        QDate until = QDate::fromString(asked.queryItemValue("end_date"), Qt::ISODate);
        if (!from.isValid()) from = QDate::currentDate().addDays(-1);
        if (!until.isValid()) until = from.addDays(15);
        static const int kinds[] = { 0, 2, 3, 45, 61, 71, 95 };
        QJsonArray days, codes, up, down, hours, cloud, damp, warm, wind, side, sky;
        for (QDate day = from; day <= until; day = day.addDays(1)) {
            const int n = int(day.toJulianDay());
            const QString name = day.toString(Qt::ISODate);
            days << name;
            codes << kinds[n % 7];
            up << name + "T07:00";
            down << name + "T18:00";
            for (int h = 0; h < 24; ++h) {
                hours << name + QStringLiteral("T%1:00").arg(h, 2, 10, QChar('0'));
                cloud << (n * 37) % 101;
                damp << 40 + n % 50;
                warm << n % 25 - 5;
                wind << 5 + n % 20;
                side << (n * 45) % 360;
                sky << kinds[n % 7];
            }
        }
        const QJsonObject answer {
            { "daily", QJsonObject { { "time", days }, { "weather_code", codes }, { "sunrise", up }, { "sunset", down } } },
            { "hourly", QJsonObject { { "time", hours }, { "cloud_cover", cloud }, { "relative_humidity_2m", damp },
                                      { "temperature_2m", warm }, { "wind_speed_10m", wind }, { "wind_direction_10m", side },
                                      { "weather_code", sky } } } };
        auto *buffer = new QBuffer;
        buffer->setData(QJsonDocument(answer).toJson());
        buffer->open(QIODevice::ReadOnly);
        return buffer;
    }

    void updateMetaData(const QNetworkCacheMetaData &) override {}
    bool remove(const QUrl &) override { return false; }
    qint64 cacheSize() const override { return 0; }
    QIODevice *prepare(const QNetworkCacheMetaData &) override { return nullptr; }
    void insert(QIODevice *) override {}
    void clear() override {}
};

QString plain(QString text)
{
    text.remove('&');
    text.remove(QRegularExpression("[\\s.…:‹›←→]+$"));
    text.remove(QRegularExpression("^[\\s‹›←→]+"));
    return text.simplified().toLower();
}

QString typeOf(const QObject *item)
{
    return QString::fromLatin1(item->metaObject()->className()).section("_QML", 0, 0);
}

QString placeOf(QQuickItem *item)
{
    const QQmlContext *context = qmlContext(item);
    QString text;
    for (QQuickItem *up = item; up && text.isEmpty(); up = up->parentItem())
        for (const char *name : { "text", "title", "label", "objectName" })
            if (text.isEmpty()) text = up->property(name).toString();
    return QStringLiteral("%1 in %2, '%3'").arg(typeOf(item), context ? context->baseUrl().fileName() : QString(), text.left(60).simplified());
}

void each(QQuickItem *item, const std::function<void(QQuickItem *)> &visit)
{
    if (!item || !item->isVisible() || item->opacity() <= 0) return;
    visit(item);
    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children) each(child, visit);
}

bool isControl(const QQuickItem *item)
{
    for (const char *kind : { "QQuickAbstractButton", "QQuickComboBox", "QQuickSlider", "QQuickSpinBox", "QQuickTextField", "QQuickTextArea" })
        if (item->inherits(kind)) return true;
    return false;
}

QQuickItem *controlAround(QQuickItem *item)
{
    for (item = item->parentItem(); item; item = item->parentItem())
        if (isControl(item)) return item;
    return nullptr;
}

bool hasHandler(const QQuickItem *item)
{
    const QList<QObject *> children = item->children();
    for (const QObject *child : children)
        if (child->inherits("QQuickTapHandler") || child->inherits("QQuickDragHandler")) return true;
    return false;
}

struct Piece {
    QString file, type, body, own;
    int line = 0;
};

QList<Piece> piecesOf(const QString &file, const QString &text)
{
    QList<Piece> found;
    QList<int> open;
    QString clean = text;
    bool quoted = false;
    QChar mark;
    for (int i = 0; i < clean.size(); ++i) {
        const QChar c = clean[i];
        if (quoted) {
            if (c == '\\') { clean[i] = ' '; if (i + 1 < clean.size()) clean[++i] = ' '; continue; }
            if (c == mark || c == '\n') quoted = false;
            else if (c == '{' || c == '}') clean[i] = ' ';
        } else if (c == '"' || c == '\'') {
            quoted = true;
            mark = c;
        }
    }
    static const QRegularExpression head("([A-Z][A-Za-z.]*)\\s*$");
    for (int i = 0; i < clean.size(); ++i) {
        if (clean[i] == '{') {
            open << i;
        } else if (clean[i] == '}' && !open.isEmpty()) {
            const int start = open.takeLast();
            const auto match = head.match(clean.mid(std::max(0, start - 60), std::min(60, start)));
            if (!match.hasMatch()) continue;
            Piece piece { file, match.captured(1), clean.mid(start + 1, i - start - 1), {}, int(clean.left(start).count('\n')) + 1 };
            int depth = 0;
            for (const QChar c : piece.body) {
                if (c == '{') ++depth;
                if (depth == 0) piece.own += c;
                if (c == '}') --depth;
            }
            found << piece;
        }
    }
    return found;
}

template<size_t N>
bool excused(const Excused (&list)[N], const Piece &piece)
{
    return std::any_of(std::begin(list), std::end(list), [&](const Excused &one) {
        return piece.file.contains(one.file) && (*one.piece == 0 || piece.type == one.piece || piece.body.contains(one.piece));
    });
}

}

class TestTips : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void everyControlInTheSourceHasATip();
    void greyedOutControlsSayWhy();
    void everyScreenIsCovered();
    void tipWaitsThenStays();
    void tipKeepsOutOfTheWay();
    void tipShowsForTheKeyboard();
    void greyedOutControlShowsItsTip();
    void shortenedTextIsShownInFull();
    void menusShowTipsBesideThem();
    void secondWindowShowsTips();
    void lightCurveToolsShowTips();
    void tipsCanBeTurnedOff();
    void guidesAndTipsAreSeparate();
    void tipsStayOffTheGuide();
    void everyTipFitsInEveryLanguage();
    void reasonsAreAlsoOnThePage();
    void cleanupTestCase();

private:
    QVariant js(const QString &code);
    void settle(int ms = 60) { QTest::qWait(ms); }
    void look(const QString &where);
    QQuickItem *named(const QString &name, QQuickWindow *window = nullptr) const;
    QQuickItem *labelled(const QString &text) const;
    QQuickItem *bubble() const;
    QQuickItem *curvesPage() const;
    void hover(QQuickItem *item, QPointF at = QPointF(-1, -1));
    void away();
    void visit(const QString &page);
    void closeDialogs();
    void eachStep(const QString &page, const std::function<void(const QString &)> &visit);

    QQuickWindow *m_window = nullptr;
    QStringList m_wrong;
    QMap<QString, QString> m_tips;
    QSet<QString> m_seen, m_named;
    QHash<QString, QPair<QString, QString>> m_list;
    std::unique_ptr<QObject> m_ruler;
    int m_controls = 0;
};

QVariant TestTips::js(const QString &code)
{
    QQmlExpression ask(qmlContext(m_window), m_window, code);
    const QVariant answer = ask.evaluate();
    if (ask.hasError()) QTest::qFail(qPrintable(code + ": " + ask.error().toString()), __FILE__, __LINE__);
    return answer;
}

QQuickItem *TestTips::named(const QString &name, QQuickWindow *window) const
{
    QQuickItem *found = nullptr;
    each((window ? window : m_window)->contentItem(), [&](QQuickItem *item) { if (item->objectName() == name) found = item; });
    return found;
}

QQuickItem *TestTips::labelled(const QString &text) const
{
    QQuickItem *found = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) {
        if (!found && isControl(item) && plain(item->property("text").toString()) == plain(text)) found = item;
    });
    return found;
}

QQuickItem *TestTips::curvesPage() const
{
    QQuickItem *found = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) { if (typeOf(item) == "LightCurvesPage") found = item; });
    return found;
}

QQuickItem *TestTips::bubble() const
{
    QQuickItem *found = nullptr;
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (QWindow *one : windows)
        if (auto *window = qobject_cast<QQuickWindow *>(one)) {
            const QList<QQuickItem *> items = window->contentItem()->childItems();
            for (QQuickItem *item : items) if (item->objectName() == "tipBubble" && item->isVisible()) found = item;
        }
    return found;
}

void TestTips::hover(QQuickItem *item, QPointF at)
{
    if (!item) { QTest::qFail("nothing to rest on", __FILE__, __LINE__); return; }
    if (at.x() < 0) at = QPointF(item->width() / 2, item->height() / 2);
    const QPoint spot = item->mapToScene(at).toPoint();
    QTest::mouseMove(item->window(), spot + QPoint(1, 0));
    QTest::mouseMove(item->window(), spot);
}

void TestTips::away()
{
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(m_window, &leave);
}

void TestTips::closeDialogs()
{
    const QList<QObject *> all = m_window->findChildren<QObject *>();
    for (QObject *popup : all)
        if (popup->inherits("QQuickPopup") && popup->property("visible").toBool()) QMetaObject::invokeMethod(popup, "close");
    settle(20);
}

void TestTips::visit(const QString &page)
{
    closeDialogs();
    js("window.page = ''; window.entered = true");
    js("shell.go('" + page + "')");
    settle(120);
}

void TestTips::eachStep(const QString &page, const std::function<void(const QString &)> &visitStep)
{
    js("appSettings.tipsSeen = []");
    visit(page);
    settle(350);
    if (!js("shell.tips.shown").toBool()) return;
    if (js("shell.tips.opening").toBool()) {
        visitStep("opening");
        js("shell.tips.begin()");
        settle(60);
    }
    const int count = js("shell.tips.usable.length").toInt();
    for (int n = 0; n < count; ++n) {
        const QString key = js(QStringLiteral("shell.tips.usable[%1] ? shell.tips.usable[%1].key : ''").arg(n)).toString();
        if (key.isEmpty()) break;
        js("shell.tips.move('" + key + "'); shell.tips.look()");
        settle(330);
        visitStep(key);
    }
    js("if (shell.tips.shown) shell.tips.pause()");
}

void TestTips::look(const QString &where)
{
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (QWindow *one : windows) {
        auto *window = qobject_cast<QQuickWindow *>(one);
        if (!window || !window->isVisible()) continue;
        each(window->contentItem(), [&](QQuickItem *item) {
            m_seen.insert(typeOf(item) + ".qml");
            if (!item->property("tip").toString().isEmpty()) m_named.insert(item->objectName());
            if (const QQmlContext *context = qmlContext(item)) m_seen.insert(context->baseUrl().fileName());
            const auto wrong = [&](const QString &what) {
                const QString line = placeOf(item) + ": " + what;
                if (!m_wrong.contains(line)) m_wrong << line;
            };
            const bool control = isControl(item);
            const bool area = item->inherits("QQuickMouseArea") && item->isEnabled();
            QQuickItem *outer = control || area ? controlAround(item) : nullptr;
            if (control && !outer) {
                ++m_controls;
                const Tips::Found found = Tips::of(item);
                const QString own = item->property("tip").toString();
                if (own.isEmpty()) { wrong("no tip"); return; }
                const QString label = item->property("text").toString();
                const QString name = QQmlProperty::read(item, "Accessible.name", qmlContext(item)).toString();
                if (plain(own) == plain(label) || plain(own) == plain(name)) wrong("the tip only repeats the label");
                if (own.contains("undefined") || own.contains(QRegularExpression("%[0-9]")) || own.contains("NaN")) wrong("bad text: " + own);
                if (!QQmlProperty::read(item, "Accessible.description", qmlContext(item)).toString().contains(own))
                    wrong("a screen reader does not get the tip");
                m_tips.insert(found.text, placeOf(item));
                m_list.insert(where.section(' ', 0, 0) + "|" + typeOf(item) + "|" + (label.isEmpty() ? name : label).simplified().left(60) + (item->isEnabled() ? "|" : "|off"), { where, own });
            } else if ((area || hasHandler(item)) && !outer && item->width() > 0 && item->height() > 0) {
                const Tips::Found found = Tips::of(item);
                if (found.item) m_tips.insert(found.text, placeOf(item));
                else if (item->parentItem()->objectName() != ownBubble) wrong("can be pressed, but has no tip");
            } else if (item->inherits("QQuickText")) {
                const QString text = item->property("text").toString();
                static const QRegularExpression word("\\p{L}{3,}");
                static const QRegularExpression object("^(M|NGC|IC) ?\\d+$");
                if (text.trimmed().isEmpty() || text.contains(word) || text.contains(object)) return;
                if (std::any_of(std::begin(plainWords), std::end(plainWords), [&](const char *one) { return text.trimmed() == QString::fromUtf8(one); })) return;
                const Tips::Found found = Tips::of(item);
                if (found.item) m_tips.insert(found.text, placeOf(item));
                else wrong("a number or a sign without a tip: " + text.left(40));
            } else if (item->inherits("QQuickCanvas") || typeOf(item) == "MoonGlyph" || typeOf(item) == "SkyGlyph") {
                if (item->width() > 0 && item->height() > 0 && !Tips::of(item).item) wrong("a drawing without a tip");
            }
        });
    }
}

void TestTips::initTestCase()
{
    for (int n = 0; n < 200 && !m_window; ++n) {
        const QWindowList windows = QGuiApplication::topLevelWindows();
        for (QWindow *one : windows)
            if (one->inherits("QQuickApplicationWindow")) m_window = qobject_cast<QQuickWindow *>(one);
        settle(50);
    }
    QVERIFY(m_window);
    QVERIFY2(prepared, qPrintable("the test could not keep apart from " + QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)));
    QVERIFY2(QSettings().fileName().startsWith(home->path()), qPrintable(QSettings().fileName()));
    QTRY_VERIFY2(js("shell !== null").toBool(), "the settings of this test were not read");
    m_window->showNormal();
    m_window->resize(1280, 900);
    QTest::qWait(300);
    QTest::failOnWarning(QRegularExpression(".*\\.qml:.*"));

    QObject *weather = qvariant_cast<QObject *>(js("weatherService"));
    QVERIFY(weather);
    auto *network = weather->findChild<QNetworkAccessManager *>();
    QVERIFY(network);
    network->setCache(new Weather(network));

    m_window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_window));

    QStringList photos;
    for (int n = 0; n < 24; ++n) {
        SyntheticFits::Frame frame;
        const bool wide = n >= 14;
        frame.object = wide ? "M 31" : "M 51";
        frame.noiseSeed = quint32(n + 1);
        if (wide) frame.bayerPattern = "GRBG";
        frame.starWidth = n == 3 ? 4.5 : n == 5 ? 2.0 : 1.6;
        frame.brightness = n == 4 ? 2500 : 9000;
        frame.ra = QString::number(wide ? 10.68 + (n % 2) * 1.5 : 202.47);
        frame.dec = QString::number(wide ? 41.27 : 47.19);
        frame.siteLat = "35.2";
        frame.siteLong = "-111.65";
        frame.dateObs = QDateTime(QDate::currentDate().addDays(-3 - n % 3), QTime(4, n), QTimeZone::utc()).toString("yyyy-MM-dd'T'HH:mm:ss");
        const QString path = home->filePath(QStringLiteral("photos/%1/Light_%1_10.0s_IRCUT_%2.fit").arg(frame.object).arg(n, 3, 10, QChar('0')));
        QVERIFY(SyntheticFits::write(path, frame));
        photos << path;
    }
    for (const char *kind : { "Dark", "Flat", "Bias" })
        for (int n = 0; n < 3; ++n) {
            SyntheticFits::Frame frame;
            frame.object = "Calibration";
            frame.imageType = kind;
            frame.starCount = 0;
            frame.noiseSeed = quint32(100 + n);
            QVERIFY(SyntheticFits::write(home->filePath(QStringLiteral("photos/%1s/%1_%2.fit").arg(kind).arg(n)), frame));
        }
    js("scanner.addDirectory('" + home->filePath("photos") + "'); scanner.scanDirectories()");
    QTRY_VERIFY_WITH_TIMEOUT(!js("scanner.running").toBool() && js("metadataModel.totalCount").toInt() >= 24, 60000);
    js("weatherService.setLocation(35.2, -111.65)");
    settle(400);
}

void TestTips::everyControlInTheSourceHasATip()
{
    static const QSet<QString> kinds { "AppButton", "Button", "ToolButton", "CheckBox", "RadioButton", "Switch", "ComboBox", "Slider", "SpinBox",
                                       "TextField", "AppTextField", "Choice", "ChoiceCard", "MenuButton", "Action", "AppMenuItem", "AppMenu",
                                       "ProgressBar", "AdvancedSwitch", "SirilButton" };
    static const QSet<QString> built { "AdvancedSwitch", "SirilButton" };
    static const QRegularExpression tip("(^|[^A-Za-z.])tip\\s*:");
    QStringList missing;
    int seen = 0;
    QDirIterator files(MERIDIAN_QML_DIR, { "*.qml" }, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString name = QDir(MERIDIAN_QML_DIR).relativeFilePath(file.fileName());
        const QString text = QString::fromUtf8(file.readAll());
        if (text.contains("ToolTip.") && !name.startsWith("style/")) missing << name + ": still uses ToolTip";
        const QList<Piece> pieces = piecesOf(name, text);
        for (const Piece &piece : pieces) {
            if (!kinds.contains(piece.type) || excused(noTipNeeded, piece)) continue;
            ++seen;
            if (!built.contains(piece.type) && !piece.own.contains(tip))
                missing << QStringLiteral("%1:%2 %3").arg(name).arg(piece.line).arg(piece.type);
        }
    }
    QVERIFY2(seen > 200, qPrintable(QString::number(seen)));
    QVERIFY2(missing.isEmpty(), qPrintable("\n" + missing.join('\n')));
}

void TestTips::greyedOutControlsSayWhy()
{
    static const QSet<QString> kinds { "AppButton", "Button", "CheckBox", "RadioButton", "ComboBox", "Slider", "SpinBox", "TextField",
                                       "AppTextField", "Choice", "ChoiceCard", "MenuButton", "Action" };
    static const QRegularExpression enabled("(^|[^A-Za-z.])enabled\\s*:");
    static const QRegularExpression tip("(^|[^A-Za-z.])tip\\s*:([\\s\\S]*)");
    QStringList missing;
    QDirIterator files(MERIDIAN_QML_DIR, { "*.qml" }, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString name = QDir(MERIDIAN_QML_DIR).relativeFilePath(file.fileName());
        const QList<Piece> pieces = piecesOf(name, QString::fromUtf8(file.readAll()));
        for (const Piece &piece : pieces) {
            if (!kinds.contains(piece.type) || excused(sameWhenOff, piece) || !piece.own.contains(enabled)) continue;
            const QString said = tip.match(piece.own).captured(2).section(QRegularExpression("[\\n;]\\s*[A-Za-z.]+\\s*:(?!\\s*qsTr)"), 0, 0);
            if (!said.contains('?')) missing << QStringLiteral("%1:%2 %3").arg(name).arg(piece.line).arg(piece.type);
        }
    }
    QVERIFY2(missing.isEmpty(), qPrintable("\n" + missing.join('\n')));
}

void TestTips::everyScreenIsCovered()
{
    const QStringList simple { "ready", "folders", "objects", "nights", "lightcurves", "viewer", "picture", "blink", "best", "moving", "all", "plan", "reports", "settings", "help" };
    const QStringList extra { "files", "totals", "calibration", "paths", "check", "stack", "view", "sky", "filetools", "activity" };
    const QString today = QDate::currentDate().toString(Qt::ISODate);

    js("shell.setAdvanced(true)");
    visit("lightcurves");
    QCOMPARE(js("shell.page").toString(), QStringLiteral("lightcurves"));
    QVERIFY(named("curvesCopy"));
    look("lightcurves");
    eachStep("lightcurves", [&](const QString &) { look("guide"); });
    QCOMPARE(MadeUpStars::writeTwoStars(home->filePath("photos/Photometry")).size(), 2);
    js("scanner.scanDirectories()");
    QTRY_COMPARE_WITH_TIMEOUT(js("lightCurves.stars.length").toInt(), 2, 60000);
    QTRY_VERIFY_WITH_TIMEOUT(!js("scanner.running").toBool(), 60000);
    visit("lightcurves");
    QQuickItem *second = named("curveStar-1");
    QVERIFY(second);
    QTest::mouseClick(m_window, Qt::LeftButton, {}, second->mapToScene(QPointF(40, 90)).toPoint());
    QTRY_VERIFY(named("curveNight"));
    look("lightcurves");
    for (const int view : { 1, 2, 0 }) {
        curvesPage()->setProperty("view", view);
        settle(150);
        QCOMPARE(named("curveTable") != nullptr, view == 1);
        look("lightcurves");
        QMetaObject::invokeMethod(named("curveSave"), "clicked");
        QTRY_VERIFY(m_window->findChild<QObject *>("curveSaveMenu")->property("opened").toBool());
        look("menu");
        closeDialogs();
    }
    curvesPage()->setProperty("note", "Saved: here");
    QMetaObject::invokeMethod(named("curveAdjust"), "clicked");
    QTRY_VERIFY(m_window->findChild<QObject *>("curveOptions")->property("opened").toBool());
    for (const char *name : { "curveMinutes", "curveBars", "curveHide", "curveSignal", "curveError", "curveNote" }) QVERIFY2(named(name), name);
    look("lightcurves");
    closeDialogs();

    for (const char *page : { "privacy", "declined", "welcome" }) {
        js(QStringLiteral("window.page = '%1'").arg(page));
        settle(80);
        look(page);
    }
    for (const bool advanced : { false, true }) {
        js(QStringLiteral("window.page = ''; shell.setAdvanced(%1)").arg(advanced ? "true" : "false"));
        for (const char *target : { "", "M 51" }) {
            js(QStringLiteral("shell.currentTarget = '%1'").arg(target));
            for (const QString &page : advanced ? simple + extra : simple) {
                visit(page);
                QCOMPARE(js("shell.page").toString(), page);
                look(page);
            }
        }
        visit("ready");
        for (const char *from : { "telescope", "computer" }) {
            js(QStringLiteral("shell.readyPage.from = '%1'").arg(from));
            settle(120);
            look("ready");
        }

        visit("plan");
        js(QStringLiteral("schedulerService.toggleObject('%1', 'M 31'); schedulerService.toggleObject('%1', 'M 45'); schedulerService.toggleObject('%1', 'M 42')").arg(today));
        const QVariantMap night = [&] {
            const QVariant answer = js(QStringLiteral("schedulerService.nightOf('%1')").arg(today));
            return answer.canConvert<QJSValue>() ? answer.value<QJSValue>().toVariant().toMap() : answer.toMap();
        }();
        const double from = night.value("fromMs").toDouble();
        QVERIFY(from > 0);
        js(QStringLiteral("schedulerService.addTime('%1', 'M 31', %2, %3)").arg(today).arg(from, 0, 'f', 0).arg(from + 3600000, 0, 'f', 0));
        QTRY_VERIFY_WITH_TIMEOUT(js("plannerService.objects.find('NGC224').name").toString() == "NGC224", 20000);
        js("shell.plan.choose(plannerService.objects.find('NGC224'))");
        for (const char *size : { "Compact", "Normal", "Detailed" }) {
            js(QStringLiteral("shell.plan.calendarDensity = '%1'").arg(size));
            settle(200);
            look("plan");
        }
        for (const char *page : { "best", "all", "sky" })
            if (advanced || QString(page) != "sky") {
                visit(page);
                settle(300);
                QVERIFY(js("shell.plan.selectedObj !== null").toBool());
                look(page);
            }

        for (const char *size : { "Compact", "Normal", "Detailed" }) {
            js(QStringLiteral("shell.calendar.density = '%1'").arg(size));
            visit("nights");
            settle(150);
            look("nights");
        }

        js("shell.currentTarget = 'M 51'");
        visit("viewer");
        js("shell.viewerManager.primaryViewer().finish = true; shell.viewerManager.primaryViewer().trim = true");
        settle(200);
        look("viewer");
        js("shell.viewerManager.primaryViewer().finish = false; shell.viewerManager.toggleReject(shell.viewerManager.primaryViewer().filePath)");
        settle(100);
        look("viewer");
        js("shell.viewerManager.toggleReject(shell.viewerManager.primaryViewer().filePath)");
    }

    js("shell.currentTarget = 'M 31'");
    visit("stack");
    settle(300);
    look("stack");
    closeDialogs();
    const auto stacking = [&] {
        QQuickItem *found = nullptr;
        each(m_window->contentItem(), [&](QQuickItem *item) { if (typeOf(item) == "StackingView") found = item; });
        return found;
    }();
    QVERIFY(stacking);
    for (const char *name : { "calibrationEnabled", "mosaicMode", "cometMode" }) stacking->setProperty(name, true);
    for (const auto &[name, value] : QList<QPair<const char *, QVariant>> { { "calibMode", "manual" }, { "drizzle", 2 }, { "outputMode", "colorfull" } })
        stacking->setProperty(name, value);
    settle(100);
    look("stack");
    stacking->setProperty("cometMode", false);
    stacking->setProperty("calibMode", "auto");
    settle(100);
    look("stack");

    js("shell.currentTarget = 'M 51'");
    visit("check");
    const auto culling = [&] {
        QQuickItem *found = nullptr;
        each(m_window->contentItem(), [&](QQuickItem *item) { if (typeOf(item) == "CullingView") found = item; });
        return found;
    }();
    QVERIFY(culling);
    js("cullingService.analyzeControl(metadataModel.pathsForTarget('M 51')[0])");
    QTRY_VERIFY_WITH_TIMEOUT(!js("cullingService.analyzing").toBool(), 20000);
    QVERIFY2(js("cullingService.controlValid").toBool(), qPrintable(js("cullingService.controlWarning").toString()));
    settle(60);
    look("check");
    for (const char *how : { "custom", "balanced" }) {
        js(QStringLiteral("appSettings.cullSensitivity = '%1'").arg(how));
        culling->setProperty("step", 2);
        settle(80);
        look("check");
    }
    js("cullingService.analyzeBatch(metadataModel.pathsForTarget('M 51'), 'balanced', ['starcount', 'brightness', 'fwhm', 'eccentricity', 'noise'], ({}))");
    QTRY_VERIFY_WITH_TIMEOUT(!js("cullingService.batchAnalyzing").toBool() && js("cullingService.batchResults.length").toInt() > 0, 60000);
    culling->setProperty("step", 3);
    settle(80);
    look("check");
    QVERIFY(js("cullingService.rejectCount").toInt() > 0);
    js("cullingService.setFrameDecision(0, 'keep')");
    for (const char *mode : { "rejected", "borderline" }) {
        culling->setProperty("reviewMode", mode);
        settle(80);
        look("check");
    }
    culling->setProperty("reviewMode", "");
    culling->setProperty("step", 4);
    settle(80);
    look("check");

    for (const bool advanced : { false, true }) {
        js(QStringLiteral("shell.setAdvanced(%1)").arg(advanced ? "true" : "false"));
        for (const QString &page : advanced ? simple + extra : simple) eachStep(page, [&](const QString &) { look("guide"); });
    }
    js("appSettings.tipsSeen = ['guide-ready', 'done-ready']");
    visit("help");
    QQuickItem *help = named("helpPage");
    QVERIFY(help);
    const QVariantList topics = help->property("topics").toList();
    for (int n = 0; n < topics.size(); ++n) if (topics[n].toMap().value("guides").toBool()) help->setProperty("currentIndex", n);
    settle(150);
    QVERIFY(named("startGuide-ready"));
    look("help");
    for (int n = 0; n < topics.size(); ++n) if (topics[n].toMap().contains("guide")) help->setProperty("currentIndex", n);
    settle(150);
    QVERIFY(named("helpShowMe"));
    look("help");
    help->setProperty("currentIndex", 0);
    for (const char *name : { "guideButton", "tipsOff", "tipsBack", "tipsShow", "tipsNext", "tipsClose", "tipsLater", "tipsBegin", "part-0" })
        QVERIFY2(m_named.contains(name), name);

    visit("files");
    js("shell.filesPage.view.setJpgRows([{ Path: '/nowhere/a.jpg', File: 'a.jpg' }]); shell.jpgCount = 1");
    settle(80);
    look("files");
    js("shell.clearJpgs()");

    visit("objects");
    QList<QPointer<QObject>> all;
    for (QObject *one : m_window->findChildren<QObject *>()) if (one->inherits("QQuickMenu") || one->inherits("QQuickDialog")) all << one;
    int dialogs = 0, menus = 0;
    for (const QPointer<QObject> &popup : std::as_const(all)) {
        if (!popup) continue;
        if (popup->inherits("QQuickMenu")) {
            QQuickItem *anchor = qvariant_cast<QQuickItem *>(popup->property("parent"));
            if (!anchor) continue;
            QMetaObject::invokeMethod(popup, "open");
            settle(40);
            look("menu");
            if (popup) QMetaObject::invokeMethod(popup, "close");
            ++menus;
        } else if (popup->inherits("QQuickDialog")) {
            QMetaObject::invokeMethod(popup, "open");
            settle(80);
            look("dialog");
            if (popup) QMetaObject::invokeMethod(popup, "close");
            settle(20);
            ++dialogs;
        }
    }
    QVERIFY2(dialogs >= 8, qPrintable(QString::number(dialogs)));
    QVERIFY2(menus >= 5, qPrintable(QString::number(menus)));

    js("shell.say('A message')");
    settle(60);
    look("message");
    js("shell.notice = ''");

    QStringList never;
    QDirIterator files(MERIDIAN_QML_DIR, { "*.qml" }, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString name = QFileInfo(file).fileName();
        if (!file.fileName().contains("/style/") && file.readAll().contains("tip: ") && !m_seen.contains(name)
            && std::none_of(std::begin(notShownHere), std::end(notShownHere), [&](const Excused &one) { return name == one.file; })) never << name;
    }
    if (!never.isEmpty()) m_wrong << "never on screen: " + never.join(", ");

    qInfo("%d controls looked at, %d different tips", m_controls, int(m_tips.size()));
    if (const QString to = qEnvironmentVariable("MERIDIAN_TIPS_LIST"); !to.isEmpty()) {
        QFile file(to);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QStringList lines;
        for (auto it = m_list.cbegin(); it != m_list.cend(); ++it) lines << it.key() + "|" + QString(it->second).replace('\n', " / ");
        lines.sort();
        file.write(lines.join('\n').toUtf8());
    }
    QVERIFY2(m_wrong.isEmpty(), qPrintable("\n" + m_wrong.join('\n')));
}

void TestTips::tipWaitsThenStays()
{
    js("shell.setAdvanced(false)");
    visit("reports");
    QVERIFY(QTest::qWaitForWindowActive(m_window));
    QQuickItem *button = labelled("Advanced");
    QVERIFY(button);
    away();
    hover(button);
    QElapsedTimer clock;
    clock.start();
    settle(300);
    QVERIFY2(!bubble(), "shown too early");
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QVERIFY2(clock.elapsed() < 1100, qPrintable(QString::number(clock.elapsed())));
    QCOMPARE(bubble()->property("text").toString(), button->property("tip").toString());
    settle(2500);
    QVERIFY2(bubble(), "it has to stay while the pointer rests");

    hover(button, QPointF(button->width() / 2 + 8, button->height() / 2));
    QVERIFY2(bubble(), "it has to stay while the pointer moves over the same control");
    away();
    QVERIFY(!bubble());
}

void TestTips::tipKeepsOutOfTheWay()
{
    visit("reports");
    QQuickItem *button = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) { if (!button && typeOf(item) == "MenuButton" && item->isEnabled()) button = item; });
    QVERIFY(button);
    hover(button);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QQuickItem *shown = bubble();
    QCOMPARE(shown->acceptedMouseButtons(), Qt::NoButton);
    QVERIFY(!shown->acceptHoverEvents());
    QVERIFY(!shown->mapRectToScene(shown->boundingRect()).intersects(button->mapRectToScene(button->boundingRect())));

    QTest::mousePress(m_window, Qt::LeftButton, {}, button->mapToScene(QPointF(5, 5)).toPoint());
    QVERIFY2(!bubble(), "hidden while pressing");
    QTest::mouseMove(m_window, button->mapToScene(QPointF(9, 9)).toPoint());
    settle(700);
    QVERIFY2(!bubble(), "nothing while dragging");
    QTest::mouseRelease(m_window, Qt::LeftButton, {}, button->mapToScene(QPointF(5, 5)).toPoint());
    settle(700);
    QVERIFY2(!bubble(), "nothing on a control that was just pressed");
    away();
}

void TestTips::tipShowsForTheKeyboard()
{
    visit("reports");
    away();
    QTest::keyClick(m_window, Qt::Key_Tab);
    settle(200);
    QVERIFY2(!bubble(), qPrintable(bubble() ? bubble()->property("text").toString() : QString()));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QQuickItem *focused = m_window->activeFocusItem();
    QVERIFY(focused);
    QVERIFY(bubble()->property("text").toString().contains(Tips::of(focused).text));
    QTest::keyClick(m_window, Qt::Key_Escape);
    QVERIFY(!bubble());
    QTest::keyClick(m_window, Qt::Key_Tab);
    QVERIFY(m_window->activeFocusItem() != focused);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    away();
}

void TestTips::greyedOutControlShowsItsTip()
{
    js("shell.plan.nightOffset = 0; shell.setAdvanced(false)");
    visit("best");
    visit("all");
    QQuickItem *button = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) {
        if (!button && typeOf(item) == "MenuButton" && !item->isEnabled() && item->property("label").toString() == "The night before") button = item;
    });
    QVERIFY(button);
    hover(button);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->property("text").toString(), QStringLiteral("This is tonight. Nights that are over cannot be planned."));
    js("shell.plan.nightOffset = 1");
    QTRY_COMPARE(bubble()->property("text").toString(), QStringLiteral("Shows the night before this one."));
    js("shell.plan.nightOffset = 0");
    away();
}

void TestTips::shortenedTextIsShownInFull()
{
    QQmlComponent component(qmlEngine(m_window));
    component.setData("import QtQuick\nText { objectName: 'cut'; x: 300; y: 300; z: 1000000; width: 90; elide: Text.ElideRight; font.pixelSize: 14; text: 'A name that is much too long for this place' }", QUrl());
    std::unique_ptr<QObject> made(component.create());
    auto *text = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(text);
    text->setParentItem(m_window->contentItem());
    settle(60);
    hover(text);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->property("text").toString(), text->property("text").toString());
    away();
}

void TestTips::menusShowTipsBesideThem()
{
    visit("reports");
    QObject *menu = nullptr;
    const QList<QObject *> all = m_window->findChildren<QObject *>();
    for (QObject *one : all) if (one->inherits("QQuickMenu") && one->property("title").toString() == "&View") menu = one;
    QVERIFY(menu);
    QMetaObject::invokeMethod(menu, "open");
    settle(150);
    QQuickItem *entry = nullptr;
    QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 0));
    QVERIFY(entry && entry->isVisible());
    hover(entry);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    const auto *content = qvariant_cast<QQuickItem *>(menu->property("contentItem"));
    QVERIFY(!bubble()->mapRectToScene(bubble()->boundingRect()).intersects(content->mapRectToScene(content->boundingRect())));

    away();
    QTest::keyClick(m_window, Qt::Key_Down);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QMetaObject::invokeMethod(menu, "close");
    settle(200);
    away();
}

void TestTips::secondWindowShowsTips()
{
    visit("reports");
    js("shell.popOut()");
    settle(200);
    QQuickWindow *second = nullptr;
    const QWindowList windows = QGuiApplication::topLevelWindows();
    for (QWindow *one : windows)
        if (one != m_window && one->isVisible()) if (auto *quick = qobject_cast<QQuickWindow *>(one)) second = quick;
    QVERIFY(second);
    QQuickItem *button = nullptr;
    each(second->contentItem(), [&](QQuickItem *item) { if (!button && isControl(item)) button = item; });
    QVERIFY(button);
    hover(button);
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->window(), second);
    second->close();
    settle(100);
    hover(labelled("Advanced"));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->window(), m_window);
    away();
}

void TestTips::lightCurveToolsShowTips()
{
    js("shell.setAdvanced(true)");
    visit("lightcurves");
    const auto beside = [&](QQuickItem *item, const QString &tip) {
        away();
        hover(item);
        QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
        QCOMPARE(bubble()->property("text").toString(), tip);
        QVERIFY(!bubble()->mapRectToScene(bubble()->boundingRect()).intersects(item->mapRectToScene(item->boundingRect())));
    };
    for (const char *name : { "curveView", "curveAdjust", "curveSave" }) beside(named(name), named(name)->property("tip").toString());

    QMetaObject::invokeMethod(named("curveAdjust"), "clicked");
    QObject *panel = m_window->findChild<QObject *>("curveOptions");
    QTRY_VERIFY(panel && panel->property("opened").toBool());
    for (const char *name : { "curveMinutes", "curveBars", "curveHide", "curveSignal", "curveError" }) beside(named(name), named(name)->property("tip").toString());
    away();
    closeDialogs();

    curvesPage()->setProperty("view", 1);
    QMetaObject::invokeMethod(named("curveSave"), "clicked");
    QObject *menu = m_window->findChild<QObject *>("curveSaveMenu");
    QTRY_VERIFY(menu && menu->property("opened").toBool());
    for (int n = 0; n < 3; ++n) {
        QQuickItem *entry = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, n));
        QVERIFY(entry);
        QCOMPARE(entry->isEnabled(), n > 0);
        beside(entry, entry->property("tip").toString());
        if (n == 0) QVERIFY(entry->property("tip").toString().contains("first"));
    }
    away();
    closeDialogs();
    curvesPage()->setProperty("view", 0);
}

void TestTips::tipsCanBeTurnedOff()
{
    const auto stored = [] { AppSettings again; return again.tooltips(); };
    const auto press = [&](const QString &name) {
        QQuickItem *item = name == "tooltips" || name == "settingsSave" ? named(name) : labelled(name);
        if (!item) return false;
        if (name == "tooltips") {
            QMetaObject::invokeMethod(item, "toggle");
            QMetaObject::invokeMethod(item, "toggled");
        } else {
            QMetaObject::invokeMethod(item, "clicked");
        }
        settle(60);
        return true;
    };
    const auto silent = [&](QQuickItem *item) {
        hover(item);
        settle(900);
        const bool none = !bubble();
        away();
        return none;
    };
    const auto cut = [&] {
        QQmlComponent component(qmlEngine(m_window));
        component.setData("import QtQuick\nItem { x: 300; y: 300; z: 1000000; width: 90; height: 20; property string tip: 'What it does.'\n"
                          "Text { width: 90; elide: Text.ElideRight; font.pixelSize: 14; text: 'A name that is much too long for this place' } }", QUrl());
        std::unique_ptr<QObject> made(component.create());
        auto *item = qobject_cast<QQuickItem *>(made.get());
        item->setParentItem(m_window->contentItem());
        settle(60);
        hover(item);
        settle(900);
        const QString text = bubble() ? bubble()->property("text").toString() : QString();
        away();
        return text;
    };
    const QString name = "A name that is much too long for this place";

    js("shell.setAdvanced(false); shell.plan.nightOffset = 0");
    QVERIFY(js("appSettings.tooltips").toBool());
    QVERIFY(stored());
    QCOMPARE(cut(), name + "\nWhat it does.");

    visit("settings");
    QVERIFY(press("tooltips"));
    QVERIFY(press("settingsSave"));
    QVERIFY(!js("appSettings.tooltips").toBool());
    QVERIFY(!stored());

    visit("reports");
    QVERIFY(silent(labelled("Advanced")));
    QCOMPARE(cut(), name);
    QVERIFY(!QQmlProperty::read(labelled("Advanced"), "Accessible.description", qmlContext(labelled("Advanced"))).toString().isEmpty());

    QTest::keyClick(m_window, Qt::Key_Tab);
    settle(900);
    QVERIFY2(!bubble(), "nothing for the keyboard");
    away();

    visit("all");
    QQuickItem *grey = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) { if (!grey && typeOf(item) == "MenuButton" && !item->isEnabled()) grey = item; });
    QVERIFY(grey);
    QVERIFY(silent(grey));

    QObject *menu = nullptr;
    const QList<QObject *> all = m_window->findChildren<QObject *>();
    for (QObject *one : all) if (one->inherits("QQuickMenu") && one->property("title").toString() == "&View") menu = one;
    QVERIFY(menu);
    QMetaObject::invokeMethod(menu, "open");
    settle(150);
    QQuickItem *entry = nullptr;
    QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 0));
    QVERIFY(entry);
    QVERIFY(silent(entry));
    QTest::keyClick(m_window, Qt::Key_Down);
    settle(900);
    QVERIFY2(!bubble(), "nothing in a menu with the keyboard");
    QMetaObject::invokeMethod(menu, "close");
    settle(200);

    visit("settings");
    QVERIFY(press("Defaults"));
    QVERIFY(js("appSettings.tooltips").toBool());
    QVERIFY(stored());
    visit("reports");
    hover(labelled("Advanced"));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);

    js("appSettings.tooltips = false");
    QVERIFY2(!bubble(), "one that is on screen goes away");
    js("appSettings.tooltips = true");
    away();
}

void TestTips::reasonsAreAlsoOnThePage()
{
    m_window->resize(800, 600);
    js("shell.setAdvanced(true); shell.currentTarget = 'M 31'");
    visit("stack");
    settle(200);
    closeDialogs();
    const auto onPage = [&](const QString &words) {
        bool found = false;
        each(m_window->contentItem(), [&](QQuickItem *item) { if (item->inherits("QQuickText") && item->property("text").toString().contains(words)) found = true; });
        return found;
    };
    QQuickItem *stacking = nullptr;
    each(m_window->contentItem(), [&](QQuickItem *item) { if (typeOf(item) == "StackingView") stacking = item; });
    QVERIFY(stacking);
    QVERIFY(!onPage("Mark the comet first."));
    stacking->setProperty("cometMode", true);
    QVERIFY(onPage("Mark the comet first."));
    stacking->setProperty("cometMode", false);
    QVERIFY(!onPage("Turn on “Line the photos up on their stars” first."));
    stacking->setProperty("alignFrames", false);
    QVERIFY(onPage("Turn on “Line the photos up on their stars” first."));
    stacking->setProperty("alignFrames", true);

    const QString folder = js("appSettings.astroFolder").toString();
    js("appSettings.astroFolder = ''");
    visit("settings");
    QVERIFY(onPage("Choose a photos folder first."));
    js("appSettings.astroFolder = '" + folder + "'");
    visit("reports");
}

void TestTips::guidesAndTipsAreSeparate()
{
    js("shell.setAdvanced(false); appSettings.tipsSeen = []; appSettings.tooltips = false");
    visit("reports");
    QTRY_VERIFY(js("shell.tips.shown").toBool());
    js("shell.tips.begin()");
    settle(300);
    QVERIFY(js("shell.tips.shown").toBool());
    hover(named("tipsNext"));
    settle(900);
    QVERIFY(!bubble());
    QVERIFY(!js("appSettings.tipsSeen.indexOf('guides-off') >= 0").toBool());

    js("appSettings.tooltips = true");
    away();
    hover(named("tipsNext"));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QVERIFY(js("shell.tips.shown").toBool());
    away();
    QMetaObject::invokeMethod(named("tipsOff"), "clicked");
    settle(100);
    QVERIFY(!js("shell.tips.shown").toBool());
    QVERIFY(js("appSettings.tipsSeen.indexOf('guides-off') >= 0").toBool());
    QVERIFY(js("appSettings.tooltips").toBool());
    hover(named("guideButton"));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->property("text").toString(), QStringLiteral("Shows what to do on this page, one step at a time."));
    js("shell.tips.start()");
    settle(200);
    away();
    hover(named("guideButton"));
    QTRY_VERIFY_WITH_TIMEOUT(bubble(), 1500);
    QCOMPARE(bubble()->property("text").toString(), QStringLiteral("Puts the guide away. Press it again to go on at the same step."));
    away();
    js("shell.tips.pause(); appSettings.tipsSeen = []; shell.notice = ''");
}

void TestTips::tipsStayOffTheGuide()
{
    QQmlComponent component(qmlEngine(m_window), qmlContext(m_window)->resolvedUrl(QUrl("components/TipBubble.qml")));
    std::unique_ptr<QObject> made(component.create());
    auto *paper = qobject_cast<QQuickItem *>(made.get());
    QVERIFY2(paper, qPrintable(component.errorString()));
    js("shell.setAdvanced(true); shell.currentTarget = 'M 51'");
    const QStringList pages { "ready", "folders", "objects", "nights", "files", "totals", "calibration", "paths", "lightcurves", "viewer", "picture", "blink", "check", "stack",
                              "best", "moving", "all", "plan", "view", "sky", "reports", "filetools", "activity", "settings" };
    QStringList wrong;
    int placed = 0, outlined = 0, insideOutline = 0;
    for (const QSize size : { QSize(800, 600), QSize(1280, 800) }) {
        m_window->resize(size);
        settle(100);
        paper->setProperty("room", size.width() - 12);
        const QRectF room(QPointF(0, 0), size);
        for (const QString &page : pages)
            eachStep(page, [&](const QString &key) {
                const Tips::Clear clear = Tips::clearOf(m_window);
                if (clear.always.size() != 1) { wrong << page + " " + key + ": no guide on screen"; return; }
                each(m_window->contentItem(), [&](QQuickItem *item) {
                    if (item->property("tip").toString().isEmpty() || item->width() <= 0 || item->height() <= 0) return;
                    QRectF seen = item->mapRectToScene(item->boundingRect()).intersected(room);
                    for (QQuickItem *up = item->parentItem(); up; up = up->parentItem())
                        if (up->clip()) seen = seen.intersected(up->mapRectToScene(up->boundingRect()));
                    if (seen.width() < 2 || seen.height() < 2) return;
                    const QPointF pointer = seen.center();
                    const Tips::Found found = Tips::at(m_window, pointer);
                    if (found.item != item) return;
                    for (const QPointF *from : { &pointer, static_cast<const QPointF *>(nullptr) }) {
                        Tips::fit(paper, found.text, item, from);
                        const QRectF area(paper->position(), QSizeF(paper->width(), paper->height()));
                        const QString line = QString::number(size.width()) + " " + page + " " + key + ": " + placeOf(item);
                        ++placed;
                        if (!room.contains(area)) wrong << line + " outside the window";
                        if (area.intersects(clear.always.first())) wrong << line + " over the guide";
                        if (isControl(item) && area.intersects(seen)) wrong << line + " on top of the control";
                        if (clear.outlined.isEmpty()) continue;
                        ++outlined;
                        if (!area.intersects(clear.outlined.first())) continue;
                        if (clear.outlined.first().contains(seen)) ++insideOutline;
                        else wrong << line + " over the outlined control";
                    }
                });
            });
    }
    qInfo("%d places, %d with an outline, %d of those inside a large outlined part", placed, outlined, insideOutline);
    QVERIFY2(wrong.isEmpty(), qPrintable("\n" + wrong.mid(0, 40).join('\n')));
    QVERIFY(outlined > 500);
    QVERIFY2(insideOutline > 100, "an outlined control still has its tooltip");
}

void TestTips::everyTipFitsInEveryLanguage()
{
    m_window->resize(800, 600);
    settle(100);
    QQmlComponent component(qmlEngine(m_window), qmlContext(m_window)->resolvedUrl(QUrl("components/TipBubble.qml")));
    std::unique_ptr<QObject> made(component.create());
    auto *paper = qobject_cast<QQuickItem *>(made.get());
    QVERIFY2(paper, qPrintable(component.errorString()));
    paper->setProperty("room", 788);
    js("shell.setAdvanced(true); shell.currentTarget = 'M 51'");
    const QStringList pages { "ready", "folders", "objects", "nights", "files", "totals", "calibration", "lightcurves", "viewer", "picture", "blink", "check", "stack", "best", "moving", "all", "plan", "view", "sky", "reports", "filetools", "settings", "help" };
    QStringList wrong;
    int placed = 0, shortened = 0;
    for (const QString &code : QStringList { "en" } + QStringLiteral(MERIDIAN_LANGUAGES).split(',', Qt::SkipEmptyParts)) {
        js(QStringLiteral("appSettings.language = '%1'").arg(code));
        settle(200);
        for (const QString &page : pages) {
            js("appSettings.tipsSeen = []");
            visit(page);
            settle(280);
            js("if (shell.tips.shown && shell.tips.opening) shell.tips.begin()");
            settle(280);
            const auto placeAll = [&] { each(m_window->contentItem(), [&](QQuickItem *item) {
                if (item->property("tip").toString().isEmpty() || item->width() <= 0 || item->height() <= 0) return;
                QRectF seen = item->mapRectToScene(item->boundingRect()).intersected(QRectF(0, 0, 800, 600));
                for (QQuickItem *up = item->parentItem(); up; up = up->parentItem())
                    if (up->clip()) seen = seen.intersected(up->mapRectToScene(up->boundingRect()));
                if (seen.width() < 2 || seen.height() < 2) return;
                const QPointF pointer = seen.center();
                const Tips::Found found = Tips::at(m_window, pointer);
                if (found.item != item) return;
                if (!found.cut.isEmpty()) {
                    Tips::fit(paper, found.cut, item, &pointer);
                    ++shortened;
                    if (!QRectF(0, 0, 800, 600).contains(QRectF(paper->position(), QSizeF(paper->width(), paper->height())))) wrong << code + " " + page + ": " + placeOf(item) + " full text outside the window";
                }
                ++placed;
                for (const QPointF *from : { &pointer, static_cast<const QPointF *>(nullptr) }) {
                    Tips::fit(paper, found.text, item, from);
                    const QRectF area(paper->position(), QSizeF(paper->width(), paper->height()));
                    const QString line = code + " " + page + ": " + placeOf(item);
                    if (!QRectF(0, 0, 800, 600).contains(area)) wrong << line + " outside the window";
                    if (from && area.contains(*from)) wrong << line + " under the pointer";
                    if (isControl(item) && area.intersects(seen)) wrong << line + " on top of the control";
                }
            }); };
            placeAll();
            if (page != "lightcurves") continue;
            for (const auto &[button, popup] : { std::pair("curveAdjust", "curveOptions"), std::pair("curveSave", "curveSaveMenu") }) {
                QMetaObject::invokeMethod(named(button), "clicked");
                QTRY_VERIFY(m_window->findChild<QObject *>(popup)->property("opened").toBool());
                placeAll();
                closeDialogs();
            }
        }
    }
    qInfo("%d tips placed, %d with a shortened text", placed, shortened);
    QVERIFY(shortened > 0);
    for (auto it = m_tips.cbegin(); it != m_tips.cend(); ++it) {
        paper->setProperty("room", 788);
        paper->setProperty("text", it.key());
        if (paper->width() > 788 || paper->height() > 300) wrong << it.value() + " is too long: " + it.key();
    }
    js("appSettings.language = 'en'");
    QVERIFY2(placed > 1000, qPrintable(QString::number(placed)));
    QVERIFY2(wrong.isEmpty(), qPrintable("\n" + wrong.join('\n')));
}

void TestTips::cleanupTestCase()
{
    if (m_window) away();
}

static void startWhenShown()
{
    qmlRegisterType<TonightPicksModel>("Meridian", 1, 0, "TonightPicksModel");
    qmlRegisterType<PhotoGalleryModel>("Meridian", 1, 0, "PhotoGalleryModel");
    qmlRegisterType<ObjectOrder>("Meridian", 1, 0, "ObjectOrder");
    qmlRegisterType<MovingObjectsModel>("Meridian", 1, 0, "MovingObjectsModel");
    qmlRegisterType<LightCurveView>("Meridian", 1, 0, "LightCurveView");
    QTimer::singleShot(0, qApp, [] {
        static bool started = false;
        if (std::exchange(started, true)) return;
        TestTips test;
        const int result = QTest::qExec(&test, QCoreApplication::arguments());
        home.reset();
        QCoreApplication::exit(result);
    });
}
Q_COREAPP_STARTUP_FUNCTION(startWhenShown)

#include "tst_tips.moc"
