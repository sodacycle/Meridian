#include "appsettings.h"
#include "fitsscanner.h"
#include "framecullingservice.h"
#include "language.h"
#include "photogallerymodel.h"

#include <QDir>
#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QtTest>
#include <memory>

namespace {

const QString FOLDER = QStringLiteral(":/test-i18n");

QStringList marks(const QString &text, const QString &pattern)
{
    QStringList out;
    auto it = QRegularExpression(pattern).globalMatch(text);
    while (it.hasNext())
        out.append(it.next().captured());
    out.sort();
    return out;
}

QString differenceBetween(const QString &source, const QString &translation, bool countMayBeWords = false)
{
    const QString placeholder = QStringLiteral("%(?:L?[0-9]{1,2}|n)");
    QStringList wanted = marks(source, placeholder);
    QStringList found  = marks(translation, placeholder);
    wanted.removeDuplicates();
    found.removeDuplicates();
    if (countMayBeWords && !found.contains("%n"))
        wanted.removeAll("%n");
    if (wanted != found)
        return QStringLiteral("placeholders differ");
    const QString tag = QStringLiteral("</?[A-Za-z][^<>]*>");
    if (marks(source, tag) != marks(translation, tag))
        return QStringLiteral("tags differ");
    return {};
}

}

class TestLanguage : public QObject
{
    Q_OBJECT

public:
    static void initMain();

private slots:
    void initTestCase();
    void init();
    void bestMatch_data();
    void bestMatch();
    void countryIsKept_data();
    void countryIsKept();
    void followsTheComputerByDefault();
    void savedChoiceIsUsed();
    void unknownSavedChoiceFollowsTheComputer();
    void choiceIsSaved();
    void onlyIncludedLanguagesAreOffered();
    void switchingChangesText();
    void switchingRefreshesOpenPages();
    void switchingRefreshesTheGallery();
    void numbersInFilesIgnoreTheLanguage();
    void differencesAreNoticed();
    void shippedFilesAreComplete();
    void shippedTranslationsKeepPlaceholdersAndTags_data();
    void shippedTranslationsKeepPlaceholdersAndTags();

private:
    QTemporaryDir m_dir;
};

void TestLanguage::initMain()
{
    qputenv("LC_ALL", "de_AT.UTF-8");
    qputenv("LANG", "de_AT.UTF-8");
    qunsetenv("LANGUAGE");
}

void TestLanguage::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName("MeridianTests");
    QCoreApplication::setApplicationName("tst_language");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QVERIFY(QSettings().fileName().startsWith(m_dir.path()));
}

void TestLanguage::init()
{
    QSettings().clear();
}

void TestLanguage::bestMatch_data()
{
    QTest::addColumn<QStringList>("computer");
    QTest::addColumn<QString>("code");

    QTest::newRow("exact")                  << QStringList{ "de-DE", "de" }                << "de";
    QTest::newRow("other country")          << QStringList{ "es-MX", "es" }                << "es";
    QTest::newRow("with script")            << QStringList{ "ja-Jpan-JP" }                 << "ja";
    QTest::newRow("underscores")            << QStringList{ "fr_CA.UTF-8" }                << "fr";
    QTest::newRow("Portugal")               << QStringList{ "pt-PT", "pt" }                << "pt_BR";
    QTest::newRow("British English")        << QStringList{ "en-GB", "de-DE" }             << "en";
    QTest::newRow("second choice")          << QStringList{ "pl-PL", "pl", "it-IT" }       << "it";
    QTest::newRow("first choice wins")      << QStringList{ "fr-FR", "de-DE" }             << "fr";
    QTest::newRow("none")                   << QStringList{ "pl-PL", "pl" }                << "en";
    QTest::newRow("empty")                  << QStringList{}                               << "en";
    QTest::newRow("C")                      << QStringList{ "C" }                          << "en";
    QTest::newRow("similar beginning")      << QStringList{ "fil-PH", "est" }              << "en";
    QTest::newRow("China")                  << QStringList{ "zh-CN", "zh" }                << "zh_CN";
    QTest::newRow("Singapore")              << QStringList{ "zh-Hans-SG", "zh-SG" }        << "zh_CN";
    QTest::newRow("Taiwan")                 << QStringList{ "zh-Hant-TW", "zh-TW", "zh" }  << "en";
    QTest::newRow("Taiwan, then Japanese")  << QStringList{ "zh-TW", "ja-JP" }             << "ja";
    QTest::newRow("Taiwan, then China")     << QStringList{ "zh-TW", "zh-CN" }             << "zh_CN";
}

void TestLanguage::bestMatch()
{
    QFETCH(QStringList, computer);
    QFETCH(QString, code);
    QCOMPARE(Language::bestMatch(computer, Language::codes()), code);
}

void TestLanguage::countryIsKept_data()
{
    QTest::addColumn<QString>("code");
    QTest::addColumn<QString>("computer");
    QTest::addColumn<QString>("used");

    QTest::newRow("German in Austria")        << "de"    << "en_AT" << "de_AT";
    QTest::newRow("English in Germany")       << "en"    << "de_DE" << "en_DE";
    QTest::newRow("Spanish in Mexico")        << "es"    << "es_MX" << "es_MX";
    QTest::newRow("Japanese in the US")       << "ja"    << "en_US" << "ja_JP";
    QTest::newRow("Portuguese in Germany")    << "pt_BR" << "de_DE" << "pt_BR";
    QTest::newRow("Chinese in Taiwan")        << "zh_CN" << "zh_TW" << "zh_CN";
}

void TestLanguage::countryIsKept()
{
    QFETCH(QString, code);
    QFETCH(QString, computer);
    QFETCH(QString, used);
    QCOMPARE(Language::localeFor(code, QLocale(computer)).name(), used);
}

void TestLanguage::followsTheComputerByDefault()
{
    if (QLocale::system().name() != QLatin1String("de_AT")) QSKIP("This system does not take its language from the environment");
    AppSettings settings;
    QCOMPARE(settings.language(), QString());
    Language language(&settings, FOLDER);
    QCOMPARE(language.current(), QString());
    QCOMPARE(language.effective(), QString("de"));
    QCOMPARE(QLocale().name(), QString("de_AT"));
    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("1 Std. 15 Min."));
}

void TestLanguage::savedChoiceIsUsed()
{
    QSettings().setValue("app/language", "es");
    AppSettings settings;
    Language language(&settings, FOLDER);
    QCOMPARE(language.current(), QString("es"));
    QCOMPARE(language.effective(), QString("es"));
    QCOMPARE(QLocale().language(), QLocale::Spanish);
    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("15 min y 1 h"));
}

void TestLanguage::unknownSavedChoiceFollowsTheComputer()
{
    if (QLocale::system().name() != QLatin1String("de_AT")) QSKIP("This system does not take its language from the environment");
    QSettings().setValue("app/language", "xx");
    AppSettings settings;
    Language language(&settings, FOLDER);
    QCOMPARE(language.current(), QString());
    QCOMPARE(language.effective(), QString("de"));
    language.setCurrent("");
    QCOMPARE(settings.language(), QString());
}

void TestLanguage::choiceIsSaved()
{
    {
        AppSettings settings;
        Language language(&settings, FOLDER);
        QSignalSpy changed(&language, &Language::changed);
        language.setCurrent("es");
        QCOMPARE(changed.count(), 1);
        language.setCurrent("es");
        QCOMPARE(changed.count(), 1);
        language.setCurrent("xx");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(language.current(), QString("es"));
        settings.setLanguage("de");
        QCOMPARE(changed.count(), 2);
        QCOMPARE(language.current(), QString("de"));
    }
    AppSettings again;
    QCOMPARE(again.language(), QString("de"));
}

void TestLanguage::onlyIncludedLanguagesAreOffered()
{
    AppSettings settings;
    Language language(&settings, FOLDER);
    QStringList codes, names;
    for (const QVariant &choice : language.choices()) {
        codes.append(choice.toMap().value("code").toString());
        names.append(choice.toMap().value("name").toString());
    }
    QCOMPARE(codes, QStringList({ "en", "es", "de" }));
    QCOMPARE(names, QStringList({ "English", "Español", "Deutsch" }));

    Language englishOnly(&settings, QStringLiteral(":/nothing-here"));
    QCOMPARE(englishOnly.choices().size(), 1);
    QCOMPARE(englishOnly.effective(), QString("en"));
}

void TestLanguage::switchingChangesText()
{
    AppSettings settings;
    settings.setLanguage("en");
    Language language(&settings, FOLDER);
    FrameCullingService culling;
    const auto firstRow = [&culling] { return culling.thresholdTable("balanced").first().toMap(); };

    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("1 h 15 min"));
    QCOMPARE(firstRow().value("label").toString(), QString("Star Count"));
    QCOMPARE(firstRow().value("reject").toString(), QString("reject < 70%"));

    language.setCurrent("de");
    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("1 Std. 15 Min."));
    QCOMPARE(firstRow().value("label").toString(), QString("Sternanzahl"));
    QCOMPARE(firstRow().value("reject").toString(), QString("verwerfen < 70%"));
    QCOMPARE(PhotoGalleryModel::plainNight("2026-03-10 23:00:00"), QString("10. März 2026"));
    FitsScanner scanner;
    scanner.addDirectory("/nowhere");
    QCOMPARE(scanner.statusText(), QString::fromUtf8("1 Ordner hinzugefügt. Bereit zum Einlesen."));

    language.setCurrent("es");
    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("15 min y 1 h"));
    QCOMPARE(firstRow().value("label").toString(), QString("Star Count"));

    language.setCurrent("en");
    QCOMPARE(PhotoGalleryModel::plainDuration(4500), QString("1 h 15 min"));
    QCOMPARE(firstRow().value("label").toString(), QString("Star Count"));
}

void TestLanguage::switchingRefreshesOpenPages()
{
    AppSettings settings;
    settings.setLanguage("en");
    Language language(&settings, FOLDER);
    QQmlEngine engine;
    connect(&language, &Language::changed, &engine, &QQmlEngine::retranslate);

    const QString path = m_dir.filePath("Sample.qml");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("import QtQml\nQtObject { property string text: qsTr(\"Good evening\") }\n");
    file.close();

    QQmlComponent component(&engine, QUrl::fromLocalFile(path));
    std::unique_ptr<QObject> page(component.create());
    QVERIFY2(page, qPrintable(component.errorString()));
    QCOMPARE(page->property("text").toString(), QString("Good evening"));
    language.setCurrent("de");
    QCOMPARE(page->property("text").toString(), QString("Guten Abend"));
    language.setCurrent("en");
    QCOMPARE(page->property("text").toString(), QString("Good evening"));
}

void TestLanguage::switchingRefreshesTheGallery()
{
    AppSettings settings;
    settings.setLanguage("en");
    Language language(&settings, FOLDER);
    PhotoGalleryModel gallery;
    gallery.load({}, { QVariantMap{ { "Target", "M 31" }, { "FITS Count", 3 }, { "Total Integration Time s", 4500.0 } } });
    QSignalSpy refreshed(&gallery, &PhotoGalleryModel::dataChanged);
    language.setCurrent("de");
    QCOMPARE(refreshed.count(), 1);
    QCOMPARE(gallery.get(0).value("totalTime").toString(), QString("1 Std. 15 Min."));
    QCOMPARE(gallery.get(0).value("targetName").toString(), QString("M 31"));
}

void TestLanguage::numbersInFilesIgnoreTheLanguage()
{
    AppSettings settings;
    Language language(&settings, FOLDER);
    language.setCurrent("de");
    QCOMPARE(QLocale().decimalPoint(), QString(","));

    settings.setStretchMin(0.25);
    QVERIFY(settings.pinLocation(48.5, -16.25));
    QSettings().sync();
    AppSettings again;
    QCOMPARE(again.stretchMin(), 0.25);
    QCOMPARE(again.pinnedLatitude(), 48.5);
    QCOMPARE(again.pinnedLongitude(), -16.25);
    QCOMPARE(FitsScanner::extractTargetFromFilename("Light_M 31_10.0s_x.fit"), QString("M 31"));
    QCOMPARE(FitsScanner::formatHMS(3725), QString("1h 2m 5s"));
    QCOMPARE(QString::number(12.5), QString("12.5"));
    QCOMPARE(QString("12.5").toDouble(), 12.5);
}

void TestLanguage::differencesAreNoticed()
{
    QCOMPARE(differenceBetween("%1 of %2", "%2 / %1"), QString());
    QCOMPARE(differenceBetween("<b>Hi</b> %1%", "<b>Salut</b> %1 %"), QString());
    QCOMPARE(differenceBetween("%n photo(s)", "one photo", true), QString());
    QVERIFY(!differenceBetween("%n photo(s)", "photos").isEmpty());
    QVERIFY(!differenceBetween("%1 of %2", "%1").isEmpty());
    QVERIFY(!differenceBetween("%1", "%1 %2").isEmpty());
    QVERIFY(!differenceBetween("<b>Hi</b>", "<b>Salut<b>").isEmpty());
    QVERIFY(!differenceBetween("One<br>Two", "Un Deux").isEmpty());
}

void TestLanguage::shippedFilesAreComplete()
{
    QStringList expected;
    for (const QString &code : Language::codes())
        if (code != "en")
            expected.append("meridian_" + code + ".ts");
    expected.sort();
    QCOMPARE(QDir(MERIDIAN_I18N_DIR).entryList({ "*.ts" }, QDir::Files, QDir::Name), expected);
}

void TestLanguage::shippedTranslationsKeepPlaceholdersAndTags_data()
{
    QTest::addColumn<QString>("path");
    const QFileInfoList files = QDir(MERIDIAN_I18N_DIR).entryInfoList({ "*.ts" }, QDir::Files);
    QVERIFY(!files.isEmpty());
    for (const QFileInfo &file : files)
        QTest::newRow(qPrintable(file.fileName())) << file.absoluteFilePath();
}

void TestLanguage::shippedTranslationsKeepPlaceholdersAndTags()
{
    QFETCH(QString, path);
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));

    QXmlStreamReader xml(&file);
    QStringList problems;
    QString context, source;
    int messages = 0;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement) continue;
        if (xml.name() == QLatin1String("name")) {
            context = xml.readElementText();
        } else if (xml.name() == QLatin1String("source")) {
            source = xml.readElementText();
            ++messages;
        } else if (xml.name() == QLatin1String("translation")) {
            const bool skip = xml.attributes().hasAttribute("type");
            QStringList texts{ QString() };
            bool plural = false;
            while (!(xml.readNext() == QXmlStreamReader::EndElement && xml.name() == QLatin1String("translation"))
                   && !xml.atEnd()) {
                if (xml.isStartElement() && xml.name() == QLatin1String("numerusform")) {
                    if (!plural) texts.clear();
                    plural = true;
                    texts.append(QString());
                } else if (xml.isCharacters() && !(plural && xml.isWhitespace())) {
                    texts.last().append(xml.text());
                }
            }
            if (skip) continue;
            for (const QString &text : std::as_const(texts)) {
                const QString difference = differenceBetween(source, text, plural);
                if (text.trimmed().isEmpty())
                    problems.append(context + ": empty: " + source);
                else if (!difference.isEmpty())
                    problems.append(context + ": " + difference + ": " + source + " -> " + text);
            }
        }
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QVERIFY(messages > 0);
    QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
}

QTEST_MAIN(TestLanguage)
#include "tst_language.moc"
