#include "plannerservice.h"
#include "movingobjectsmodel.h"
#include "objectnames.h"
#include <QDateTime>
#include <QPointF>
#include <algorithm>
#include <cmath>

namespace {

constexpr double kDeg2Rad       = 3.14159265358979323846 / 180.0;
constexpr qint64 kDayMs         = Q_INT64_C(86400000);
constexpr qint64 kStepMs        = 5 * 60000;
constexpr double kLowestAlt     = 15.0;
constexpr double kSunOnHorizon  = -0.833;
constexpr double kDuskSunAlt    = -6.0;
constexpr double kDarkSunAlt    = -18.0;
constexpr double kCometSunAlt   = -12.0;
constexpr double kBrightSunAlt  = -5.0;
constexpr double kLowestMoving  = 10.0;
constexpr double kBending       = 34.0 / 60.0;
constexpr double kEarthRadiusAu = 6378.14 / 149597870.7;
constexpr qint64 kPathStepMs    = 3 * 60000;
constexpr double kNearMs        = 10 * 60000.0;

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

double azimuthOf(double raH, double decDeg, double latDeg, double lstDeg)
{
    const double haRad      = wrap360(lstDeg - raH * 15.0) * kDeg2Rad;
    const double decRad     = decDeg * kDeg2Rad;
    const double latRad     = latDeg * kDeg2Rad;
    const double azSouthRad = std::atan2(std::sin(haRad) * std::cos(decRad),
                                         std::cos(haRad) * std::sin(latRad) * std::cos(decRad) - std::sin(decRad) * std::cos(latRad));
    return std::fmod(azSouthRad / kDeg2Rad + 540.0, 360.0);
}

using SolarSystem::Spot;

bool moves(const PlannerEntry &object)
{
    return object.orbit || object.type == QLatin1String("Moon") || object.type == QLatin1String("Planet");
}

Spot spotOf(const PlannerEntry &object, double jd)
{
    if (object.orbit) return SolarSystem::comet(*object.orbit, jd);
    if (object.type == QLatin1String("Moon")) return SolarSystem::moon(jd);
    if (object.type == QLatin1String("Planet"))
        if (const auto spot = SolarSystem::planet(object.name, jd)) return *spot;
    Spot still;
    still.raHours = object.raHours;
    still.decDeg = object.decDeg;
    still.mag = object.mag;
    still.sizeArcmin = object.sizeArcmin;
    return still;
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

Below usableTime(const PlannerEntry &object, const NightTimes &night, double lat, double lon)
{
    const qint64 midnightMs = static_cast<qint64>(night.midnightMs);
    if (object.orbit)
        if (const Below deep = sunBelow(kCometSunAlt, lat, lon, midnightMs); deep.ever) return deep;
    if (moves(object))
        if (const Below dusk = sunBelow(kBrightSunAlt, lat, lon, midnightMs); dusk.ever) return dusk;
    return { night.dark, night.duskMs, night.dawnMs };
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

PlannerEntry PlannerService::factsFor(const PlannerEntry &object, bool onlyView) const
{
    struct Place { double ms; double alt; bool up; };
    const double lowest = moves(object) ? kLowestMoving : kLowestAlt;
    const double floorDeg = onlyView ? std::max(lowest, m_viewMinAlt) : lowest;
    const auto at = [&](double ms) {
        const double jd = julianDay(ms), lst = siderealDeg(jd, m_lon);
        const Spot spot = spotOf(object, jd);
        const double alt = altitudeOf(spot.raHours, spot.decDeg, m_lat, lst);
        const int sector = static_cast<int>(std::lround(azimuthOf(spot.raHours, spot.decDeg, m_lat, lst) / 45.0)) % 8;
        return Place { ms, alt, alt >= floorDeg && (!onlyView || m_viewSectors.value(sector, true)) };
    };
    const auto edge = [&](double outside, double inside) {
        while (std::abs(inside - outside) > 500.0) {
            const double middle = (inside + outside) / 2.0;
            (at(middle).up ? inside : outside) = middle;
        }
        return inside;
    };

    PlannerEntry facts = object;
    facts.fromMs = facts.untilMs = facts.bestMs = facts.peakAlt = facts.windowH = 0.0;
    facts.allNight = false;
    facts.circumpolar = false;

    const Below usable = usableTime(object, m_night, m_lat, m_lon);
    if (usable.ever) {
        const int steps = std::max(1, static_cast<int>(std::ceil((usable.untilMs - usable.fromMs) / kStepMs)));
        const double stepMs = (usable.untilMs - usable.fromMs) / steps;
        Place before { 0.0, 0.0, false }, top { 0.0, 0.0, false };
        double from = 0.0;
        const auto closeRun = [&](double until) {
            if (facts.bestMs > 0.0 && until - from <= facts.untilMs - facts.fromMs) return;
            double low = std::max(from, top.ms - stepMs), high = std::min(until, top.ms + stepMs);
            while (high - low > 1000.0) {
                const double third = (high - low) / 3.0;
                if (at(low + third).alt < at(high - third).alt) low += third;
                else high -= third;
            }
            const Place finest = at((low + high) / 2.0);
            if (finest.up && finest.alt > top.alt) top = finest;
            facts.fromMs = from;
            facts.untilMs = until;
            facts.bestMs = top.ms;
            facts.peakAlt = top.alt;
        };
        for (int i = 0; i <= steps; ++i) {
            const Place here = at(usable.fromMs + stepMs * i);
            if (here.up && !before.up) {
                from = i > 0 ? edge(before.ms, here.ms) : here.ms;
                top = here;
            }
            if (here.up && here.alt > top.alt) top = here;
            if (!here.up && before.up) closeRun(edge(here.ms, before.ms));
            before = here;
        }
        if (before.up) closeRun(before.ms);
        facts.windowH = (facts.untilMs - facts.fromMs) / 3600000.0;
        facts.allNight = facts.bestMs > 0.0 && facts.untilMs - facts.fromMs >= usable.untilMs - usable.fromMs - 1000.0;
    }

    const Spot spot = spotOf(object, julianDay(facts.bestMs > 0.0 ? facts.bestMs : m_night.midnightMs));
    facts.raHours = spot.raHours;
    facts.decDeg = spot.decDeg;
    facts.mag = spot.mag;
    facts.sizeArcmin = spot.sizeArcmin;
    facts.altAtMidnight = at(m_night.midnightMs).alt;
    return facts;
}

PlannerEntry PlannerService::entryFor(const PlannerEntry &object) const
{
    if (object.name.isEmpty() || m_night.midnightMs == 0.0) return object;
    if (!moves(object))
        if (const PlannerEntry listed = m_model->find(object.name); !listed.name.isEmpty()) return listed;
    return factsFor(object, m_viewFilter);
}

PlannerEntry PlannerService::entryNamed(const QString &name) const
{
    if (const PlannerEntry listed = m_model->find(name); !listed.name.isEmpty()) return listed;
    PlannerEntry entry;
    if (name == QLatin1String("Moon") || SolarSystem::planets().contains(name)) {
        entry.name = entry.commonName = name;
        entry.type = name == QLatin1String("Moon") ? name : QStringLiteral("Planet");
        return entryFor(entry);
    }
    if (m_catalog) {
        for (const CatalogEntry &ce : m_catalog->entries()) {
            if (ce.name != name) continue;
            entry.name          = ce.name;
            entry.commonName    = ce.commonName;
            entry.type          = ce.type;
            entry.constellation = ce.constellation;
            entry.mag           = ce.mag;
            entry.sizeArcmin    = ce.sizeArcmin;
            entry.raHours       = ce.raHours;
            entry.decDeg        = ce.decDeg;
            return entryFor(entry);
        }
    }
    for (const SolarSystem::Comet &comet : MovingObjectsModel::keptComets()) {
        if (comet.name != name) continue;
        entry.name  = name;
        entry.type  = QStringLiteral("Comet");
        entry.orbit = std::make_shared<const SolarSystem::Comet>(comet);
        return entryFor(entry);
    }
    return entry;
}

QString PlannerService::whyNotUp(const PlannerEntry &object) const
{
    if (object.name.isEmpty() || object.bestMs > 0.0 || m_night.midnightMs == 0.0) return {};
    if (!m_night.dark) return QStringLiteral("bright");
    return m_viewFilter && factsFor(object, false).bestMs > 0.0 ? QStringLiteral("view") : QStringLiteral("low");
}

QPointF PlannerService::placeAt(const PlannerEntry &object, double ms) const
{
    const Spot spot = spotOf(object, julianDay(ms));
    return { spot.raHours, spot.decDeg };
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

SkyPath PlannerService::skyPathFor(const PlannerEntry &object, double lat, double lon, const QVariantList &sectors, int nightOffset) const
{
    return skyPath(object, lat, lon, sectors, QDateTime::currentMSecsSinceEpoch(), nightOffset);
}

SkyPath PlannerService::skyPath(const PlannerEntry &object, double lat, double lon, const QVariantList &sectors, qint64 nowMs, int nightOffset)
{
    struct Place { double ms; double alt; double az; double over; };
    const auto at = [&](double ms) {
        const double jd = julianDay(ms);
        const Spot spot = spotOf(object, jd);
        const double raHours = spot.raHours, decDeg = spot.decDeg;
        double rim = -kBending;
        if (object.type == QLatin1String("Moon"))
            rim += std::asin(kEarthRadiusAu / spot.earthAu) / kDeg2Rad - spot.sizeArcmin / 120.0;
        const double lst = siderealDeg(jd, lon);
        const double alt = altitudeOf(raHours, decDeg, lat, lst);
        return Place { ms, alt, azimuthOf(raHours, decDeg, lat, lst), alt - rim };
    };
    const auto open = [&](const Place &p) {
        return sectors.size() != 8 || sectors.at(static_cast<int>(std::lround(p.az / 45.0)) % 8).toBool();
    };
    const auto sample = [&](double fromMs, double untilMs) {
        QList<Place> places;
        const int steps = std::max(1, static_cast<int>(std::ceil((untilMs - fromMs) / kPathStepMs)));
        for (int i = 0; i <= steps; ++i) places << at(fromMs + (untilMs - fromMs) * i / steps);
        return places;
    };
    const auto extreme = [&](double fromMs, double untilMs, int sign) {
        while (untilMs - fromMs > 1000.0) {
            const double third = (untilMs - fromMs) / 3.0;
            if (sign * at(fromMs + third).alt < sign * at(untilMs - third).alt) fromMs += third;
            else untilMs -= third;
        }
        return at((fromMs + untilMs) / 2.0);
    };
    const auto drawn = [](const QList<Place> &places) {
        QVariantList points;
        for (const Place &p : places) points << QPointF(p.az, p.over >= 0.0 ? std::max(0.0, p.alt) : p.alt);
        return points;
    };

    SkyPath path;
    path.night = nightTimes(lat, lon, nowMs, nightOffset);
    const NightTimes &night = path.night;
    const QList<Place> day = sample(night.midnightMs - kDayMs / 2, night.midnightMs + kDayMs / 2);
    path.neverSets = std::all_of(day.cbegin(), day.cend(), [](const Place &p) { return p.over >= 0.0; });
    path.wholeDay = drawn(day);
    if (!night.dark) return path;

    const Below deep = sunBelow(kDarkSunAlt, lat, lon, static_cast<qint64>(night.midnightMs));
    path.fullyDark = deep.ever;
    path.darkFromMs = deep.fromMs;
    path.darkUntilMs = deep.untilMs;
    path.darkAllDay = deep.ever && deep.untilMs - deep.fromMs >= kDayMs - 1000;

    QList<Place> places = sample(night.sunsetMs, night.sunriseMs);
    for (qsizetype i = places.size() - 2; i > 0; --i) {
        const double before = places.at(i - 1).alt, here = places.at(i).alt, after = places.at(i + 1).alt;
        const int sign = here >= before && here >= after ? 1 : here <= before && here <= after ? -1 : 0;
        if (sign != 0 && std::abs(places.at(i).over) < 1.0)
            places[i] = extreme(places.at(i - 1).ms, places.at(i + 1).ms, sign);
    }
    for (qsizetype i = 1; i < places.size(); ++i) {
        const bool rises = places.at(i).over >= 0.0;
        if (rises == (places.at(i - 1).over >= 0.0)) continue;
        double &when = rises ? path.riseMs : path.setMs;
        if (when > 0.0) continue;
        double below = places.at(i - 1).ms, above = places.at(i).ms;
        if (!rises) std::swap(below, above);
        while (std::abs(above - below) > 500.0) {
            const double middle = (above + below) / 2.0;
            (at(middle).over >= 0.0 ? above : below) = middle;
        }
        when = above;
    }

    double east = 0.0, north = 0.0;
    path.upAllNight = true;
    for (const Place &p : std::as_const(places)) {
        const bool up = p.over >= 0.0, seen = up && open(p);
        const bool dark = path.fullyDark && p.ms >= path.darkFromMs && p.ms <= path.darkUntilMs;
        path.up |= up;
        path.upAllNight &= up;
        path.upInDark |= up && dark;
        path.inView |= seen;
        path.inViewInDark |= seen && dark;
        if (!seen) continue;
        east += std::sin(p.az * kDeg2Rad);
        north += std::cos(p.az * kDeg2Rad);
    }
    if (path.fullyDark) {
        for (const double edge : { path.darkFromMs, path.darkUntilMs }) {
            const Place p = at(edge);
            path.upInDark |= p.over >= 0.0;
            path.inViewInDark |= p.over >= 0.0 && open(p);
        }
    }
    if (path.inView) path.middleAz = wrap360(std::atan2(east, north) / kDeg2Rad);

    const auto highest = [&](double fromMs, double untilMs) {
        const QList<Place> span = sample(fromMs, untilMs);
        qsizetype best = -1;
        for (qsizetype i = 0; i < span.size(); ++i)
            if (span.at(i).over >= 0.0 && open(span.at(i)) && (best < 0 || span.at(i).alt > span.at(best).alt)) best = i;
        if (best < 0) return Place { 0.0, 0.0, 0.0, 0.0 };
        const Place &edgeBefore = span.at(std::max<qsizetype>(0, best - 1)), &edgeAfter = span.at(std::min(span.size() - 1, best + 1));
        const Place top = extreme(edgeBefore.ms, edgeAfter.ms, 1);
        return top.alt > span.at(best).alt && open(top) ? top : span.at(best);
    };
    const Below usable = usableTime(object, night, lat, lon);
    Place best = highest(usable.fromMs, usable.untilMs);
    if (best.ms == 0.0) best = highest(night.sunsetMs, night.sunriseMs);
    path.bestMs = best.ms;

    const auto mark = [&](const char *kind, double ms) {
        if (ms <= 0.0) return;
        const Place p = at(ms);
        if (p.over < -0.05 || !open(p)) return;
        path.marks << QVariantMap { { QStringLiteral("kind"), QString::fromLatin1(kind) }, { QStringLiteral("ms"), ms },
                                    { QStringLiteral("alt"), std::max(0.0, p.alt) }, { QStringLiteral("az"), p.az } };
    };
    mark("best", path.bestMs);
    if (path.fullyDark && !path.darkAllDay) {
        mark("dark", path.darkFromMs);
        mark("light", path.darkUntilMs);
    }
    mark("rise", path.riseMs);
    mark("set", path.setMs);
    if (!night.twilight && night.dawnMs - night.duskMs < kDayMs - 1000) {
        if (std::abs(night.duskMs - path.bestMs) > kNearMs) mark("dusk", night.duskMs);
        if (std::abs(night.dawnMs - path.bestMs) > kNearMs) mark("dawn", night.dawnMs);
    }

    if (path.fullyDark) {
        if (path.darkFromMs > night.sunsetMs) path.evening = drawn(sample(night.sunsetMs, path.darkFromMs));
        path.dark = drawn(sample(path.darkFromMs, path.darkUntilMs));
        if (path.darkUntilMs < night.sunriseMs) path.morning = drawn(sample(path.darkUntilMs, night.sunriseMs));
    } else {
        path.evening = drawn(sample(night.sunsetMs, night.sunriseMs));
    }
    return path;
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
    return azimuthOf(raH, decDeg, latDeg, lstDeg);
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
