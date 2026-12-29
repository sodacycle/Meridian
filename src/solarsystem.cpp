#include "solarsystem.h"
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace SolarSystem {
namespace {

constexpr double kRad = 3.14159265358979323846 / 180.0;
constexpr double kTilt = 23.43928 * kRad;
constexpr double kPull = 0.01720209895;
constexpr double kLightDays = 0.0057755183;

struct Point { double x = 0, y = 0, z = 0; };

Point operator-(const Point &a, const Point &b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
double length(const Point &p) { return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z); }

struct Orbit {
    const char *name;
    double a, e, i, l, peri, node;
    double da, de, di, dl, dperi, dnode;
    double sizeAt1Au;
};

constexpr Orbit kOrbits[] = {
    { "Mercury", 0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593,
      0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081, 6.74 },
    { "Venus", 0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255,
      0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418, 16.92 },
    { "Mars", 1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891,
      0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343, 9.36 },
    { "Jupiter", 5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909,
      -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106, 196.94 },
    { "Saturn", 9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448,
      -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794, 165.6 },
    { "Uranus", 19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503,
      -0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589, 65.8 },
    { "Neptune", 30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574,
      0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664, 62.2 },
};

constexpr Orbit kEarth = { "Earth", 1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0,
                           0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0, 0.0 };

Point turned(double x, double y, double argument, double node, double tilt)
{
    const double cw = std::cos(argument), sw = std::sin(argument), cn = std::cos(node), sn = std::sin(node), ci = std::cos(tilt), si = std::sin(tilt);
    return { (cw * cn - sw * sn * ci) * x + (-sw * cn - cw * sn * ci) * y,
             (cw * sn + sw * cn * ci) * x + (-sw * sn + cw * cn * ci) * y,
             sw * si * x + cw * si * y };
}

Point place(const Orbit &o, double jd)
{
    const double t = (jd - 2451545.0) / 36525.0;
    const double a = o.a + o.da * t, e = o.e + o.de * t;
    const double peri = o.peri + o.dperi * t, node = o.node + o.dnode * t;
    const double mean = std::remainder(o.l + o.dl * t - peri, 360.0) * kRad;
    double angle = mean + e * std::sin(mean);
    for (int i = 0; i < 12; ++i) angle -= (angle - e * std::sin(angle) - mean) / (1 - e * std::cos(angle));
    return turned(a * (std::cos(angle) - e), a * std::sqrt(1 - e * e) * std::sin(angle), (peri - node) * kRad, node * kRad, (o.i + o.di * t) * kRad);
}

void stumpff(double z, double &c, double &s)
{
    if (z > 1e-4) {
        const double r = std::sqrt(z);
        c = (1 - std::cos(r)) / z;
        s = (r - std::sin(r)) / (r * z);
    } else if (z < -1e-4) {
        const double r = std::sqrt(-z);
        c = (std::cosh(r) - 1) / -z;
        s = (std::sinh(r) - r) / (r * -z);
    } else {
        c = 0.5 - z / 24 + z * z / 720;
        s = 1.0 / 6 - z / 120 + z * z / 5040;
    }
}

Point place(const Comet &o, double jd)
{
    const double alpha = (1 - o.e) / o.q;
    double days = jd - o.perihelionJd;
    if (alpha > 0) days = std::remainder(days, 2 * 180 * kRad / (kPull * std::pow(alpha, 1.5)));
    const double wanted = kPull * std::abs(days);
    double c = 0.5, s = 1.0 / 6;
    const auto passed = [&](double x) {
        stumpff(alpha * x * x, c, s);
        return o.q * x + o.e * x * x * x * s;
    };
    double low = 0, high = 1;
    while (passed(high) < wanted && high < 1e4) high *= 1.6;
    for (int i = 0; i < 80; ++i) {
        const double middle = (low + high) / 2;
        (passed(middle) < wanted ? low : high) = middle;
    }
    const double x = (low + high) / 2, z = alpha * x * x;
    stumpff(z, c, s);
    const double along = o.q - x * x * c;
    const double across = std::sqrt(o.q * (1 + o.e)) * x * (1 - z * s);
    return turned(along, days < 0 ? -across : across, o.argument * kRad, o.node * kRad, o.tilt * kRad);
}

template <typename Body>
Spot seen(const Body &body, double jd, double &phase)
{
    const Point earth = place(kEarth, jd);
    Point there = place(body, jd);
    Point way = there - earth;
    for (int i = 0; i < 2; ++i) {
        there = place(body, jd - length(way) * kLightDays);
        way = there - earth;
    }
    Spot spot;
    spot.sunAu = length(there);
    spot.earthAu = length(way);
    const double y = way.y * std::cos(kTilt) - way.z * std::sin(kTilt), z = way.y * std::sin(kTilt) + way.z * std::cos(kTilt);
    spot.raHours = std::fmod(std::atan2(y, way.x) / kRad / 15 + 24, 24);
    spot.decDeg = std::atan2(z, std::hypot(way.x, y)) / kRad;
    const double base = length(earth);
    phase = std::acos(std::clamp((spot.sunAu * spot.sunAu + spot.earthAu * spot.earthAu - base * base) / (2 * spot.sunAu * spot.earthAu), -1.0, 1.0)) / kRad;
    spot.litPercent = (1 + std::cos(phase * kRad)) * 50;
    return spot;
}

double brightness(const QString &name, double distance, double f)
{
    if (name == QLatin1String("Mercury")) return -0.36 + distance + 0.027 * f + 2.2e-13 * std::pow(f, 6);
    if (name == QLatin1String("Venus"))   return -4.34 + distance + 0.013 * f + 4.2e-7 * f * f * f;
    if (name == QLatin1String("Mars"))    return -1.51 + distance + 0.016 * f;
    if (name == QLatin1String("Jupiter")) return -9.25 + distance + 0.014 * f;
    if (name == QLatin1String("Saturn"))  return -9.0 + distance + 0.044 * f;
    if (name == QLatin1String("Uranus"))  return -7.15 + distance + 0.001 * f;
    return -6.90 + distance + 0.001 * f;
}

}

double julianDay(int year, int month, double day)
{
    if (month <= 2) { --year; month += 12; }
    const int century = year / 100;
    return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + 2 - century + century / 4 - 1524.5;
}

QStringList planets()
{
    QStringList names;
    for (const Orbit &orbit : kOrbits) names << QString::fromLatin1(orbit.name);
    return names;
}

std::optional<Spot> planet(const QString &name, double jd)
{
    for (const Orbit &orbit : kOrbits) {
        if (name != QLatin1String(orbit.name)) continue;
        double phase = 0;
        Spot spot = seen(orbit, jd, phase);
        spot.mag = brightness(name, 5 * std::log10(spot.sunAu * spot.earthAu), phase);
        spot.sizeArcmin = orbit.sizeAt1Au / spot.earthAu / 60;
        return spot;
    }
    return std::nullopt;
}

Spot moon(double jd)
{
    const double d = jd - 2451543.5;
    const double node = (125.1228 - 0.0529538083 * d) * kRad, tilt = 5.1454 * kRad;
    const double argument = 318.0634 + 0.1643573223 * d, mean = 115.3654 + 13.0649929509 * d, e = 0.0549;
    const double sunMean = 356.0470 + 0.9856002585 * d, sunPeri = 282.9404 + 4.70935e-5 * d;
    const double mm = std::remainder(mean, 360.0) * kRad;
    double angle = mm + e * std::sin(mm);
    for (int i = 0; i < 8; ++i) angle -= (angle - e * std::sin(angle) - mm) / (1 - e * std::cos(angle));
    const Point p = turned(60.2666 * (std::cos(angle) - e), 60.2666 * std::sqrt(1 - e * e) * std::sin(angle), argument * kRad, node, tilt);
    const double ms = sunMean * kRad, ls = (sunMean + sunPeri) * kRad, lm = (mean + argument) * kRad + node;
    const double apart = lm - ls, f = lm - node;
    const double lon = std::atan2(p.y, p.x) / kRad
        - 1.274 * std::sin(mm - 2 * apart) + 0.658 * std::sin(2 * apart) - 0.186 * std::sin(ms) - 0.059 * std::sin(2 * mm - 2 * apart)
        - 0.057 * std::sin(mm - 2 * apart + ms) + 0.053 * std::sin(mm + 2 * apart) + 0.046 * std::sin(2 * apart - ms) + 0.041 * std::sin(mm - ms)
        - 0.035 * std::sin(apart) - 0.031 * std::sin(mm + ms) - 0.015 * std::sin(2 * f - 2 * apart) + 0.011 * std::sin(mm - 4 * apart);
    const double lat = std::atan2(p.z, std::hypot(p.x, p.y)) / kRad
        - 0.173 * std::sin(f - 2 * apart) - 0.055 * std::sin(mm - f - 2 * apart) - 0.046 * std::sin(mm + f - 2 * apart)
        + 0.033 * std::sin(f + 2 * apart) + 0.017 * std::sin(2 * mm + f);
    const double radii = length(p) - 0.58 * std::cos(mm - 2 * apart) - 0.46 * std::cos(2 * apart);

    const double lon2000 = lon - 3.82394e-5 * (jd - 2451545.0);
    Spot spot;
    const double x = std::cos(lon2000 * kRad) * std::cos(lat * kRad), y = std::sin(lon2000 * kRad) * std::cos(lat * kRad), z = std::sin(lat * kRad);
    spot.raHours = std::fmod(std::atan2(y * std::cos(kTilt) - z * std::sin(kTilt), x) / kRad / 15 + 24, 24);
    spot.decDeg = std::asin(y * std::sin(kTilt) + z * std::cos(kTilt)) / kRad;
    const double sunLon = ls + (1.915 * std::sin(ms) + 0.020 * std::sin(2 * ms)) * kRad;
    const double gap = std::acos(std::clamp(std::cos(lat * kRad) * std::cos(lon * kRad - sunLon), -1.0, 1.0)) / kRad;
    const double phase = 180 - gap;
    spot.litPercent = (1 + std::cos(phase * kRad)) * 50;
    spot.earthAu = radii * 6378.14 / 149597870.7;
    spot.sunAu = 1;
    spot.sizeArcmin = 2 * 1737.4 / (radii * 6378.14) / kRad * 60;
    spot.mag = -12.73 + 0.026 * std::abs(phase) + 4e-9 * std::pow(phase, 4);
    return spot;
}

Spot comet(const Comet &one, double jd)
{
    double phase = 0;
    Spot spot = seen(one, jd, phase);
    spot.mag = one.h + 5 * std::log10(spot.earthAu) + 2.5 * one.slope * std::log10(spot.sunAu);
    return spot;
}

std::optional<Comet> readComet(const QString &line)
{
    if (line.size() < 104) return std::nullopt;
    bool ok[10] {};
    const auto number = [&](int which, int from, int count) {
        const double value = QStringView(line).mid(from, count).trimmed().toDouble(&ok[which]);
        ok[which] = ok[which] && std::isfinite(value);
        return value;
    };
    Comet one;
    one.name = line.mid(102, 56).trimmed();
    const double year = number(0, 14, 4), month = number(1, 19, 2);
    const double day = number(2, 22, 7);
    one.q = number(3, 30, 9);
    one.e = number(4, 41, 8);
    one.argument = number(5, 51, 8);
    one.node = number(6, 61, 8);
    one.tilt = number(7, 71, 8);
    one.h = number(8, 91, 4);
    one.slope = number(9, 96, 4);
    if (!std::all_of(std::begin(ok), std::end(ok), [](bool good) { return good; })) return std::nullopt;
    if (one.name.isEmpty() || !(year > -5000 && year < 10000) || !(month >= 1 && month <= 12) || std::abs(day) > 1000 || !(one.q > 0) || !(one.e >= 0) || one.e > 20) return std::nullopt;
    one.perihelionJd = julianDay(int(year), int(month), day);
    return one;
}

QList<Comet> readComets(const QByteArray &file)
{
    QList<Comet> all;
    for (const QByteArray &line : file.split('\n'))
        if (const auto one = readComet(QString::fromUtf8(line))) all << *one;
    return all;
}

}
