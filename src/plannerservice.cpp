#include "plannerservice.h"
#include "objectnames.h"
#include <QDateTime>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kDeg2Rad       = 3.14159265358979323846 / 180.0;
constexpr qint64 kDayMs         = Q_INT64_C(86400000);
constexpr qint64 kStepMs        = 5 * 60000;
constexpr double kLowestAlt     = 15.0;
constexpr double kSunOnHorizon  = -0.833;
constexpr double kDuskSunAlt    = -6.0;

double wrap360(double deg)
{
    return std::fmod(std::fmod(deg, 360.0) + 360.0, 360.0);
}

double julianDay(double ms)
{
    return ms / 86400000.0 + 2440587.5;
}

double siderealDeg(double jd, double lonDeg)
{
    const double days = jd - 2451545.0;
    const double T    = days / 36525.0;
    return wrap360(280.46061837 + 360.98564736629 * days + 0.000387933 * T * T - T * T * T / 38710000.0 + lonDeg);
}

double altitudeOf(double raH, double decDeg, double latDeg, double lstDeg)
{
    const double ha  = (lstDeg - raH * 15.0) * kDeg2Rad;
    const double dec = decDeg * kDeg2Rad;
    const double lat = latDeg * kDeg2Rad;
    const double sinAlt = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(ha);
    return std::asin(std::clamp(sinAlt, -1.0, 1.0)) / kDeg2Rad;
}

struct Below { bool ever = false; double fromMs = 0.0; double untilMs = 0.0; };

Below sunBelow(double limit, double lat, double lon, qint64 midnightMs)
{
    const auto alt = [&](qint64 ms) { return PlannerService::sunAltitude(ms, lat, lon) - limit; };
    qint64 lowest = midnightMs;
    for (qint64 ms = midnightMs - 2 * 3600000; ms <= midnightMs + 2 * 3600000; ms += kStepMs)
        if (alt(ms) < alt(lowest)) lowest = ms;
    if (alt(lowest) >= 0.0) return {};
    const auto edge = [&](int direction) -> double {
        const qint64 end = midnightMs + direction * kDayMs / 2;
        qint64 dark = lowest;
        for (qint64 ms = lowest + direction * kStepMs; direction * (end - ms) >= 0; ms += direction * kStepMs) {
            if (alt(ms) < 0.0) { dark = ms; continue; }
            qint64 light = ms;
            while (std::abs(light - dark) > 1000) {
                const qint64 middle = dark + (light - dark) / 2;
                (alt(middle) < 0.0 ? dark : light) = middle;
            }
            return static_cast<double>(dark);
        }
        return static_cast<double>(end);
    };
    return { true, edge(-1), edge(1) };
}

}

VisibleObjectsModel::VisibleObjectsModel(QObject *parent)
    : QAbstractListModel(parent)
{}

int VisibleObjectsModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_entries.size();
}

QHash<int, QByteArray> VisibleObjectsModel::roleNames() const
{
    return {
        { NameRole,          "name"          },
        { CommonNameRole,    "commonName"    },
        { TypeRole,          "type"          },
        { ConstellationRole, "constellation" },
        { MagRole,           "mag"           },
        { SizeArcminRole,    "sizeArcmin"    },
        { RaHoursRole,       "raHours"       },
        { DecDegRole,        "decDeg"        },
        { AltAtMidnightRole, "altAtMidnight" },
        { PeakAltRole,       "peakAlt"       },
        { WindowHRole,       "windowH"       },
        { CircumpolarRole,   "circumpolar"   },
        { AllNightRole,      "allNight"      },
        { FromMsRole,        "fromMs"        },
        { UntilMsRole,       "untilMs"       },
        { BestMsRole,        "bestMs"        },
    };
}

QVariant VisibleObjectsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return {};
    const PlannerEntry &e = m_entries.at(index.row());
    switch (role) {
    case NameRole:          return e.name;
    case CommonNameRole:    return e.commonName;
    case TypeRole:          return e.type;
    case ConstellationRole: return e.constellation;
    case MagRole:           return e.mag;
    case SizeArcminRole:    return e.sizeArcmin;
    case RaHoursRole:       return e.raHours;
    case DecDegRole:        return e.decDeg;
    case AltAtMidnightRole: return e.altAtMidnight;
    case PeakAltRole:       return e.peakAlt;
    case WindowHRole:       return e.windowH;
    case CircumpolarRole:   return e.circumpolar;
    case AllNightRole:      return e.allNight;
    case FromMsRole:        return e.fromMs;
    case UntilMsRole:       return e.untilMs;
    case BestMsRole:        return e.bestMs;
    default:                return {};
    }
}

void VisibleObjectsModel::setEntries(const QList<PlannerEntry> &entries)
{
    m_allEntries = entries;
    rebuild();
}

int VisibleObjectsModel::entryCount() const
{
    return m_entries.size();
}

PlannerEntry VisibleObjectsModel::entryAt(int index) const
{
    if (index < 0 || index >= m_entries.size()) return {};
    return m_entries.at(index);
}

void VisibleObjectsModel::setFilter(const QString &text)
{
    if (m_filter == text) return;
    m_filter = text;
    rebuild();
}

void VisibleObjectsModel::setKind(const QString &kind)
{
    if (m_kind == kind) return;
    m_kind = kind;
    rebuild();
}

void VisibleObjectsModel::setAllNightOnly(bool on)
{
    if (m_allNightOnly == on) return;
    m_allNightOnly = on;
    rebuild();
}

PlannerEntry VisibleObjectsModel::find(const QString &name) const
{
    for (const PlannerEntry &e : m_allEntries)
        if (e.name == name) return e;
    return {};
}

bool VisibleObjectsModel::isKind(const QString &type, const QString &kind)
{
    const QString t = type.toLower();
    const bool galaxy = t.contains(QLatin1String("galax"));
    if (kind == QLatin1String("galaxy"))  return galaxy;
    if (kind == QLatin1String("cluster")) return !galaxy && (t.contains(QLatin1String("cluster")) || t.contains(QLatin1String("association")));
    if (kind == QLatin1String("nebula"))  return t.contains(QLatin1String("neb")) || t.contains(QLatin1String("hii"))
                                              || t.contains(QLatin1String("supernova"));
    return true;
}

void VisibleObjectsModel::sortBy(const QString &column, bool ascending)
{
    m_sortCol = column;
    m_sortAsc = ascending;
    rebuild();
}

void VisibleObjectsModel::rebuild()
{
    beginResetModel();

    if (m_filter.isEmpty() && m_kind.isEmpty() && !m_allNightOnly) {
        m_entries = m_allEntries;
    } else {
        const QString f = m_filter.toLower();
        m_entries.clear();
        for (const PlannerEntry &e : m_allEntries) {
            if ((!m_allNightOnly || e.allNight) && isKind(e.type, m_kind) && (e.name.toLower().contains(f) || e.commonName.toLower().contains(f)
                || (!e.commonName.isEmpty() && ObjectNames::title(e.name, e.commonName).toLower().contains(f))))
                m_entries.append(e);
        }
    }

    if (!m_sortCol.isEmpty()) {
        const QString col = m_sortCol;
        const bool    asc = m_sortAsc;
        std::stable_sort(m_entries.begin(), m_entries.end(),
            [&](const PlannerEntry &first, const PlannerEntry &second) {
                const PlannerEntry &a = asc ? first : second;
                const PlannerEntry &b = asc ? second : first;
                bool less = false;
                if      (col == QLatin1String("Name"))    {
                    const QString na = ObjectNames::title(a.name, a.commonName);
                    const QString nb = ObjectNames::title(b.name, b.commonName);
                    less = na.compare(nb, Qt::CaseInsensitive) < 0;
                } else if (col == QLatin1String("Type"))       { less = a.type.compare(b.type, Qt::CaseInsensitive) < 0; }
                  else if (col == QLatin1String("Con"))        { less = a.constellation.compare(b.constellation, Qt::CaseInsensitive) < 0; }
                  else if (col == QLatin1String("Mag"))        { less = a.mag < b.mag; }
                  else if (col == QLatin1String("Size"))       { less = a.sizeArcmin < b.sizeArcmin; }
                  else if (col == QLatin1String("Peak Alt"))   { less = a.peakAlt < b.peakAlt; }
                  else if (col == QLatin1String("Window"))     { less = a.windowH < b.windowH; }
                  else if (col == QLatin1String("UTC Visible")){ less = a.fromMs < b.fromMs; }
                return less;
            });
    }

    endResetModel();
}

PlannerService::PlannerService(CatalogService *catalog, QObject *parent)
    : QObject(parent)
    , m_catalog(catalog)
    , m_model(new VisibleObjectsModel(this))
{
    if (!m_catalog) return;
    if (m_catalog->ready())
        m_ready = true;

    connect(m_catalog, &CatalogService::catalogLoaded, this, [this]() {
        if (!m_ready) {
            m_ready = true;
            emit readyChanged();
        }
        if (m_lat != 0.0 || m_lon != 0.0)
            doCompute();
    });
}

void PlannerService::compute(double lat, double lon, int nightOffset)
{
    m_lat         = lat;
    m_lon         = lon;
    m_nightOffset = nightOffset;
    m_nowMs       = 0;
    if (m_catalog->ready())
        doCompute();
}

void PlannerService::computeAt(double lat, double lon, int nightOffset, qint64 nowMs)
{
    m_lat         = lat;
    m_lon         = lon;
    m_nightOffset = nightOffset;
    m_nowMs       = nowMs;
    if (m_catalog->ready())
        doCompute();
}

double PlannerService::sunAltitude(qint64 ms, double lat, double lon)
{
    const double jd     = julianDay(static_cast<double>(ms));
    const double days   = jd - 2451545.0;
    const double mean   = 280.460 + 0.9856474 * days;
    const double anom   = (357.528 + 0.9856003 * days) * kDeg2Rad;
    const double lambda = (mean + 1.915 * std::sin(anom) + 0.020 * std::sin(2.0 * anom)) * kDeg2Rad;
    const double tilt   = 23.439 * kDeg2Rad;
    const double raDeg  = std::atan2(std::cos(tilt) * std::sin(lambda), std::cos(lambda)) / kDeg2Rad;
    const double decDeg = std::asin(std::sin(tilt) * std::sin(lambda)) / kDeg2Rad;
    return altitudeOf(raDeg / 15.0, decDeg, lat, siderealDeg(jd, lon));
}

NightTimes PlannerService::nightTimes(double lat, double lon, qint64 nowMs, int nightOffset)
{
    const qint64 lonMs   = static_cast<qint64>(lon / 15.0 * 3600000.0);
    const qint64 localMs = nowMs + lonMs;
    const qint64 last    = (localMs / kDayMs) * kDayMs - lonMs;

    const auto at = [&](qint64 midnightMs) {
        NightTimes night;
        night.midnightMs = static_cast<double>(midnightMs);
        const Below set = sunBelow(kSunOnHorizon, lat, lon, midnightMs);
        if (!set.ever) return night;
        night.dark      = true;
        night.sunsetMs  = night.duskMs = set.fromMs;
        night.sunriseMs = night.dawnMs = set.untilMs;
        const Below dusk = sunBelow(kDuskSunAlt, lat, lon, midnightMs);
        night.twilight = !dusk.ever;
        if (dusk.ever) {
            night.duskMs = dusk.fromMs;
            night.dawnMs = dusk.untilMs;
        }
        return night;
    };

    qint64 tonight = last + kDayMs;
    if (nowMs - last < kDayMs / 2) {
        const NightTimes current = at(last);
        if (current.dark && nowMs < current.dawnMs)
            tonight = last;
    }
    return at(tonight + nightOffset * kDayMs);
}

NightTimes PlannerService::nightFor(double lat, double lon, int nightOffset) const
{
    return nightTimes(lat, lon, QDateTime::currentMSecsSinceEpoch(), nightOffset);
}

void PlannerService::setViewFilter(const QVariantList &sectors, double minAltDeg, bool enabled)
{
    m_viewFilter = enabled;
    m_viewMinAlt = minAltDeg;
    if (sectors.size() == 8) {
        for (int i = 0; i < 8; ++i)
            m_viewSectors[i] = sectors.at(i).toBool();
    }
    if (m_catalog->ready() && (m_lat != 0.0 || m_lon != 0.0))
        doCompute();
}

double PlannerService::toJD(double epochMs) const
{
    return julianDay(epochMs);
}

double PlannerService::lst(double jd, double lonDeg) const
{
    return siderealDeg(jd, lonDeg);
}

double PlannerService::altitudeDeg(double raH, double decDeg, double latDeg, double lstDeg) const
{
    return altitudeOf(raH, decDeg, latDeg, lstDeg);
}

double PlannerService::azimuthDeg(double raH, double decDeg, double latDeg, double lstDeg) const
{
    const double haDeg      = std::fmod(std::fmod(lstDeg - raH * 15.0, 360.0) + 360.0, 360.0);
    const double haRad      = haDeg  * kDeg2Rad;
    const double decRad     = decDeg * kDeg2Rad;
    const double latRad     = latDeg * kDeg2Rad;
    const double azSouthRad = std::atan2(std::sin(haRad) * std::cos(decRad),
                                         std::cos(haRad) * std::sin(latRad) * std::cos(decRad) - std::sin(decRad) * std::cos(latRad));
    return std::fmod(azSouthRad / kDeg2Rad + 540.0, 360.0);
}

void PlannerService::doCompute()
{
    const qint64 nowMs = m_nowMs > 0 ? m_nowMs : QDateTime::currentMSecsSinceEpoch();
    m_night = nightTimes(m_lat, m_lon, nowMs, m_nightOffset);

    struct Moment { double ms; double sinLst; double cosLst; double lstDeg; };
    QList<Moment> moments;
    if (m_night.dark) {
        const int steps = std::max(1, static_cast<int>(std::ceil((m_night.dawnMs - m_night.duskMs) / kStepMs)));
        for (int i = 0; i <= steps; ++i) {
            const double ms  = m_night.duskMs + (m_night.dawnMs - m_night.duskMs) * i / steps;
            const double deg = siderealDeg(julianDay(ms), m_lon);
            moments.append({ ms, std::sin(deg * kDeg2Rad), std::cos(deg * kDeg2Rad), deg });
        }
    }

    const double sinLat = std::sin(m_lat * kDeg2Rad);
    const double cosLat = std::cos(m_lat * kDeg2Rad);
    const double floorDeg = m_viewFilter ? std::max(kLowestAlt, m_viewMinAlt) : kLowestAlt;
    const double sinFloor = std::sin(floorDeg * kDeg2Rad);

    QList<PlannerEntry> results;
    results.reserve(moments.isEmpty() ? 0 : m_catalog->entries().size());

    for (const CatalogEntry &ce : m_catalog->entries()) {
        if (moments.isEmpty()) break;
        const double base  = sinLat * std::sin(ce.decDeg * kDeg2Rad);
        const double swing = cosLat * std::cos(ce.decDeg * kDeg2Rad);
        if (base + swing < sinFloor) continue;

        const double sinRa = std::sin(ce.raHours * 15.0 * kDeg2Rad);
        const double cosRa = std::cos(ce.raHours * 15.0 * kDeg2Rad);

        double best = -1.0, bestMs = 0.0, runBest = -1.0, runBestMs = 0.0;
        double runFrom = 0.0, longFrom = 0.0, longUntil = 0.0;
        double previous = 0.0;
        bool wasUp = false, wasHigh = false, always = true;

        const auto closeRun = [&](double untilMs) {
            if (bestMs == 0.0 || untilMs - runFrom > longUntil - longFrom) {
                longFrom = runFrom; longUntil = untilMs;
                best = runBest; bestMs = runBestMs;
            }
        };

        for (int i = 0; i < moments.size(); ++i) {
            const Moment &m = moments.at(i);
            const double sinAlt = base + swing * (m.cosLst * cosRa + m.sinLst * sinRa);
            const bool high = sinAlt >= sinFloor;
            bool up = high;
            if (up && m_viewFilter) {
                const int sector = static_cast<int>(std::lround(azimuthDeg(ce.raHours, ce.decDeg, m_lat, m.lstDeg) / 45.0)) % 8;
                up = m_viewSectors.value(sector, true);
            }
            const auto crossing = [&] {
                const Moment &before = moments.at(i - 1);
                return before.ms + (m.ms - before.ms) * (sinFloor - previous) / (sinAlt - previous);
            };
            if (up && !wasUp) { runFrom = i > 0 && !wasHigh ? crossing() : m.ms; runBest = -1.0; }
            if (!up && wasUp) closeRun(high ? moments.at(i - 1).ms : crossing());
            if (up && sinAlt > runBest) { runBest = sinAlt; runBestMs = m.ms; }
            always   = always && up;
            wasUp    = up;
            wasHigh  = high;
            previous = sinAlt;
        }
        if (wasUp) closeRun(moments.last().ms);
        if (bestMs == 0.0) continue;

        const double stepMs  = (m_night.dawnMs - m_night.duskMs) / std::max<qsizetype>(1, moments.size() - 1);
        const double raDeg   = ce.raHours * 15.0;
        const double shiftMs = std::remainder(raDeg - siderealDeg(julianDay(bestMs), m_lon), 360.0) / 360.98564737 * kDayMs;
        const double topMs   = bestMs + shiftMs;
        const int topSector  = m_lat >= ce.decDeg ? 4 : 0;
        if (std::abs(shiftMs) <= stepMs && topMs >= longFrom && topMs <= longUntil
            && (!m_viewFilter || m_viewSectors.value(topSector, true))) {
            bestMs = topMs;
            best   = base + swing;
        }

        PlannerEntry pe;
        pe.name          = ce.name;
        pe.commonName    = ce.commonName;
        pe.type          = ce.type;
        pe.constellation = ce.constellation;
        pe.mag           = ce.mag;
        pe.sizeArcmin    = ce.sizeArcmin;
        pe.raHours       = ce.raHours;
        pe.decDeg        = ce.decDeg;
        pe.altAtMidnight = altitudeDeg(ce.raHours, ce.decDeg, m_lat, lst(toJD(m_night.midnightMs), m_lon));
        pe.peakAlt       = std::asin(std::clamp(best, -1.0, 1.0)) / kDeg2Rad;
        pe.circumpolar   = base - swing >= sinFloor;
        pe.allNight      = always;
        pe.windowH       = (longUntil - longFrom) / 3600000.0;
        pe.fromMs        = longFrom;
        pe.untilMs       = longUntil;
        pe.bestMs        = bestMs;
        results.append(pe);
    }

    std::sort(results.begin(), results.end(),
              [](const PlannerEntry &a, const PlannerEntry &b) {
                  return a.peakAlt > b.peakAlt;
              });

    m_model->setEntries(results);
    emit nightChanged();
}
