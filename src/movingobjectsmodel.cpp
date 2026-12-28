#include "movingobjectsmodel.h"
#include "language.h"
#include "webstore.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QNetworkReply>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <memory>

namespace {

constexpr qint64 kStepMs = 10 * 60000;
constexpr double kLowestAlt = 10.0;
constexpr qint64 kCometsFreshFor = 3LL * 24 * 3600;
constexpr qint64 kAskAgain = 600;
const QString kComets = QStringLiteral("https://www.minorplanetcenter.net/iau/Ephemerides/Comets/Soft00Cmt.txt");

double julian(double ms) { return ms / 86400000.0 + 2440587.5; }

}

MovingObjectsModel::MovingObjectsModel(QObject *parent, QNetworkAccessManager *network)
    : QAbstractListModel(parent)
    , m_network(network ? network : new QNetworkAccessManager(this))
{
    if (Language *language = Language::instance())
        connect(language, &Language::changed, this, &MovingObjectsModel::refresh);
}

int MovingObjectsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> MovingObjectsModel::roleNames() const
{
    return {
        { TonightPicksModel::ObjectNameRole,    "catalogName"   },
        { TonightPicksModel::TitleRole,         "title"         },
        { TonightPicksModel::KindRole,          "kind"          },
        { TonightPicksModel::KindTextRole,      "kindText"      },
        { TonightPicksModel::ConstellationRole, "constellation" },
        { TonightPicksModel::BestTimeRole,      "bestTime"      },
        { TonightPicksModel::WhereRole,         "where"         },
    };
}

QVariant MovingObjectsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_picks.size()) return {};
    const Pick &pick = m_picks.at(index.row());
    switch (role) {
    case TonightPicksModel::ObjectNameRole: return pick.entry.name;
    case TonightPicksModel::TitleRole:      return TonightPicksModel::titleFor(pick.entry.name, pick.entry.commonName);
    case TonightPicksModel::KindRole:       return TonightPicksModel::kindFor(pick.entry.type);
    case TonightPicksModel::KindTextRole:
        if (pick.entry.type == QLatin1String("Moon")) return tr("%1% of its face is lit").arg(qRound(pick.litPercent));
        if (pick.entry.type == QLatin1String("Comet")) return tr("Comet, about magnitude %1").arg(QString::number(pick.entry.mag, 'f', 1));
        return TonightPicksModel::kindTextFor(pick.entry.type);
    case TonightPicksModel::ConstellationRole: return pick.entry.constellation;
    case TonightPicksModel::BestTimeRole:   return TonightPicksModel::bestText(qint64(pick.entry.bestMs), QDateTime::currentMSecsSinceEpoch());
    case TonightPicksModel::WhereRole:      return TonightPicksModel::whereText(pick.entry.peakAlt, pick.azimuth);
    default: return {};
    }
}

template <typename T> void MovingObjectsModel::change(T &mine, const T &value)
{
    if (mine == value) return;
    mine = value;
    touch();
}

void MovingObjectsModel::setActive(bool v)              { change(m_active, v); }
void MovingObjectsModel::setLatitude(double v)          { change(m_latitude, v); }
void MovingObjectsModel::setLongitude(double v)         { change(m_longitude, v); }
void MovingObjectsModel::setNightOffset(int v)          { change(m_nightOffset, v); }
void MovingObjectsModel::setFaintest(double v)          { change(m_faintest, v); }
void MovingObjectsModel::setViewSectors(const QVariantList &v) { change(m_viewSectors, v); }
void MovingObjectsModel::setViewMinAltitude(double v)   { change(m_viewMinAltitude, v); }
void MovingObjectsModel::setViewFilterEnabled(bool v)   { change(m_viewFilterEnabled, v); }

void MovingObjectsModel::touch()
{
    emit inputChanged();
    if (m_queued) return;
    m_queued = true;
    QTimer::singleShot(0, this, &MovingObjectsModel::refresh);
}

PlannerEntry MovingObjectsModel::entryAt(int row) const
{
    return row >= 0 && row < m_picks.size() ? m_picks.at(row).entry : PlannerEntry();
}

QList<MovingObjectsModel::Pick> MovingObjectsModel::choose(const QList<SolarSystem::Comet> &comets, double latitude, double longitude,
                                                           qint64 nowMs, int nightOffset, double faintest,
                                                           const std::function<bool(double, double)> &inView, bool *dark)
{
    const PlannerService sky(nullptr);
    const NightTimes night = PlannerService::nightTimes(latitude, longitude, nowMs, nightOffset);
    QList<double> dusk, deep;
    for (qint64 ms = qint64(night.midnightMs) - 12 * 3600000; ms <= qint64(night.midnightMs) + 12 * 3600000; ms += kStepMs) {
        const double sun = PlannerService::sunAltitude(ms, latitude, longitude);
        if (sun < -5.0 && ms >= nowMs) dusk << double(ms);
        if (sun < -12.0 && ms >= nowMs) deep << double(ms);
    }
    if (dark) *dark = !dusk.isEmpty();

    QList<Pick> picks;
    const auto consider = [&](const QString &name, const QString &type, const QList<double> &times, const auto &spotAt,
                              const std::shared_ptr<const SolarSystem::Comet> &orbit = {}) {
        Pick best;
        bool open = false;
        double from = 0;
        for (const double ms : times) {
            const SolarSystem::Spot spot = spotAt(julian(ms));
            const double lst = sky.lst(sky.toJD(ms), longitude);
            const double alt = sky.altitudeDeg(spot.raHours, spot.decDeg, latitude, lst), az = sky.azimuthDeg(spot.raHours, spot.decDeg, latitude, lst);
            const bool up = alt >= kLowestAlt && inView(alt, az);
            if (up && !open) from = ms;
            open = up;
            if (!up) continue;
            PlannerEntry &e = best.entry;
            if (ms - from >= e.untilMs - e.fromMs) { e.fromMs = from; e.untilMs = ms; }
            if (alt <= e.peakAlt) continue;
            e.peakAlt = alt;
            e.bestMs = ms;
            e.raHours = spot.raHours;
            e.decDeg = spot.decDeg;
            e.mag = spot.mag;
            e.sizeArcmin = spot.sizeArcmin;
            best.azimuth = az;
            best.litPercent = spot.litPercent;
        }
        if (best.entry.bestMs == 0) return;
        best.entry.name = name;
        best.entry.type = type;
        best.entry.orbit = orbit;
        if (type != QLatin1String("Comet")) best.entry.commonName = name;
        best.entry.windowH = (best.entry.untilMs - best.entry.fromMs) / 3600000.0;
        best.entry.allNight = times.size() > 1 && best.entry.fromMs == times.first() && best.entry.untilMs == times.last();
        const double lst = sky.lst(sky.toJD(night.midnightMs), longitude);
        best.entry.altAtMidnight = sky.altitudeDeg(best.entry.raHours, best.entry.decDeg, latitude, lst);
        picks << best;
    };

    consider(QStringLiteral("Moon"), QStringLiteral("Moon"), dusk, [](double jd) { return SolarSystem::moon(jd); });
    for (const QString &name : SolarSystem::planets())
        consider(name, QStringLiteral("Planet"), dusk, [&](double jd) { return SolarSystem::planet(name, jd).value_or(SolarSystem::Spot()); });
    std::stable_sort(picks.begin(), picks.end(), [](const Pick &a, const Pick &b) { return a.entry.mag < b.entry.mag; });

    const qsizetype first = picks.size();
    const double middle = julian(night.midnightMs);
    for (const SolarSystem::Comet &comet : comets)
        if (SolarSystem::comet(comet, middle).mag <= faintest)
            consider(comet.name, QStringLiteral("Comet"), deep.isEmpty() ? dusk : deep, [&](double jd) { return SolarSystem::comet(comet, jd); },
                     std::make_shared<const SolarSystem::Comet>(comet));
    std::stable_sort(picks.begin() + first, picks.end(), [](const Pick &a, const Pick &b) { return a.entry.mag < b.entry.mag; });
    return picks;
}

void MovingObjectsModel::refresh()
{
    m_queued = false;
    if (!m_active) return;
    fetchComets();
    QList<Pick> picks;
    bool dark = true;
    if (m_latitude != 0.0 || m_longitude != 0.0)
        picks = choose(m_comets, m_latitude, m_longitude, QDateTime::currentMSecsSinceEpoch(), m_nightOffset, m_faintest,
                       [this](double alt, double az) {
                           if (!m_viewFilterEnabled) return true;
                           return alt >= m_viewMinAltitude && (m_viewSectors.size() != 8 || m_viewSectors.at(int(std::lround(az / 45.0)) % 8).toBool());
                       }, &dark);
    beginResetModel();
    m_picks = picks;
    m_getsDark = dark;
    endResetModel();
    emit picksChanged();
}

QList<SolarSystem::Comet> MovingObjectsModel::keptComets()
{
    const auto file = WebStore::findAny(kComets);
    return file ? SolarSystem::readComets(*file) : QList<SolarSystem::Comet>();
}

void MovingObjectsModel::useComets(const QByteArray &file)
{
    const auto comets = SolarSystem::readComets(file);
    if (!comets.isEmpty()) m_comets = comets;
}

void MovingObjectsModel::fetchComets()
{
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (m_fetching || now - m_cometsAsked < (m_comets.isEmpty() ? kAskAgain : kCometsFreshFor)) return;
    m_cometsAsked = now;
    const auto kept = WebStore::findAny(kComets);
    if (kept) useComets(*kept);
    const bool usable = kept && !SolarSystem::readComets(*kept).isEmpty();
    if ((usable && WebStore::find(kComets, kCometsFreshFor)) || !WebStore::mayAsk(QUrl(kComets))) return;
    m_fetching = true;
    QNetworkRequest request { QUrl(kComets) };
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Meridian/%1 (https://github.com/sodacycle/Meridian)").arg(QCoreApplication::applicationVersion()));
    request.setTransferTimeout(20000);
    if (usable) WebStore::askForNewer(request, kComets);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_fetching = false;
        WebStore::listen(reply);
        if (WebStore::unchanged(reply)) {
            WebStore::touch(kComets);
            return;
        }
        const QByteArray file = reply->readAll();
        if (reply->error() == QNetworkReply::NoError && !SolarSystem::readComets(file).isEmpty()) {
            WebStore::keep(kComets, file, reply);
            useComets(file);
        }
        refresh();
    });
}
