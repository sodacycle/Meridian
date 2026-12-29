#include "skyplacement.h"
#include "fitspixelreader.h"
#include "fitsscanner.h"

#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace SkyPlacement {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180.0;

bool number(const QHash<QString, QVariant> &header, const QStringList &keys, double &out)
{
    bool ok = false;
    const double value = FitsScanner::anyField(header, keys, "").trimmed().toDouble(&ok);
    if (ok) out = value;
    return ok;
}

bool angle(const QString &text, bool hours, double &degrees)
{
    const QString value = text.trimmed();
    bool ok = false;
    const double plain = value.toDouble(&ok);
    if (ok) { degrees = plain; return true; }
    static const QRegularExpression gap(QStringLiteral("[:\\shdms°'\"]+"));
    const QStringList parts = value.split(gap, Qt::SkipEmptyParts);
    if (parts.size() < 2) return false;
    double total = 0.0, unit = 1.0;
    for (const QString &part : parts.mid(0, 3)) {
        const double piece = part.toDouble(&ok);
        if (!ok) return false;
        total += std::abs(piece) / unit;
        unit *= 60.0;
    }
    if (value.startsWith('-')) total = -total;
    degrees = hours ? total * 15.0 : total;
    return true;
}

void toSky(const Pointing &p, double x, double y, double &ra, double &dec)
{
    const double dx = x - p.x, dy = y - p.y;
    const double xi  = (p.cd[0][0] * dx + p.cd[0][1] * dy) * kRad;
    const double eta = (p.cd[1][0] * dx + p.cd[1][1] * dy) * kRad;
    const double sd = std::sin(p.dec * kRad), cd = std::cos(p.dec * kRad);
    const double below = cd - eta * sd;
    ra  = p.ra + std::atan2(xi, below) / kRad;
    dec = std::atan2(sd + eta * cd, std::hypot(xi, below)) / kRad;
}

bool toPlane(const Pointing &p, double ra, double dec, double &xi, double &eta)
{
    const double da = (ra - p.ra) * kRad;
    const double sd = std::sin(dec * kRad), cd = std::cos(dec * kRad);
    const double s0 = std::sin(p.dec * kRad), c0 = std::cos(p.dec * kRad);
    const double along = sd * s0 + cd * c0 * std::cos(da);
    if (along < 0.2) return false;
    xi  = cd * std::sin(da) / along / kRad;
    eta = (sd * c0 - cd * s0 * std::cos(da)) / along / kRad;
    return true;
}

bool toPixel(const Pointing &p, double ra, double dec, double &x, double &y)
{
    double xi, eta;
    if (!toPlane(p, ra, dec, xi, eta)) return false;
    const double det = p.cd[0][0] * p.cd[1][1] - p.cd[0][1] * p.cd[1][0];
    if (std::abs(det) < 1e-18) return false;
    x = p.x + ( p.cd[1][1] * xi - p.cd[0][1] * eta) / det;
    y = p.y + (-p.cd[1][0] * xi + p.cd[0][0] * eta) / det;
    return true;
}

bool fitPlane(const std::vector<double> &u, const std::vector<double> &v, const std::vector<double> &w, double out[3])
{
    double m[3][4] = {};
    for (size_t i = 0; i < u.size(); ++i) {
        const double row[3] = { u[i], v[i], 1.0 };
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) m[r][c] += row[r] * row[c];
            m[r][3] += row[r] * w[i];
        }
    }
    for (int col = 0; col < 3; ++col) {
        int best = col;
        for (int r = col + 1; r < 3; ++r) if (std::abs(m[r][col]) > std::abs(m[best][col])) best = r;
        if (std::abs(m[best][col]) < 1e-9) return false;
        for (int c = 0; c < 4; ++c) std::swap(m[col][c], m[best][c]);
        for (int r = 0; r < 3; ++r) {
            if (r == col) continue;
            const double f = m[r][col] / m[col][col];
            for (int c = col; c < 4; ++c) m[r][c] -= f * m[col][c];
        }
    }
    for (int i = 0; i < 3; ++i) out[i] = m[i][3] / m[i][i];
    return true;
}

}

Pointing read(const QHash<QString, QVariant> &header, int width, int height)
{
    Pointing p;
    double full = 0.0;
    if (!number(header, {"NAXIS1"}, full) || full <= 0 || width <= 0) return p;
    const double shrink = full / width;

    double crval1, crval2, crpix1, crpix2;
    if (number(header, {"CRVAL1"}, crval1) && number(header, {"CRVAL2"}, crval2)
            && number(header, {"CRPIX1"}, crpix1) && number(header, {"CRPIX2"}, crpix2)) {
        double cd[2][2] = {};
        bool known = number(header, {"CD1_1"}, cd[0][0]) && number(header, {"CD2_2"}, cd[1][1]);
        if (known) {
            number(header, {"CD1_2"}, cd[0][1]);
            number(header, {"CD2_1"}, cd[1][0]);
        } else {
            double d1, d2, pc[2][2] = { { 1.0, 0.0 }, { 0.0, 1.0 } }, turnBy = 0.0;
            if (number(header, {"CDELT1"}, d1) && number(header, {"CDELT2"}, d2) && d1 != 0.0 && d2 != 0.0) {
                known = true;
                if (number(header, {"PC1_1"}, pc[0][0])) {
                    number(header, {"PC1_2"}, pc[0][1]);
                    number(header, {"PC2_1"}, pc[1][0]);
                    number(header, {"PC2_2"}, pc[1][1]);
                    cd[0][0] = d1 * pc[0][0]; cd[0][1] = d1 * pc[0][1];
                    cd[1][0] = d2 * pc[1][0]; cd[1][1] = d2 * pc[1][1];
                } else {
                    number(header, {"CROTA2"}, turnBy);
                    const double s = std::sin(turnBy * kRad), c = std::cos(turnBy * kRad);
                    cd[0][0] = d1 * c; cd[0][1] = -d2 * s;
                    cd[1][0] = d1 * s; cd[1][1] = d2 * c;
                }
            }
        }
        if (known && std::abs(cd[0][0] * cd[1][1] - cd[0][1] * cd[1][0]) > 1e-18) {
            p.ra = crval1;
            p.dec = crval2;
            p.x = (crpix1 - 0.5) / shrink - 0.5;
            p.y = (crpix2 - 0.5) / shrink - 0.5;
            for (int r = 0; r < 2; ++r) for (int c = 0; c < 2; ++c) p.cd[r][c] = cd[r][c] * shrink;
            p.ok = p.rotationKnown = true;
            return p;
        }
    }

    const bool centred = (angle(FitsScanner::anyField(header, {"RA"}, ""), true, p.ra)
                              && angle(FitsScanner::anyField(header, {"DEC"}, ""), false, p.dec))
                      || (angle(FitsScanner::anyField(header, {"OBJCTRA"}, ""), true, p.ra)
                              && angle(FitsScanner::anyField(header, {"OBJCTDEC"}, ""), false, p.dec));
    double focal = 0.0, pixel = 0.0;
    if (!centred || !number(header, {"FOCALLEN", "FOCAL"}, focal) || focal <= 0
            || !number(header, {"XPIXSZ", "PIXSIZE1"}, pixel) || pixel <= 0)
        return p;
    const double scale = pixel / 1000.0 / focal / kRad * shrink;
    const bool topDown = FitsScanner::anyField(header, {"ROWORDER"}, "").contains(QLatin1String("TOP"), Qt::CaseInsensitive);
    p.x = (width - 1.0) / 2.0;
    p.y = (height - 1.0) / 2.0;
    p.cd[0][0] = -scale;
    p.cd[1][1] = topDown ? -scale : scale;
    p.ok = true;
    return p;
}

bool topRowFirst(const QHash<QString, QVariant> &header)
{
    const auto says = [&header](const QStringList &fields, const char *word) {
        return std::any_of(fields.begin(), fields.end(), [&](const QString &field) {
            return FitsScanner::anyField(header, { field }, "").contains(QLatin1String(word), Qt::CaseInsensitive);
        });
    };
    if (says({ "ROWORDER" }, "TOP")) return true;
    if (says({ "ROWORDER" }, "BOTTOM")) return false;

    double width = 0.0, height = 0.0;
    number(header, { "NAXIS1" }, width);
    number(header, { "NAXIS2" }, height);
    if (const Pointing sky = read(header, FitsPixelReader::whole(width), FitsPixelReader::whole(height)); sky.ok && sky.rotationKnown)
        return sky.cd[0][0] * sky.cd[1][1] - sky.cd[0][1] * sky.cd[1][0] > 0.0;

    if (says({ "PROGRAM", "CREATOR" }, "Siril")) return false;
    if (says({ "INSTRUME", "TELESCOP", "CREATOR" }, "Seestar")) return true;
    return says({ "CREATOR" }, "Meridian") && FitsScanner::anyField(header, { "INSTRUME", "TELESCOP" }, "").trimmed().isEmpty();
}

double separation(const Pointing &a, const Pointing &b)
{
    const double sd = std::sin((b.dec - a.dec) * kRad / 2), sa = std::sin((b.ra - a.ra) * kRad / 2);
    const double h = sd * sd + std::cos(a.dec * kRad) * std::cos(b.dec * kRad) * sa * sa;
    return 2 * std::asin(std::min(1.0, std::sqrt(h))) / kRad;
}

void turn(Pointing &p, double degrees)
{
    const double s = std::sin(degrees * kRad), c = std::cos(degrees * kRad);
    for (int col = 0; col < 2; ++col) {
        const double xi = p.cd[0][col], eta = p.cd[1][col];
        p.cd[0][col] = c * xi - s * eta;
        p.cd[1][col] = s * xi + c * eta;
    }
}

void mirror(Pointing &p)
{
    p.cd[0][1] = -p.cd[0][1];
    p.cd[1][1] = -p.cd[1][1];
}

bool findRotation(const std::vector<Tie> &ties, double &degrees, bool &mirrored)
{
    double bestError = std::numeric_limits<double>::max();
    bool found = false;
    for (const bool flip : { false, true }) {
        double s = 0.0, c = 0.0;
        std::vector<std::array<double, 4>> steps;
        for (const Tie &tie : ties) {
            Pointing from = tie.from;
            if (flip) mirror(from);
            const double det = tie.map.a * tie.map.d - tie.map.b * tie.map.c;
            if (!tie.map.ok || std::abs(det) < 1e-9) continue;
            const double qx = tie.to.x - tie.map.tx, qy = tie.to.y - tie.map.ty;
            const double px = ( tie.map.d * qx - tie.map.b * qy) / det - from.x;
            const double py = (-tie.map.c * qx + tie.map.a * qy) / det - from.y;
            const double ux = from.cd[0][0] * px + from.cd[0][1] * py;
            const double uy = from.cd[1][0] * px + from.cd[1][1] * py;
            double xi, eta;
            if (!toPlane(from, tie.to.ra, tie.to.dec, xi, eta) || std::hypot(ux, uy) < 1e-6) continue;
            c += ux * xi + uy * eta;
            s += ux * eta - uy * xi;
            steps.push_back({ ux, uy, xi, eta });
        }
        if (steps.empty()) continue;
        const double turnBy = std::atan2(s, c);
        double error = 0.0;
        for (const auto &step : steps)
            error += std::hypot(std::cos(turnBy) * step[0] - std::sin(turnBy) * step[1] - step[2],
                                std::sin(turnBy) * step[0] + std::cos(turnBy) * step[1] - step[3]);
        if (error < bestError * 0.7) {
            bestError = error;
            degrees = turnBy / kRad;
            mirrored = flip;
            found = true;
        }
    }
    return found;
}

bool find(const Pointing &p, double ra, double dec, double &x, double &y)
{
    return p.ok && toPixel(p, ra, dec, x, y);
}

void toJ2000(double &ra, double &dec, double year)
{
    const double years = year - 2000.0;
    if (std::abs(dec) > 89.0) return;
    const double r = ra * kRad, d = dec * kRad;
    ra  -= (3.0750 + 1.3362 * std::sin(r) * std::tan(d)) * 15.0 * years / 3600.0;
    dec -= 20.043 * std::cos(r) * years / 3600.0;
}

Map between(const Pointing &from, const Pointing &to, int width, int height)
{
    Map map;
    if (!from.ok || !to.ok) return map;
    std::vector<double> u, v, px, py;
    for (int j = 0; j < 5; ++j)
        for (int i = 0; i < 5; ++i) {
            const double x = (width - 1) * i / 4.0, y = (height - 1) * j / 4.0;
            double ra, dec, fx, fy;
            toSky(to, x, y, ra, dec);
            if (!toPixel(from, ra, dec, fx, fy)) return map;
            u.push_back(fx); v.push_back(fy); px.push_back(x); py.push_back(y);
        }
    double mu = 0, mv = 0;
    for (size_t i = 0; i < u.size(); ++i) { mu += u[i] / u.size(); mv += v[i] / v.size(); }
    for (size_t i = 0; i < u.size(); ++i) { u[i] -= mu; v[i] -= mv; }
    double first[3], second[3];
    if (!fitPlane(u, v, px, first) || !fitPlane(u, v, py, second)) return map;
    map.a = first[0];  map.b = first[1];  map.tx = first[2] - first[0] * mu - first[1] * mv;
    map.c = second[0]; map.d = second[1]; map.ty = second[2] - second[0] * mu - second[1] * mv;
    map.ok = true;
    return map;
}

}
