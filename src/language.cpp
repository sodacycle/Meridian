#include "language.h"
#include "appsettings.h"

#include <QCoreApplication>
#include <QFile>
#include <QLibraryInfo>
#include <QVariantMap>

namespace {

struct Choice {
    const char *code;
    const char *name;
};

const Choice CHOICES[] = {
    { "en",    "English" },
    { "es",    "Español" },
    { "fr",    "Français" },
    { "de",    "Deutsch" },
    { "pt_BR", "Português (Brasil)" },
    { "it",    "Italiano" },
    { "ja",    "日本語" },
    { "zh_CN", "简体中文" },
};

Language *s_instance = nullptr;

QString languagePart(const QString &code)
{
    return code.section(QLatin1Char('_'), 0, 0).toLower();
}

bool isTraditionalChinese(const QStringList &parts)
{
    for (const QString &part : parts.mid(1)) {
        if (part.compare(QLatin1String("Hans"), Qt::CaseInsensitive) == 0) return false;
        if (part.compare(QLatin1String("Hant"), Qt::CaseInsensitive) == 0) return true;
    }
    for (const QString &part : parts.mid(1)) {
        const QString place = part.toUpper();
        if (place == QLatin1String("TW") || place == QLatin1String("HK") || place == QLatin1String("MO"))
            return true;
    }
    return false;
}

}

Language::Language(AppSettings *settings, QObject *parent)
    : Language(settings, QStringLiteral(":/i18n"), parent)
{}

Language::Language(AppSettings *settings, const QString &folder, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_folder(folder)
{
    const QStringList all = codes();
    for (const QString &code : all)
        if (code == QLatin1String("en") || QFile::exists(m_folder + QStringLiteral("/meridian_") + code + QStringLiteral(".qm")))
            m_available.append(code);

    const QString saved = m_settings->language();
    m_current = m_available.contains(saved) ? saved : QString();
    apply();
    connect(m_settings, &AppSettings::languageChanged, this, &Language::follow);
    s_instance = this;
}

Language::~Language()
{
    if (s_instance == this)
        s_instance = nullptr;
}

Language *Language::instance()
{
    return s_instance;
}

QStringList Language::codes()
{
    QStringList out;
    for (const Choice &choice : CHOICES)
        out.append(QString::fromLatin1(choice.code));
    return out;
}

QVariantList Language::choices() const
{
    QVariantList out;
    for (const Choice &choice : CHOICES) {
        const QString code = QString::fromLatin1(choice.code);
        if (!m_available.contains(code)) continue;
        out.append(QVariantMap{ { QStringLiteral("code"), code },
                                { QStringLiteral("name"), QString::fromUtf8(choice.name) } });
    }
    return out;
}

void Language::setCurrent(const QString &code)
{
    if (!code.isEmpty() && !m_available.contains(code)) return;
    m_settings->setLanguage(code);
}

void Language::follow()
{
    const QString saved = m_settings->language();
    const QString code = m_available.contains(saved) ? saved : QString();
    if (code == m_current) return;
    m_current = code;
    apply();
    emit changed();
}

QString Language::bestMatch(const QStringList &uiLanguages, const QStringList &available)
{
    bool traditionalChinese = false;
    for (const QString &entry : uiLanguages) {
        QString tag = entry.section(QLatin1Char('.'), 0, 0).section(QLatin1Char('@'), 0, 0);
        tag.replace(QLatin1Char('-'), QLatin1Char('_'));
        const QStringList parts = tag.split(QLatin1Char('_'), Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;

        const QString language = parts.first().toLower();
        if (language == QLatin1String("zh")) {
            if (isTraditionalChinese(parts))
                traditionalChinese = true;
            if (traditionalChinese && (parts.size() == 1 || isTraditionalChinese(parts)))
                continue;
        }
        for (const QString &code : available)
            if (languagePart(code) == language)
                return code;
    }
    return QStringLiteral("en");
}

QLocale Language::localeFor(const QString &code, const QLocale &computer)
{
    const QLocale own(code);
    const QLocale combined(own.language(), own.script(), computer.territory());
    if (combined.language() == own.language() && combined.script() == own.script()
        && combined.territory() == computer.territory())
        return combined;
    return own;
}

void Language::apply()
{
    const QLocale computer = QLocale::system();
    m_effective = m_current.isEmpty() ? bestMatch(computer.uiLanguages(), m_available) : m_current;
    QLocale::setDefault(m_current.isEmpty() ? computer : localeFor(m_current, computer));

    install(m_qtBase, QStringLiteral("qtbase_"), true);
    install(m_qtDeclarative, QStringLiteral("qtdeclarative_"), true);
    install(m_app, QStringLiteral("meridian_"), false);
}

void Language::install(QTranslator &translator, const QString &name, bool fromQt)
{
    QCoreApplication::removeTranslator(&translator);
    if (m_effective == QLatin1String("en")) return;

    const QString file = name + m_effective + QStringLiteral(".qm");
    bool loaded = translator.load(m_folder + QLatin1Char('/') + file);
    if (!loaded && fromQt)
        loaded = translator.load(QLibraryInfo::path(QLibraryInfo::TranslationsPath) + QLatin1Char('/') + file);
    if (loaded)
        QCoreApplication::installTranslator(&translator);
}
