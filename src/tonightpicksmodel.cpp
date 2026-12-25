#include "tonightpicksmodel.h"
#include "language.h"
#include "objectnames.h"
#include "catalogservice.h"
#include "worldclock.h"

#include <QDateTime>
#include <QLocale>
#include <QMetaObject>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace {

constexpr qint64 kMinuteMs      = 60000;
constexpr qint64 kDayMs         = Q_INT64_C(86400000);
constexpr int    kStepMinutes   = 10;
constexpr int    kHalfNightMin  = 9 * 60;
constexpr int    kPickLimit     = 12;
constexpr double kFaintestMag   = 8.0;
constexpr double kSmallestSize  = 5.0;
constexpr double kLowestAlt     = 25.0;

double interest(const TonightPick &pick)
{
    return (kFaintestMag - pick.entry.mag)
         + 1.2 * std::log2(std::min(pick.entry.sizeArcmin, 120.0) / kSmallestSize)
         + pick.altitude / 30.0;
}

}

TonightPicksModel::TonightPicksModel(QObject *parent)
    : QAbstractListModel(parent)
{
    if (Language *language = Language::instance())
        connect(language, &Language::changed, this, &TonightPicksModel::refresh);
}

int TonightPicksModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QHash<int, QByteArray> TonightPicksModel::roleNames() const
{
    return {
        { ObjectNameRole,    "catalogName"   },
        { TitleRole,         "title"         },
        { KindRole,          "kind"          },
        { KindTextRole,      "kindText"      },
        { ConstellationRole, "constellation" },
        { BestTimeRole,      "bestTime"      },
        { WhereRole,         "where"         },
    };
}

QVariant TonightPicksModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_picks.size()) return {};
    const TonightPick &pick = m_picks.at(index.row());
    switch (role) {
    case ObjectNameRole:    return pick.entry.name;
    case TitleRole:         return titleFor(pick.entry.name, pick.entry.commonName);
    case KindRole:          return kindFor(pick.entry.type);
    case KindTextRole:      return kindTextFor(pick.entry.type);
    case ConstellationRole: return pick.entry.constellation;
    case BestTimeRole:
        return bestText(pick.bestMs, QDateTime::currentMSecsSinceEpoch());
    case WhereRole:         return whereText(pick.altitude, pick.azimuth);
    default:                return {};
    }
}

QObject *TonightPicksModel::catalog() const { return m_catalog; }

void TonightPicksModel::setCatalog(QObject *catalog)
{
    auto *source = qobject_cast<CatalogService *>(catalog);
    if (m_catalog == source) return;
    m_catalog = source;
    delete m_sky;
    m_sky = source ? new PlannerService(source, this) : nullptr;
    touch();
}

void TonightPicksModel::setLatitude(double v)
{
    if (m_latitude == v) return;
    m_latitude = v;
    touch();
}

void TonightPicksModel::setLongitude(double v)
{
    if (m_longitude == v) return;
    m_longitude = v;
    touch();
}

void TonightPicksModel::setNightOffset(int v)
{
    if (m_nightOffset == v) return;
    m_nightOffset = v;
    touch();
}

void TonightPicksModel::setViewSectors(const QVariantList &v)
{
    if (m_viewSectors == v) return;
    m_viewSectors = v;
    touch();
}

void TonightPicksModel::setViewMinAltitude(double v)
{
    if (m_viewMinAltitude == v) return;
    m_viewMinAltitude = v;
    touch();
}

void TonightPicksModel::setViewFilterEnabled(bool v)
{
    if (m_viewFilterEnabled == v) return;
    m_viewFilterEnabled = v;
    touch();
}

void TonightPicksModel::touch()
{
    emit inputChanged();
    if (m_queued) return;
    m_queued = true;
    QMetaObject::invokeMethod(this, &TonightPicksModel::refresh, Qt::QueuedConnection);
}

int TonightPicksModel::rowOf(const QString &objectName) const
{
    for (int i = 0; i < m_picks.size(); ++i)
        if (m_picks.at(i).entry.name == objectName)
            return i;
    return -1;
}

PlannerEntry TonightPicksModel::entryAt(int row) const
{
    return row >= 0 && row < m_picks.size() ? m_picks.at(row).entry : PlannerEntry();
}

QString TonightPicksModel::titleFor(const QString &objectName, const QString &commonNames)
{
    return ObjectNames::title(objectName, commonNames);
}

QString TonightPicksModel::kindFor(const QString &type)
{
    const QString t = type.toLower();
    if (t == QLatin1String("planet") || t == QLatin1String("moon") || t == QLatin1String("comet")) return t;
    if (t.contains(QLatin1String("galaxy")))             return QStringLiteral("galaxy");
    if (t.contains(QLatin1String("globular")))           return QStringLiteral("globular");
    if (t.contains(QLatin1String("planetary")))          return QStringLiteral("shell");
    if (t.contains(QLatin1String("supernova")))          return QStringLiteral("shell");
    if (t.contains(QLatin1String("nebula")))             return QStringLiteral("nebula");
    if (t.contains(QLatin1String("hii")))                return QStringLiteral("nebula");
    return QStringLiteral("cluster");
}

QString TonightPicksModel::kindTextFor(const QString &type)
{
    const QString t = type.toLower();
    if (t == QLatin1String("planet"))                    return tr("Planet");
    if (t == QLatin1String("moon"))                      return tr("The Moon");
    if (t == QLatin1String("comet"))                     return tr("Comet");
    if (t.contains(QLatin1String("galaxy ")))            return tr("Group of galaxies");
    if (t.contains(QLatin1String("galaxy")))             return tr("Galaxy");
    if (t.contains(QLatin1String("globular")))           return tr("Ball of very old stars");
    if (t.contains(QLatin1String("planetary")))          return tr("Shell of a dying star");
    if (t.contains(QLatin1String("supernova")))          return tr("Remains of an exploded star");
    if (t.contains(QLatin1String("star cluster + neb"))) return tr("Young stars and glowing gas");
    if (t.contains(QLatin1String("reflection")))         return tr("Dust lit by nearby stars");
    if (t.contains(QLatin1String("dark")))               return tr("Dark cloud of dust");
    if (t.contains(QLatin1String("nebula")))             return tr("Cloud of gas and dust");
    if (t.contains(QLatin1String("hii")))                return tr("Cloud of glowing gas");
    if (t.contains(QLatin1String("association")))        return tr("Rich field of stars");
    if (t.contains(QLatin1String("cluster")))            return tr("Star cluster");
    return type;
}

QString TonightPicksModel::typeText(const QString &type)
{
    static const char *const names[] = {
        QT_TR_NOOP("Galaxy"),
        QT_TR_NOOP("Star"),
        QT_TR_NOOP("Reflection Nebula"),
        QT_TR_NOOP("Nebula"),
        QT_TR_NOOP("Supernova remnant"),
        QT_TR_NOOP("Galaxy Pair"),
        QT_TR_NOOP("Galaxy Triplet"),
        QT_TR_NOOP("Double star"),
        QT_TR_NOOP("Association of stars"),
        QT_TR_NOOP("Globular Cluster"),
        QT_TR_NOOP("Planetary Nebula"),
        QT_TR_NOOP("Star cluster + Nebula"),
        QT_TR_NOOP("Open Cluster"),
        QT_TR_NOOP("HII Ionized region"),
        QT_TR_NOOP("Emission Nebula"),
        QT_TR_NOOP("Nova star"),
        QT_TR_NOOP("Planet"),
        QT_TR_NOOP("Moon"),
        QT_TR_NOOP("Comet"),
    };
    for (const char *name : names)
        if (type.compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return tr(name);
    return type;
}

QString TonightPicksModel::bestText(qint64 bestMs, qint64 nowMs)
{
    if (std::abs(bestMs - nowMs) <= 20 * kMinuteMs)
        return tr("Best right now");
    return tr("Best around %1")
        .arg(QLocale().toString(QDateTime::fromMSecsSinceEpoch(bestMs, WorldClock::zoneAt(bestMs)).time(), QLocale::ShortFormat));
}

QString TonightPicksModel::whereText(double altitude, double azimuth)
{
    if (altitude >= 75.0)
        return tr("almost overhead");
    const int sector = static_cast<int>(std::lround(std::fmod(azimuth + 360.0, 360.0) / 45.0)) % 8;
    const QString names[] = { tr("in the north"), tr("in the north-east"), tr("in the east"), tr("in the south-east"),
                              tr("in the south"), tr("in the south-west"), tr("in the west"), tr("in the north-west") };
    const QString height = altitude >= 55.0 ? tr("high %1", "how high and where in the sky")
                         : altitude >= 35.0 ? tr("halfway up %1", "how high and where in the sky")
                                            : tr("fairly low %1", "how high and where in the sky");
    return height.arg(names[sector]);
}

double TonightPicksModel::sunAltitude(const PlannerService &, qint64 ms, double latitude, double longitude)
{
    return PlannerService::sunAltitude(ms, latitude, longitude);
}

TonightPicksModel::Night TonightPicksModel::nightFor(const PlannerService &sky, qint64 nowMs, double latitude,
                                                     double longitude, int nightOffset)
{
    const auto darkSteps = [&](qint64 midnightMs, qint64 fromMs) {
        for (const double sunLimit : { -12.0, -6.0, -0.833 }) {
            Night night;
            for (int m = -kHalfNightMin; m <= kHalfNightMin; m += kStepMinutes) {
                const qint64 ms = midnightMs + m * kMinuteMs;
                if (sunAltitude(sky, ms, latitude, longitude) < sunLimit)
                    night.darkMs.append(ms);
            }
            if (!night.darkMs.isEmpty()) {
                night.darkMs.removeIf([fromMs](qint64 ms) { return ms < fromMs; });
                return night;
            }
        }
        return Night();
    };

    const qint64 lonOffsetMs  = static_cast<qint64>(longitude / 15.0 * 3600000.0);
    const qint64 localMs      = nowMs + lonOffsetMs;
    const qint64 lastMidnight = (localMs / kDayMs) * kDayMs - lonOffsetMs;

    qint64 tonight = lastMidnight + kDayMs;
    if (nowMs - lastMidnight < kDayMs / 2 && !darkSteps(lastMidnight, nowMs).darkMs.isEmpty())
        tonight = lastMidnight;
    return darkSteps(tonight + nightOffset * kDayMs, nowMs);
}

bool TonightPicksModel::inView(double altitude, double azimuth) const
{
    if (!m_viewFilterEnabled) return true;
    if (altitude < m_viewMinAltitude) return false;
    const int sector = static_cast<int>(std::lround(azimuth / 45.0)) % 8;
    return m_viewSectors.size() != 8 || m_viewSectors.at(sector).toBool();
}

QList<TonightPick> TonightPicksModel::choose(const Night &night, int limit) const
{
    QList<TonightPick> picks;
    if (!m_sky || night.darkMs.isEmpty()) return picks;

    const VisibleObjectsModel *objects = m_sky->objects();
    for (int i = 0; i < objects->entryCount(); ++i) {
        TonightPick pick;
        pick.entry = objects->entryAt(i);
        const PlannerEntry &e = pick.entry;
        if (e.commonName.isEmpty() || e.mag > kFaintestMag || e.sizeArcmin < kSmallestSize) continue;

        for (const qint64 ms : night.darkMs) {
            const double lst = m_sky->lst(m_sky->toJD(static_cast<double>(ms)), m_longitude);
            const double alt = m_sky->altitudeDeg(e.raHours, e.decDeg, m_latitude, lst);
            if (alt <= pick.altitude) continue;
            const double az = m_sky->azimuthDeg(e.raHours, e.decDeg, m_latitude, lst);
            if (!inView(alt, az)) continue;
            pick.altitude = alt;
            pick.azimuth  = az;
            pick.bestMs   = ms;
        }
        if (pick.altitude >= kLowestAlt)
            picks.append(pick);
    }

    std::stable_sort(picks.begin(), picks.end(), [](const TonightPick &a, const TonightPick &b) {
        return interest(a) > interest(b);
    });

    QSet<QString> seen;
    QList<TonightPick> best;
    for (const TonightPick &pick : std::as_const(picks)) {
        const QString title = titleFor(pick.entry.name, pick.entry.commonName);
        if (seen.contains(title)) continue;
        seen.insert(title);
        best.append(pick);
        if (best.size() == limit) break;
    }
    return best;
}

void TonightPicksModel::refresh()
{
    m_queued = false;
    QList<TonightPick> picks;
    bool dark = true;
    if (m_sky && (m_latitude != 0.0 || m_longitude != 0.0)) {
        m_sky->compute(m_latitude, m_longitude, m_nightOffset);
        const Night night = nightFor(*m_sky, QDateTime::currentMSecsSinceEpoch(),
                                     m_latitude, m_longitude, m_nightOffset);
        dark  = !night.darkMs.isEmpty();
        picks = choose(night, kPickLimit);
    }
    beginResetModel();
    m_picks    = picks;
    m_getsDark = dark;
    endResetModel();
    emit picksChanged();
}
