#include "wikiservice.h"
#include "webstore.h"
#include <QCoreApplication>
#include <QTimer>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

const QHash<QString, QString> &WikiService::constellationMap()
{
    static const QHash<QString, QString> map = {
        {"And", QT_TR_NOOP("Andromeda")},      {"Ant", QT_TR_NOOP("Antlia")},          {"Aps", QT_TR_NOOP("Apus")},
        {"Aqr", QT_TR_NOOP("Aquarius")},       {"Aql", QT_TR_NOOP("Aquila")},          {"Ara", QT_TR_NOOP("Ara")},
        {"Ari", QT_TR_NOOP("Aries")},          {"Aur", QT_TR_NOOP("Auriga")},          {"Boo", QT_TR_NOOP("Boötes")},
        {"Cae", QT_TR_NOOP("Caelum")},         {"Cam", QT_TR_NOOP("Camelopardalis")},  {"Cnc", QT_TR_NOOP("Cancer")},
        {"CVn", QT_TR_NOOP("Canes Venatici")}, {"CMa", QT_TR_NOOP("Canis Major")},     {"CMi", QT_TR_NOOP("Canis Minor")},
        {"Cap", QT_TR_NOOP("Capricornus")},    {"Car", QT_TR_NOOP("Carina")},          {"Cas", QT_TR_NOOP("Cassiopeia")},
        {"Cen", QT_TR_NOOP("Centaurus")},      {"Cep", QT_TR_NOOP("Cepheus")},         {"Cet", QT_TR_NOOP("Cetus")},
        {"Cha", QT_TR_NOOP("Chamaeleon")},     {"Cir", QT_TR_NOOP("Circinus")},        {"Col", QT_TR_NOOP("Columba")},
        {"Com", QT_TR_NOOP("Coma Berenices")}, {"CrA", QT_TR_NOOP("Corona Australis")},{"CrB", QT_TR_NOOP("Corona Borealis")},
        {"Crv", QT_TR_NOOP("Corvus")},         {"Crt", QT_TR_NOOP("Crater")},          {"Cru", QT_TR_NOOP("Crux")},
        {"Cyg", QT_TR_NOOP("Cygnus")},         {"Del", QT_TR_NOOP("Delphinus")},       {"Dor", QT_TR_NOOP("Dorado")},
        {"Dra", QT_TR_NOOP("Draco")},          {"Equ", QT_TR_NOOP("Equuleus")},        {"Eri", QT_TR_NOOP("Eridanus")},
        {"For", QT_TR_NOOP("Fornax")},         {"Gem", QT_TR_NOOP("Gemini")},          {"Gru", QT_TR_NOOP("Grus")},
        {"Her", QT_TR_NOOP("Hercules")},       {"Hor", QT_TR_NOOP("Horologium")},      {"Hya", QT_TR_NOOP("Hydra")},
        {"Hyi", QT_TR_NOOP("Hydrus")},         {"Ind", QT_TR_NOOP("Indus")},           {"Lac", QT_TR_NOOP("Lacerta")},
        {"Leo", QT_TR_NOOP("Leo")},            {"LMi", QT_TR_NOOP("Leo Minor")},       {"Lep", QT_TR_NOOP("Lepus")},
        {"Lib", QT_TR_NOOP("Libra")},          {"Lup", QT_TR_NOOP("Lupus")},           {"Lyn", QT_TR_NOOP("Lynx")},
        {"Lyr", QT_TR_NOOP("Lyra")},           {"Men", QT_TR_NOOP("Mensa")},           {"Mic", QT_TR_NOOP("Microscopium")},
        {"Mon", QT_TR_NOOP("Monoceros")},      {"Mus", QT_TR_NOOP("Musca")},           {"Nor", QT_TR_NOOP("Norma")},
        {"Oct", QT_TR_NOOP("Octans")},         {"Oph", QT_TR_NOOP("Ophiuchus")},       {"Ori", QT_TR_NOOP("Orion")},
        {"Pav", QT_TR_NOOP("Pavo")},           {"Peg", QT_TR_NOOP("Pegasus")},         {"Per", QT_TR_NOOP("Perseus")},
        {"Phe", QT_TR_NOOP("Phoenix")},        {"Pic", QT_TR_NOOP("Pictor")},          {"Psc", QT_TR_NOOP("Pisces")},
        {"PsA", QT_TR_NOOP("Piscis Austrinus")},{"Pup", QT_TR_NOOP("Puppis")},         {"Pyx", QT_TR_NOOP("Pyxis")},
        {"Ret", QT_TR_NOOP("Reticulum")},      {"Sge", QT_TR_NOOP("Sagitta")},         {"Sgr", QT_TR_NOOP("Sagittarius")},
        {"Sco", QT_TR_NOOP("Scorpius")},       {"Scl", QT_TR_NOOP("Sculptor")},        {"Sct", QT_TR_NOOP("Scutum")},
        {"Ser", QT_TR_NOOP("Serpens")},        {"Sex", QT_TR_NOOP("Sextans")},         {"Tau", QT_TR_NOOP("Taurus")},
        {"Tel", QT_TR_NOOP("Telescopium")},    {"Tri", QT_TR_NOOP("Triangulum")},      {"TrA", QT_TR_NOOP("Triangulum Australe")},
        {"Tuc", QT_TR_NOOP("Tucana")},         {"UMa", QT_TR_NOOP("Ursa Major")},      {"UMi", QT_TR_NOOP("Ursa Minor")},
        {"Vel", QT_TR_NOOP("Vela")},           {"Vir", QT_TR_NOOP("Virgo")},           {"Vol", QT_TR_NOOP("Volans")},
        {"Vul", QT_TR_NOOP("Vulpecula")},
    };
    return map;
}

WikiService::WikiService(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent)
    , m_network(network ? network : new QNetworkAccessManager(this))
{}

QString WikiService::fullConstellation(const QString &abbr) const
{
    if (abbr.isEmpty()) return tr("N/A");
    const QString name = constellationMap().value(abbr);
    return name.isEmpty() ? abbr : tr(name.toUtf8().constData());
}

static constexpr qint64 kFreshFor = 30LL * 24 * 3600;

static QString articleTitle(const QString &objectName)
{
    if (objectName.contains(QStringLiteral("/wiki/"))) {
        QString slug = objectName.section('/', -1);
        return QString(slug).replace('_', ' ');
    }
    static const QRegularExpression catRx(
        QStringLiteral("^(NGC|IC|M)\\s*(\\d+)$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = catRx.match(objectName.trimmed());
    if (m.hasMatch())
        return (m.captured(1).toUpper() == QLatin1String("M") ? QStringLiteral("Messier") : m.captured(1).toUpper()) + QLatin1Char(' ') + m.captured(2);
    if (objectName == QLatin1String("Mercury")) return QStringLiteral("Mercury (planet)");
    return objectName;
}

static bool readable(const std::optional<QByteArray> &answer)
{
    return answer && !QJsonDocument::fromJson(*answer).object().value(QStringLiteral("query")).toObject()
                          .value(QStringLiteral("pages")).toObject().isEmpty();
}

void WikiService::lookup(const QString &objectName)
{
    const QString title = articleTitle(objectName);

    QUrl url(QStringLiteral("https://en.wikipedia.org/w/api.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("action"),      QStringLiteral("query"));
    q.addQueryItem(QStringLiteral("titles"),      title);
    q.addQueryItem(QStringLiteral("prop"),        QStringLiteral("extracts"));
    q.addQueryItem(QStringLiteral("exintro"),     QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("explaintext"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("redirects"),   QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("format"),      QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Meridian/%1 (https://github.com/sodacycle/Meridian)").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(20000);
    const QString key = url.toString();
    const auto kept = WebStore::findAny(key);
    const bool shown = readable(kept);
    if (shown) QTimer::singleShot(0, this, [this, kept, objectName] { tell(*kept, objectName); });
    if (shown && WebStore::find(key, kFreshFor)) return;
    if (!WebStore::mayAsk(url)) {
        if (!shown) QTimer::singleShot(0, this, [this, objectName] { emit lookupFailed(objectName, tr("Wikipedia is busy. Try again in a few minutes.")); });
        return;
    }
    QNetworkReply *reply = m_network->get(req);

    connect(reply, &QNetworkReply::finished, this, [this, reply, objectName, key, kept, shown]() {
        reply->deleteLater();
        WebStore::listen(reply);
        const QByteArray answer = reply->readAll();
        const bool arrived = reply->error() == QNetworkReply::NoError;
        if (arrived && readable(answer)) {
            if (shown && answer == *kept) {
                WebStore::touch(key);
                return;
            }
            WebStore::keep(key, answer);
            tell(answer, objectName);
        } else if (shown) {
            return;
        } else if (arrived) {
            tell(answer, objectName);
        } else {
            emit lookupFailed(objectName, WebStore::mayAsk(reply->url()) ? reply->errorString() : tr("Wikipedia is busy. Try again in a few minutes."));
        }
    });
}

void WikiService::tell(const QByteArray &answer, const QString &objectName)
{
    const QJsonDocument doc = QJsonDocument::fromJson(answer);
    if (!doc.isObject()) {
        emit lookupFailed(objectName, tr("Invalid JSON"));
        return;
    }

    const QJsonObject pages = doc.object()
                                  .value(QStringLiteral("query")).toObject()
                                  .value(QStringLiteral("pages")).toObject();
    if (pages.isEmpty()) {
        emit lookupFailed(objectName, tr("No results"));
        return;
    }

    const QJsonObject page = pages.begin().value().toObject();
    if (page.contains(QStringLiteral("missing"))) {
        emit lookupFailed(objectName, tr("No Wikipedia article found"));
        return;
    }

    QVariantMap data;
    data[QStringLiteral("wikiTitle")] = page.value(QStringLiteral("title")).toString();

    const QString extract = page.value(QStringLiteral("extract")).toString().trimmed();
    if (!extract.isEmpty())
        data[QStringLiteral("extract")] = extract.left(600);

    emit infoboxReady(data, objectName);
}
