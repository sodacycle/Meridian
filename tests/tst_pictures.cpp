#include <QtTest>

#include <QBuffer>
#include <QSettings>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrlQuery>

#include "catalogservice.h"
#include "objectpictures.h"
#include "webstore.h"

namespace {

QHash<QString, QByteArray> s_answers;
QList<QUrl> s_asked;

QString questionOf(const QUrl &url)
{
    return url.host() == QLatin1String("en.wikipedia.org") ? QUrlQuery(url).queryItemValue("prop") : url.host();
}

QByteArray picture(const QColor &color, const char *format, const QSize &size = { 300, 200 })
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer out(&bytes);
    out.open(QIODevice::WriteOnly);
    image.save(&out, format);
    return bytes;
}

QJsonObject about(const QString &title, const QString &artist, const QString &licence, const QString &thumb)
{
    return { { "title", title },
             { "imageinfo", QJsonArray { QJsonObject {
                 { "thumburl", thumb }, { "descriptionurl", "https://commons.wikimedia.org/wiki/One" },
                 { "extmetadata", QJsonObject { { "Artist", QJsonObject { { "value", artist } } },
                                                { "LicenseShortName", QJsonObject { { "value", licence } } } } } } } } };
}

QByteArray wrap(const QJsonObject &query)
{
    return QJsonDocument(QJsonObject { { "query", query } }).toJson();
}

}

#ifndef Q_OS_WIN
QNetworkReply *QNetworkAccessManager::get(const QNetworkRequest &request)
{
    s_asked << request.url();
    QNetworkRequest local(QUrl(QStringLiteral("file:///nowhere/at/all")));
    const QString question = questionOf(request.url());
    if (s_answers.contains(question))
        local.setUrl(QUrl(QStringLiteral("data:application/octet-stream;base64,") + QString::fromLatin1(s_answers.value(question).toBase64())));
    return createRequest(GetOperation, local);
}
#endif

class TestPictures : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    CatalogService m_catalog;

    QString put(const QString &name, const QColor &color = Qt::darkBlue)
    {
        const QString path = m_dir.filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly)) file.write(picture(color, "JPG", { 1600, 900 }));
        return path;
    }

    static void answerFor(const QString &title, const QString &file, const QString &artist = "Ann <b>Other</b>")
    {
        s_answers["pageimages"] = wrap({ { "pages", QJsonArray { QJsonObject { { "title", title }, { "pageimage", file } } } } });
        QString shown = file;
        shown.replace('_', ' ');
        s_answers["imageinfo"] = wrap({ { "pages", QJsonArray { about("File:" + shown, artist, "CC BY 4.0", "https://upload.wikimedia.org/a/One.jpg") } } });
        s_answers["upload.wikimedia.org"] = picture(Qt::red, "PNG");
    }

    static QVariantMap shown(const ObjectPictures &pictures, const QString &name) { return pictures.pictures().value(name).toMap(); }

private slots:
    void initTestCase()
    {
        QVERIFY(m_catalog.ready());
        QVERIFY(m_dir.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("MeridianTests");
        QCoreApplication::setApplicationName("tst_pictures");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
    }

    void init()
    {
        s_answers.clear();
        s_asked.clear();
        QSettings().clear();
        QDir(WebStore::picturesFolder()).removeRecursively();
    }

    void readsStackNames_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("object");
        QTest::addColumn<double>("seconds");
        QTest::newRow("Seestar") << "Stacked_120_M 42_10.0s_IRCUT_20250101-010203.jpg" << "M 42" << 1200.0;
        QTest::newRow("Seestar mosaic") << "Stacked_30_mosaic_NGC 7000_20.0s_LP_20250101-010203.jpg" << "NGC 7000" << 600.0;
        QTest::newRow("Siril") << "M_31_200x10sec_final.jpg" << "M 31" << 2000.0;
        QTest::newRow("small copy") << "Stacked_120_M 42_10.0s_IRCUT_20250101-010203_thn.jpg" << "" << 0.0;
        QTest::newRow("starless") << "M_31_200x10sec_starless.jpg" << "" << 0.0;
        QTest::newRow("holiday") << "beach.jpg" << "" << 0.0;
    }

    void readsStackNames()
    {
        QFETCH(QString, name);
        QFETCH(QString, object);
        QFETCH(double, seconds);
        const auto stack = ObjectPictures::stackAt(m_dir.filePath(name));
        QCOMPARE(stack.has_value(), !object.isEmpty());
        if (!stack) return;
        QCOMPARE(stack->object, object);
        QCOMPARE(stack->seconds, seconds);
    }

    void namesArticles()
    {
        QCOMPARE(ObjectPictures::titleFor({ "M 42", "NGC1976" }), QString("Messier 42"));
        QCOMPARE(ObjectPictures::titleFor({ "NGC7000" }), QString("NGC 7000"));
        QCOMPARE(ObjectPictures::titleFor({ "Mercury" }), QString("Mercury (planet)"));
        QCOMPARE(ObjectPictures::titleFor({ "C/2025 A6 (Lemmon)" }), QString("C/2025 A6 (Lemmon)"));
    }

    void showsOwnStackFirst()
    {
#ifdef Q_OS_WIN
        QSKIP("Needs the pretend network");
#endif
        put("own/a/Stacked_10_M 42_10.0s_IRCUT_20250101-010203.jpg", Qt::green);
        put("own/b/Stacked_90_M 42_10.0s_IRCUT_20240101-010203.jpg", Qt::blue);
        answerFor("Messier 42", "Orion.jpg");
        WebStore store;
        ObjectPictures pictures(&m_catalog);
        pictures.setFolders({ m_dir.filePath("own") });
        QSignalSpy reads(&pictures, &ObjectPictures::readingChanged);
        QVERIFY(!pictures.reading());
        pictures.want({ "NGC1976" });
        QVERIFY(pictures.reading());
        QCOMPARE(reads.size(), 1);
        QTRY_VERIFY(shown(pictures, "NGC1976").value("mine").toBool());
        QTRY_VERIFY(!pictures.busy());
        QVERIFY(!pictures.reading());
        QCOMPARE(reads.size(), 4);
        const QString file = QUrl(shown(pictures, "NGC1976").value("source").toString()).toLocalFile();
        const QImage image(file);
        QVERIFY(image.width() > 0 && image.width() <= 720);
        QVERIFY(image.pixelColor(20, 20).blue() > 200);

        pictures.setChoice("web");
        pictures.want({ "NGC1976" });
        QTRY_COMPARE(shown(pictures, "NGC1976").value("credit").toString(), QString("Ann Other, CC BY 4.0"));
        QVERIFY(!shown(pictures, "NGC1976").value("mine").toBool());

        s_asked.clear();
        pictures.setChoice("none");
        pictures.want({ "NGC1976", "NGC7000" });
        QTest::qWait(100);
        QVERIFY(pictures.pictures().isEmpty());
        QVERIFY(s_asked.isEmpty());
    }

    void remembersWebPictures()
    {
#ifdef Q_OS_WIN
        QSKIP("Needs the pretend network");
#endif
        answerFor("NGC 7000", "NGC_7000_+_IC_5070.jpg");
        WebStore store;
        {
            ObjectPictures pictures(&m_catalog);
            pictures.want({ "NGC7000" });
            QTRY_COMPARE(shown(pictures, "NGC7000").value("page").toString(), QString("https://commons.wikimedia.org/wiki/One"));
            QCOMPARE(s_asked.size(), 3);
            QVERIFY(s_asked.at(1).toEncoded().contains("%2B"));
            QVERIFY(!s_asked.at(1).toEncoded().contains("%252B"));
        }
        s_asked.clear();
        ObjectPictures again(&m_catalog);
        again.want({ "NGC7000" });
        QTRY_VERIFY(shown(again, "NGC7000").value("source").toString().startsWith("file:"));
        QVERIFY(s_asked.isEmpty());

        store.measure();
        QVERIFY(store.bytes() > 0);
        connect(&store, &WebStore::cleared, &again, &ObjectPictures::forget);
        store.clear();
        QCOMPARE(store.bytes(), 0.0);
        QVERIFY(again.pictures().isEmpty());
    }

    void worksWithoutSavedData()
    {
#ifdef Q_OS_WIN
        QSKIP("Needs the pretend network");
#endif
        put("own2/Stacked_10_M 31_10.0s_IRCUT_20250101-010203.jpg");
        answerFor("NGC 7000", "One.jpg");
        WebStore store;
        store.setEnabled(false);
        ObjectPictures pictures(&m_catalog);
        pictures.setFolders({ m_dir.filePath("own2") });
        pictures.want({ "NGC7000", "NGC224" });
        QTRY_VERIFY(shown(pictures, "NGC7000").value("source").toString().startsWith("data:"));
        QTRY_VERIFY(shown(pictures, "NGC224").value("source").toString().startsWith("data:"));
        QVERIFY(QDir(WebStore::picturesFolder()).entryList(QDir::Files).isEmpty());
        store.setEnabled(true);
    }

    void neverShowsWithoutCredit()
    {
#ifdef Q_OS_WIN
        QSKIP("Needs the pretend network");
#endif
        WebStore store;
        answerFor("NGC 7000", "One.jpg", "");
        ObjectPictures pictures(&m_catalog);
        pictures.want({ "NGC7000" });
        QTRY_VERIFY(s_asked.size() >= 2 && !pictures.busy());
        QTest::qWait(50);
        QVERIFY(pictures.pictures().isEmpty());
        QCOMPARE(s_asked.size(), 2);
    }

    void survivesNonsense()
    {
#ifdef Q_OS_WIN
        QSKIP("Needs the pretend network");
#endif
        WebStore store;
        for (const QByteArray &nonsense : { QByteArray(), QByteArray("<html>"), QByteArray("{}"), QByteArray("[1,2"), QByteArray("{\"query\":{\"pages\":[{}]}}") }) {
            for (const char *question : { "pageimages", "imageinfo", "upload.wikimedia.org" }) {
                answerFor("NGC 7000", "One.jpg");
                s_answers[question] = nonsense;
                QDir(WebStore::picturesFolder()).removeRecursively();
                ObjectPictures pictures(&m_catalog);
                pictures.want({ "NGC7000" });
                QTRY_VERIFY(!pictures.busy());
                QTest::qWait(20);
                QTRY_VERIFY(!pictures.busy());
                QVERIFY(pictures.pictures().isEmpty());
            }
        }
    }
};

QTEST_MAIN(TestPictures)
#include "tst_pictures.moc"
