#include "skyglow.h"
#include "catalogservice.h"
#include "workers.h"

#include <QDataStream>
#include <QFile>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrentMap>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>

namespace SkyGlow {

namespace {

constexpr double kRad = 3.14159265358979323846 / 180.0;
constexpr int kEnough = 30;
constexpr int kCatalogIds = 1000000;

using Mask = std::vector<char>;

bool stopped(const QAtomicInt *state) { return state && state->loadRelaxed() == 1; }

Surface terms(double u, double v) { return { 1.0, u, v, u * u, u * v, v * v }; }

double value(const Surface &s, double u, double v)
{
    const auto t = terms(u, v);
    double sum = 0;
    for (size_t k = 0; k < 6; ++k) sum += s[k] * t[k];
    return sum;
}

float middleOf(std::vector<float> &values)
{
    std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
    return values[values.size() / 2];
}

double percentile(std::vector<double> &values, double share)
{
    if (values.empty()) return 0.0;
    const double at = share * double(values.size() - 1);
    const auto low = values.begin() + qsizetype(at);
    std::nth_element(values.begin(), low, values.end());
    const double first = *low, part = at - std::floor(at);
    return part == 0.0 ? first : first + part * (*std::min_element(low + 1, values.end()) - first);
}

double median(std::vector<double> values) { return percentile(values, 0.5); }

template <typename Row>
bool eliminate(std::vector<double> &a, size_t n, const Row &row)
{
    for (size_t c = 0; c < n; ++c) {
        size_t best = c;
        for (size_t r = c + 1; r < n; ++r) if (std::abs(row(r)[c]) > std::abs(row(best)[c])) best = r;
        if (!(std::abs(row(best)[c]) > 1e-12)) return false;
        if (best != c) std::swap_ranges(row(c) + c, row(c) + n + 1, row(best) + c);
        const double *from = row(c);
        for (size_t r = c + 1; r < n; ++r) {
            double *to = row(r);
            const double k = to[c] / from[c];
            if (k == 0.0) continue;
            for (size_t x = c; x <= n; ++x) to[x] -= k * from[x];
        }
    }
    for (size_t c = n; c-- > 0;) {
        double sum = row(c)[n];
        for (size_t x = c + 1; x < n; ++x) sum -= row(c)[x] * a[x * (n + 1) + n];
        a[c * (n + 1) + n] = sum / row(c)[c];
    }
    return true;
}

bool solve(double a[6][7], Surface &out)
{
    for (int c = 0; c < 6; ++c) {
        int best = c;
        for (int r = c + 1; r < 6; ++r) if (std::abs(a[r][c]) > std::abs(a[best][c])) best = r;
        if (std::abs(a[best][c]) < 1e-9) return false;
        if (best != c) std::swap_ranges(a[c], a[c] + 7, a[best]);
        for (int r = 0; r < 6; ++r) {
            if (r == c) continue;
            const double k = a[r][c] / a[c][c];
            for (int x = c; x < 7; ++x) a[r][x] -= k * a[c][x];
        }
    }
    for (int c = 0; c < 6; ++c) out[(size_t)c] = a[c][6] / a[c][c];
    return true;
}

struct Place { double u = 0.0, v = 0.0; int cell = -1; bool own = false; Point shown; };

struct Curve { Surface surface {}; bool found = false; Mask used; };

Curve curveThrough(const std::vector<Place> &places, const std::vector<double> &level, int size, double loose)
{
    Curve out;
    out.used.assign(places.size(), 1);
    std::vector<size_t> used(places.size());
    std::iota(used.begin(), used.end(), size_t(0));
    const size_t all = used.size(), least = size_t(size) * 3;
    for (int round = 0; round < 12 && used.size() >= least && used.size() * 4 >= all; ++round) {
        double a[6][7] = {};
        for (const size_t k : used) {
            const auto t = terms(places[k].u, places[k].v);
            for (size_t i = 0; i < size_t(size); ++i) {
                for (size_t j = 0; j < size_t(size); ++j) a[i][j] += t[i] * t[j];
                a[i][6] += t[i] * level[k];
            }
        }
        for (int i = size; i < 6; ++i) a[i][i] = 1.0;
        Surface next;
        if (!solve(a, next)) break;
        out.surface = next;
        out.found = true;
        std::vector<float> off;
        for (const size_t k : used) off.push_back((float)std::abs(level[k] - value(next, places[k].u, places[k].v)));
        const double spread = std::max(1e-9, 1.4826 * middleOf(off));
        const size_t before = used.size();
        used.erase(std::remove_if(used.begin(), used.end(), [&](size_t k) {
            const double miss = level[k] - value(next, places[k].u, places[k].v);
            const bool away = !places[k].own && (miss > 1.6 * loose * spread || miss < -4.0 * loose * spread);
            if (away) out.used[k] = 0;
            return away;
        }), used.end());
        if (used.size() == before) break;
    }
    return out;
}

double bend(double square) { return square > 0.0 ? square * std::log(std::max(square, 1e-12)) : 0.0; }

struct Sheet {
    std::vector<double> u, v, weight;
    double plane[3] = { 0.0, 0.0, 0.0 };
    double flat[3] = { 0.0, 0.0, 0.0 };

    double at(double x, double y) const
    {
        double sum = plane[0] + plane[1] * x + plane[2] * y + flat[0] + flat[1] * x + flat[2] * y;
        for (size_t k = 0; k < u.size(); ++k) sum += weight[k] * bend((x - u[k]) * (x - u[k]) + (y - v[k]) * (y - v[k]));
        return sum;
    }

    bool through(const std::vector<Place> &places, const std::vector<double> &level, const std::vector<size_t> &chosen, double smooth)
    {
        const size_t n = chosen.size(), all = n + 3, wide = all + 1;
        if (n < 3) return false;
        u.resize(n); v.resize(n); weight.resize(n);
        for (size_t k = 0; k < n; ++k) { u[k] = places[chosen[k]].u; v[k] = places[chosen[k]].v; }
        std::vector<double> a(all * wide, 0.0);
        const auto row = [&](size_t r) { return a.data() + r * wide; };
        for (size_t i = 0; i < n; ++i) {
            for (size_t j = 0; j < i; ++j)
                row(i)[j] = row(j)[i] = bend((u[i] - u[j]) * (u[i] - u[j]) + (v[i] - v[j]) * (v[i] - v[j]));
            row(i)[i] = smooth * double(n) * (places[chosen[i]].own ? 0.1 : 1.0);
            row(i)[n] = row(n)[i] = 1.0;
            row(i)[n + 1] = row(n + 1)[i] = u[i];
            row(i)[n + 2] = row(n + 2)[i] = v[i];
            row(i)[all] = level[chosen[i]] - (flat[0] + flat[1] * u[i] + flat[2] * v[i]);
        }
        if (!eliminate(a, all, row)) return false;
        for (size_t k = 0; k < n; ++k) weight[k] = row(k)[all];
        for (size_t k = 0; k < 3; ++k) plane[k] = row(n + k)[all];
        return true;
    }
};

std::vector<size_t> evenly(const std::vector<size_t> &from, size_t most)
{
    if (from.size() <= most || most < 2) return from;
    std::vector<size_t> out(most);
    for (size_t k = 0; k < most; ++k) out[k] = from[size_t(double(k) * (double(from.size() - 1) / double(most - 1)))];
    out.back() = from.back();
    return out;
}

struct Bent { Sheet sheet; bool found = false; Mask used; };

Bent sheetThrough(const std::vector<Place> &places, const std::vector<double> &level, size_t most, double smooth, double loose, const QAtomicInt *state)
{
    Bent out;
    std::vector<size_t> open(places.size());
    std::iota(open.begin(), open.end(), size_t(0));
    out.used.assign(places.size(), 1);
    double a[6][7] = {};
    for (const size_t k : open) {
        const auto t = terms(places[k].u, places[k].v);
        for (size_t i = 0; i < 3; ++i) {
            for (size_t j = 0; j < 3; ++j) a[i][j] += t[i] * t[j];
            a[i][6] += t[i] * level[k];
        }
    }
    for (int i = 3; i < 6; ++i) a[i][i] = 1.0;
    Surface flat;
    if (!solve(a, flat)) return out;
    std::vector<size_t> used = open;
    for (int round = 0; round < 3; ++round) {
        if (stopped(state)) return {};
        Sheet next;
        for (int k = 0; k < 3; ++k) next.flat[k] = flat[(size_t)k];
        if (!next.through(places, level, evenly(used, most), smooth)) break;
        out.sheet = next;
        out.found = true;
        std::vector<double> miss(places.size(), 0.0), off;
        for (const size_t k : open) miss[k] = std::abs(level[k] - next.at(places[k].u, places[k].v));
        for (const size_t k : used) off.push_back(miss[k]);
        const double spread = std::max(1e-9, 1.4826 * median(off));
        std::vector<size_t> keep;
        for (const size_t k : open) if (places[k].own || miss[k] < 4.0 * loose * spread) keep.push_back(k);
        if (int(keep.size()) < kEnough) break;
        used = keep;
    }
    std::fill(out.used.begin(), out.used.end(), 0);
    for (const size_t k : used) out.used[k] = 1;
    return out;
}

std::vector<double> around(const std::vector<double> &level, const Mask &good, int across, int down, int reach, double share)
{
    std::vector<double> out(level.size(), 0.0);
    std::vector<double> close;
    for (int y = 0; y < down; ++y)
        for (int x = 0; x < across; ++x) {
            close.clear();
            for (int j = std::max(0, y - reach); j <= std::min(down - 1, y + reach); ++j)
                for (int i = std::max(0, x - reach); i <= std::min(across - 1, x + reach); ++i)
                    if (const size_t p = size_t(j) * across + i; good[p]) close.push_back(level[p]);
            out[size_t(y) * across + x] = percentile(close, share);
        }
    return out;
}

Mask brightCells(const Cells &cells, double loose)
{
    Mask hit(cells.good.size(), 0);
    for (int c = 0; c < cells.channels; ++c) {
        const std::vector<double> level(cells.average[c].begin(), cells.average[c].end());
        const std::vector<double> close = around(level, cells.good, cells.across, cells.down, 3, 0.4);
        std::vector<double> off;
        for (size_t k = 0; k < level.size(); ++k) if (cells.good[k]) off.push_back(level[k] - close[k]);
        const double middle = median(off);
        for (double &d : off) d = std::abs(d - middle);
        const double limit = std::max(4.0 * loose * 1.4826 * median(off), 0.1 * loose * cells.noise[c]);
        for (size_t k = 0; k < level.size(); ++k) if (cells.good[k] && level[k] - close[k] > limit) hit[k] = 1;
    }
    Mask grown = hit;
    for (int y = 0; y < cells.down; ++y)
        for (int x = 0; x < cells.across; ++x) {
            if (!hit[size_t(y) * cells.across + x]) continue;
            for (int j = std::max(0, y - 1); j <= std::min(cells.down - 1, y + 1); ++j)
                for (int i = std::max(0, x - 1); i <= std::min(cells.across - 1, x + 1); ++i) grown[size_t(j) * cells.across + i] = 1;
        }
    return grown;
}

struct Body {
    enum Kind { Other, Galaxy, Cloud };
    QString name;
    QStringList names;
    double ra = 0.0, dec = 0.0, major = 0.0, minor = 0.0, angle = 0.0;
    Kind kind = Other;
    bool wide = false;
};

QString plainName(const QString &name)
{
    QString out;
    for (const QChar c : name.toUpper()) {
        if (c.isSpace() || c == QLatin1Char('_')) continue;
        if (c == QLatin1Char('0') && !out.isEmpty() && out.back().isLetter()) continue;
        out += c;
    }
    return out;
}

double sixtieths(const QString &text)
{
    const QStringList parts = text.split(QLatin1Char(':'));
    double sum = 0.0, unit = 1.0;
    for (const QString &part : parts) { sum += std::abs(part.toDouble()) / unit; unit *= 60.0; }
    return text.startsWith(QLatin1Char('-')) ? -sum : sum;
}

const std::vector<Body> &bodies()
{
    static const std::vector<Body> all = [] {
        std::vector<Body> out;
        QFile file(CatalogService::file());
        if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) return out;
        static const QStringList galaxies { "G", "GPair", "GTrpl", "GGroup" }, clouds { "Neb", "HII", "Cl+N", "RfN", "SNR", "EmN" }, others { "GCl", "PN" };
        const QJsonArray list = QJsonDocument::fromJson(file.readAll()).array();
        for (const QJsonValue &one : list) {
            const QJsonObject o = one.toObject();
            const QString type = o.value("type").toString(), ra = o.value("ra").toString(), dec = o.value("dec").toString();
            if (ra.isEmpty() || dec.isEmpty() || type == QLatin1String("Dup") || type == QLatin1String("NonEx")) continue;
            Body b;
            b.kind = galaxies.contains(type) ? Body::Galaxy : clouds.contains(type) ? Body::Cloud : Body::Other;
            b.wide = b.kind != Body::Other || others.contains(type);
            if (!b.wide) continue;
            b.name = o.value("name").toString();
            b.names << plainName(b.name);
            for (const QJsonValue &m : o.value("m").toArray()) b.names << plainName(m.toString());
            b.ra = sixtieths(ra) * 15.0;
            b.dec = sixtieths(dec);
            b.major = o.value("majax").toDouble();
            b.minor = o.value("minax").toDouble();
            if (b.minor <= 0.0) b.minor = b.major;
            b.angle = o.value("posang").toDouble();
            out.push_back(b);
        }
        return out;
    }();
    return all;
}

double shownV(const Cells &cells, double v) { return cells.topFirst ? v : -v; }

QPointF shownPlace(const Cells &cells, double u, double v) { return { 0.5 * (u + 1.0), 0.5 * (shownV(cells, v) + 1.0) }; }

struct Known { Area area; Mask inside; Body::Kind kind = Body::Other; };

std::vector<Known> knownObjects(const Cells &cells, const QStringList &removed)
{
    std::vector<Known> out;
    if (!cells.sky.ok) return out;
    const SkyPlacement::Pointing &sky = cells.sky;
    const double scale = std::sqrt(std::abs(sky.cd[0][0] * sky.cd[1][1] - sky.cd[0][1] * sky.cd[1][0])) * 60.0;
    if (scale <= 0.0) return out;
    const QString wanted = plainName(cells.object);
    const std::vector<Body> &all = bodies();
    const double reach = std::hypot(cells.width, cells.height) * scale / 60.0;
    for (size_t n = 0; n < all.size(); ++n) {
        const Body &b = all[n];
        const bool named = !wanted.isEmpty() && b.names.contains(wanted);
        if ((!named && b.major < 5.0) || removed.contains(b.name) || std::abs(b.dec - sky.dec) > reach + b.major / 60.0) continue;
        double x, y;
        if (!SkyPlacement::find(sky, b.ra, b.dec, x, y)) continue;
        double big = std::max(b.major / 2.0 * 1.25 / scale, double(cells.size)), slim = std::max(b.minor / 2.0 * 1.25 / scale, double(cells.size));
        if (!(x > -big && x < cells.width + big && y > -big && y < cells.height + big)) continue;
        if (b.major <= 0.0) big = slim = 2.0 * cells.size;
        double ax = 1.0, ay = 0.0;
        double nx, ny, ex, ey;
        const bool turned = sky.rotationKnown && SkyPlacement::find(sky, b.ra, std::min(89.9, b.dec + 0.05), nx, ny)
                         && SkyPlacement::find(sky, b.ra + 0.05 / std::cos(b.dec * kRad), b.dec, ex, ey);
        if (turned) {
            const double north = std::hypot(nx - x, ny - y), east = std::hypot(ex - x, ey - y), c = std::cos(b.angle * kRad), s = std::sin(b.angle * kRad);
            ax = (nx - x) / north * c + (ex - x) / east * s;
            ay = (ny - y) / north * c + (ey - y) / east * s;
        } else {
            slim = big;
        }
        Known known;
        known.kind = b.kind;
        known.inside.assign(cells.good.size(), 0);
        bool any = false;
        for (int gy = 0; gy < cells.down; ++gy)
            for (int gx = 0; gx < cells.across; ++gx) {
                const double dx = (gx + 0.5) * cells.size - x, dy = (gy + 0.5) * cells.size - y;
                const double along = dx * ax + dy * ay, side = -dx * ay + dy * ax;
                if ((along / big) * (along / big) + (side / slim) * (side / slim) < 1.0) known.inside[size_t(gy) * cells.across + gx] = any = true;
            }
        if (!any) continue;
        known.area.id = kCatalogIds + int(n);
        known.area.name = b.name;
        known.area.x = (x + 0.5) / cells.width;
        known.area.y = cells.topFirst ? (y + 0.5) / cells.height : 1.0 - (y + 0.5) / cells.height;
        known.area.r = big / cells.width;
        if (big != slim)
            for (int k = 0; k < 48; ++k) {
                const double t = k * 7.5 * kRad, along = big * std::cos(t), side = slim * std::sin(t);
                const double px = (x + along * ax - side * ay + 0.5) / cells.width, py = (y + along * ay + side * ax + 0.5) / cells.height;
                known.area.outline.push_back({ px, cells.topFirst ? py : 1.0 - py });
            }
        out.push_back(std::move(known));
    }
    return out;
}

bool holds(const Area &area, const QPointF &at, double tall)
{
    if (area.outline.size() < 3) return std::hypot(at.x() - area.x, (at.y() - area.y) * tall) < area.r;
    bool inside = false;
    for (size_t i = 0, j = area.outline.size() - 1; i < area.outline.size(); j = i++) {
        const QPointF &a = area.outline[i], &b = area.outline[j];
        if ((a.y() > at.y()) != (b.y() > at.y()) && at.x() < (b.x() - a.x()) * (at.y() - a.y()) / (b.y() - a.y()) + a.x()) inside = !inside;
    }
    return inside;
}

double levelNear(const Cells &cells, const std::vector<float> &level, double u, double v)
{
    const double fx = 0.5 * (u + 1.0) * cells.width / cells.size - 0.5, fy = 0.5 * (v + 1.0) * cells.height / cells.size - 0.5;
    const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
    double sum = 0.0, total = 0.0;
    for (int j = y0; j <= y0 + 1; ++j)
        for (int i = x0; i <= x0 + 1; ++i) {
            const int x = std::clamp(i, 0, cells.across - 1), y = std::clamp(j, 0, cells.down - 1);
            const size_t p = size_t(y) * cells.across + x;
            if (!cells.good[p]) continue;
            const double w = (1.0 - std::abs(fx - i)) * (1.0 - std::abs(fy - j)) + 1e-6;
            sum += w * level[p];
            total += w;
        }
    return total > 0.05 ? sum / total : std::numeric_limits<double>::quiet_NaN();
}

struct Work {
    std::vector<Place> places;
    std::vector<double> level[3];
};

double fromMiddle(double slider, double steps) { return std::pow(steps, 2.0 * (std::clamp(slider, 0.0, 1.0) - 0.5)); }

void settle(Glow &glow, const Cells &cells, const std::function<double(int, double, double)> &level)
{
    for (int c = 0; c < cells.channels; ++c) {
        std::vector<float> levels;
        for (int gy = 0; gy < cells.down; ++gy)
            for (int gx = 0; gx < cells.across; ++gx)
                if (cells.good[size_t(gy) * cells.across + gx])
                    levels.push_back((float)level(c, 2.0 * (gx + 0.5) * cells.size / cells.width - 1.0, 2.0 * (gy + 0.5) * cells.size / cells.height - 1.0));
        if (!levels.empty()) glow.middle[c] = middleOf(levels);
    }
}

struct Fitted { Glow glow; bool found = false; Mask used[3]; };

void sharedShape(const Cells &cells, const Work &work, const Mask &used, const std::vector<double> &shape, double (&slope)[3], double (&base)[3])
{
    for (int c = 0; c < cells.channels; ++c) {
        double n = 0, x = 0, y = 0, xx = 0, xy = 0;
        for (size_t k = 0; k < work.places.size(); ++k) {
            if (!used[k]) continue;
            ++n; x += shape[k]; y += work.level[c][k]; xx += shape[k] * shape[k]; xy += shape[k] * work.level[c][k];
        }
        const double spread = n * xx - x * x;
        slope[c] = n > 0 && spread > 1e-12 * n * xx ? (n * xy - x * y) / spread : 0.0;
        base[c] = n > 0 ? (y - slope[c] * x) / n : 0.0;
    }
}

Fitted fitOnce(const Cells &cells, const Settings &settings, bool strong, const Work &work, const QAtomicInt *state)
{
    Fitted out;
    Glow &glow = out.glow;
    glow.chosen = strong ? Mode::Strong : Mode::Gentle;
    glow.width = cells.width;
    glow.height = cells.height;
    glow.divide = settings.divide;
    const bool together = settings.sameShape && cells.channels == 3;
    const double loose = fromMiddle(settings.tolerance, 3.0);
    const size_t most = settings.pointsByHand() || settings.count != 0.5 ? std::numeric_limits<size_t>::max() : 450;
    const double smooth = 3e-4 * fromMiddle(settings.smoothness, 100.0);
    std::vector<double> all;
    if (together) {
        all.assign(work.places.size(), 0.0);
        for (int c = 0; c < 3; ++c)
            for (size_t k = 0; k < all.size(); ++k) all[k] += work.level[c][k] / std::max(1e-9, cells.noise[c]) / 3.0;
    }
    const int fits = together ? 1 : cells.channels;
    QList<int> order(fits);
    std::iota(order.begin(), order.end(), 0);

    if (!strong) {
        Curve curves[3];
        for (int c = 0; c < fits; ++c) curves[c] = curveThrough(work.places, together ? all : work.level[c], settings.straight ? 3 : 6, loose);
        if (stopped(state)) return {};
        double slope[3] = { 1.0, 1.0, 1.0 }, base[3] = { 0.0, 0.0, 0.0 };
        if (together && curves[0].found) {
            sharedShape(cells, work, curves[0].used, all, slope, base);
            curves[1] = curves[2] = curves[0];
        }
        for (int c = 0; c < cells.channels; ++c) {
            out.used[c] = curves[c].used;
            if (!curves[c].found) continue;
            out.found = true;
            glow.surface[c] = curves[c].surface;
            if (together) {
                for (double &part : glow.surface[c]) part *= slope[c];
                glow.surface[c][0] += base[c];
            }
        }
        settle(glow, cells, [&](int c, double u, double v) { return value(glow.surface[c], u, v); });
        for (int c = 0; c < cells.channels; ++c) if (!curves[c].found) glow.middle[c] = 0.0;
        return out;
    }

    std::array<Bent, 3> bent;
    QtConcurrent::blockingMap(&Workers::parts(), order, [&](const int &c) {
        bent[size_t(c)] = sheetThrough(work.places, together ? all : work.level[c], most, smooth, loose, state);
    });
    if (stopped(state)) return {};
    for (int c = 0; c < fits; ++c) if (!bent[size_t(c)].found) return out;
    out.found = true;
    double slope[3] = { 1.0, 1.0, 1.0 }, base[3] = { 0.0, 0.0, 0.0 };
    if (together) sharedShape(cells, work, bent[0].used, all, slope, base);
    for (int c = 0; c < cells.channels; ++c) out.used[c] = bent[together ? 0 : size_t(c)].used;
    glow.step = cells.size / 2.0;
    glow.nodesAcross = int(std::ceil(cells.width / glow.step)) + 1;
    const int nodesDown = int(std::ceil(cells.height / glow.step)) + 1;
    for (int c = 0; c < cells.channels; ++c) glow.nodes[c].resize(size_t(glow.nodesAcross) * nodesDown);
    QList<int> rows(nodesDown);
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(&Workers::parts(), rows, [&](const int &y) {
        if (stopped(state)) return;
        for (int x = 0; x < glow.nodesAcross; ++x) {
            const double u = 2.0 * x * glow.step / cells.width - 1.0, v = 2.0 * y * glow.step / cells.height - 1.0;
            for (int c = 0; c < fits; ++c) {
                const double level = bent[size_t(c)].sheet.at(u, v);
                if (!together) glow.nodes[c][size_t(y) * glow.nodesAcross + x] = float(level);
                else for (int each = 0; each < 3; ++each) glow.nodes[each][size_t(y) * glow.nodesAcross + x] = float(level * slope[each] + base[each]);
            }
        }
    });
    if (stopped(state)) return {};
    settle(glow, cells, [&](int c, double u, double v) {
        return glow.at(c, int(0.5 * (u + 1.0) * cells.width), int(0.5 * (v + 1.0) * cells.height));
    });
    return out;
}

double levelAtCell(const Glow &glow, const Cells &cells, int c, size_t k)
{
    const int gx = int(k % size_t(cells.across)), gy = int(k / size_t(cells.across));
    return glow.at(c, int((gx + 0.5) * cells.size), int((gy + 0.5) * cells.size));
}

double unevenness(const Glow &glow, const Cells &cells, const Mask &where, double share)
{
    double worst = 0.0;
    for (int c = 0; c < cells.channels; ++c) {
        std::vector<double> off;
        for (size_t k = 0; k < where.size(); ++k)
            if (where[k]) off.push_back((cells.average[c][k] - levelAtCell(glow, cells, c, k)) / std::max(1e-9, cells.noise[c]));
        if (off.empty()) continue;
        const double middle = median(off);
        for (double &v : off) v = std::abs(v - middle);
        worst = std::max(worst, percentile(off, share));
    }
    return worst;
}

double roughness(const Glow &gentle, const Cells &cells, const Mask &away)
{
    std::vector<double> light(cells.good.size(), 0.0);
    for (size_t k = 0; k < light.size(); ++k)
        if (cells.good[k])
            for (int c = 0; c < cells.channels; ++c) light[k] += (cells.average[c][k] - levelAtCell(gentle, cells, c, k)) / std::max(1e-9, cells.noise[c]) / cells.channels;
    const std::vector<double> close = around(light, cells.good, cells.across, cells.down, 6, 0.5);
    std::vector<double> off;
    for (size_t k = 0; k < light.size(); ++k) if (away[k]) off.push_back(std::abs(light[k] - close[k]));
    return 1.4826 * median(off);
}

double fromMilkyWay(double ra, double dec)
{
    const double pole = 27.128 * kRad, d = dec * kRad;
    return std::abs(std::asin(std::sin(d) * std::sin(pole) + std::cos(d) * std::cos(pole) * std::cos((ra - 192.859) * kRad))) / kRad;
}

size_t countOf(const Mask &mask) { return size_t(std::count_if(mask.begin(), mask.end(), [](char v) { return v != 0; })); }

}

QByteArray Settings::signature() const
{
    QByteArray bytes;
    QDataStream to(&bytes, QIODevice::WriteOnly);
    to.setVersion(QDataStream::Qt_6_6);
    to << int(mode) << count << tolerance << smoothness << straight << divide << sameShape << quint32(points.size());
    for (const Point &p : points) to << p.id << p.x << p.y;
    for (const int id : removedPoints) to << id;
    to << quint32(areas.size());
    for (const Area &a : areas) {
        to << a.id << a.x << a.y << a.r << quint32(a.outline.size());
        for (const QPointF &p : a.outline) to << p;
    }
    to << removedAreas;
    return bytes;
}

double Cells::grainAt(int c, int x, int y) const
{
    if (grain[c].empty()) return 0.0;
    const double u = std::clamp((x + 0.5) / size - 0.5, 0.0, across - 1.0), v = std::clamp((y + 0.5) / size - 0.5, 0.0, down - 1.0);
    const int x0 = int(u), y0 = int(v), x1 = std::min(x0 + 1, across - 1), y1 = std::min(y0 + 1, down - 1);
    const auto at = [&](int gx, int gy) { return double(grain[c][(size_t)gy * across + gx]); };
    return (at(x0, y0) * (1 - u + x0) + at(x1, y0) * (u - x0)) * (1 - v + y0) + (at(x0, y1) * (1 - u + x0) + at(x1, y1) * (u - x0)) * (v - y0);
}

double Glow::at(int c, int x, int y) const
{
    if (nodes[c].empty()) return value(surface[c], 2.0 * (x + 0.5) / width - 1.0, 2.0 * (y + 0.5) / height - 1.0);
    const double fx = (x + 0.5) / step, fy = (y + 0.5) / step;
    const int x0 = int(fx), y0 = int(fy);
    const float *row = nodes[c].data() + size_t(y0) * nodesAcross + x0, *next = row + nodesAcross;
    const double px = fx - x0, py = fy - y0;
    return (row[0] * (1 - px) + row[1] * px) * (1 - py) + (next[0] * (1 - px) + next[1] * px) * py;
}

Cells measure(const View &picture, const QAtomicInt *state, const EmptyBorder *known)
{
    Cells s;
    s.width = picture.width;
    s.height = picture.height;
    s.channels = picture.channels;
    const int size = std::max(12, std::max(s.width, s.height) / 48);
    const int across = s.width / size, down = s.height / size;
    if (across < 4 || down < 4) return s;
    s.size = size; s.across = across; s.down = down;
    s.good.assign((size_t)across * down, 0);
    for (int c = 0; c < s.channels; ++c) {
        s.middle[c].assign(s.good.size(), 0.0f);
        s.average[c].assign(s.good.size(), 0.0f);
        s.grain[c].assign(s.good.size(), -1.0f);
    }
    const EmptyBorder border = known ? *known : EmptyBorder::find(picture.width, picture.height, picture.channels, picture);
    QList<int> rows(down);
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(&Workers::parts(), rows, [&](const int &gy) {
        if (stopped(state)) return;
        std::vector<float> samples[3], away;
        for (int gx = 0; gx < across; ++gx) {
            for (auto &list : samples) list.clear();
            int seen = 0;
            for (int y = gy * size; y < (gy + 1) * size; y += 2)
                for (int x = gx * size + (y / 2 & 1); x < (gx + 1) * size; x += 2) {
                    ++seen;
                    const size_t p = (size_t)y * s.width + x;
                    if (picture.empty(border, x, y)) continue;
                    for (int c = 0; c < s.channels; ++c) samples[c].push_back((*picture.plane[c])[p]);
                }
            if (int(samples[0].size()) * 4 < seen * 3 || samples[0].size() < 8) continue;
            const size_t at = (size_t)gy * across + gx;
            for (int c = 0; c < s.channels; ++c) {
                const float middle = middleOf(samples[c]);
                away = samples[c];
                for (float &v : away) v = std::abs(v - middle);
                const float grain = 1.4826f * middleOf(away), limit = 2.0f * std::max(grain, 1e-9f);
                double sum = 0.0;
                int count = 0;
                for (const float v : samples[c]) if (std::abs(v - middle) <= limit) { sum += v; ++count; }
                s.middle[c][at] = middle;
                s.average[c][at] = float(sum / count);
                s.grain[c][at] = grain;
            }
            s.good[at] = 1;
        }
    });
    if (stopped(state)) return s;
    for (int c = 0; c < s.channels; ++c) {
        std::vector<float> known;
        for (float v : s.grain[c]) if (v >= 0.0f) known.push_back(v);
        s.noise[c] = median({ known.begin(), known.end() });
        const float usual = known.empty() ? 0.0f : middleOf(known);
        for (float &v : s.grain[c]) if (v < 0.0f) v = usual;
    }
    return s;
}

std::shared_ptr<const Glow> fit(const Cells &cells, const Settings &settings, const QAtomicInt *state)
{
    const auto nothing = [&](Mode mode) {
        Glow glow;
        glow.chosen = mode == Mode::Strong ? Mode::Strong : Mode::Gentle;
        glow.reason = Reason::LittleSky;
        glow.width = cells.width;
        glow.height = cells.height;
        glow.warning = Warning::TooFewPoints;
        return std::make_shared<const Glow>(glow);
    };
    const size_t total = cells.good.size();
    if (!cells.usable() || countOf(cells.good) < 18) return nothing(settings.mode);

    const double tall = double(cells.height) / cells.width;
    Mask open = cells.good;
    for (size_t k = 0; k < total; ++k) {
        if (!open[k]) continue;
        const double u = 2.0 * (double(k % size_t(cells.across)) + 0.5) * cells.size / cells.width - 1.0, v = 2.0 * (double(k / size_t(cells.across)) + 0.5) * cells.size / cells.height - 1.0;
        const QPointF at = shownPlace(cells, u, v);
        if (std::any_of(settings.areas.begin(), settings.areas.end(), [&](const Area &area) { return holds(area, at, tall); })) open[k] = 0;
    }
    if (countOf(open) < 18) return nothing(settings.mode);

    const bool byHand = settings.pointsByHand() || settings.count != 0.5;
    const size_t wanted = size_t(100 + 700 * std::clamp(settings.count, 0.0, 1.0));
    const bool automatic = settings.mode == Mode::Automatic;

    std::vector<Known> objects;
    Mask known(total, 0), sky;
    if (automatic || settings.mode == Mode::Strong) {
        objects = knownObjects(cells, settings.removedAreas);
        for (const Known &one : objects) for (size_t k = 0; k < total; ++k) if (one.inside[k]) known[k] = 1;
        const Mask bright = brightCells(cells, fromMiddle(settings.tolerance, 3.0));
        sky = open;
        for (size_t k = 0; k < total; ++k) if (known[k] || bright[k]) sky[k] = 0;
        if (int(countOf(sky)) < kEnough) {
            sky = open;
            for (size_t k = 0; k < total; ++k) if (known[k]) sky[k] = 0;
            if (int(countOf(sky)) < kEnough) sky = open;
        }
    }

    const auto prepare = [&](bool strong) {
        Work work;
        std::vector<size_t> chosen;
        const Mask &from = strong ? sky : open;
        for (size_t k = 0; k < total; ++k) if (from[k]) chosen.push_back(k);
        if (byHand) chosen = evenly(chosen, wanted);
        chosen.erase(std::remove_if(chosen.begin(), chosen.end(), [&](size_t k) {
            return std::find(settings.removedPoints.begin(), settings.removedPoints.end(), int(k) + 1) != settings.removedPoints.end();
        }), chosen.end());
        const std::vector<float> *level = strong ? cells.average : cells.middle;
        for (const size_t k : chosen) {
            Place p;
            p.cell = int(k);
            p.u = 2.0 * (int(k % size_t(cells.across)) + 0.5) * cells.size / cells.width - 1.0;
            p.v = 2.0 * (int(k / size_t(cells.across)) + 0.5) * cells.size / cells.height - 1.0;
            const QPointF at = shownPlace(cells, p.u, p.v);
            p.shown = { int(k) + 1, at.x(), at.y() };
            work.places.push_back(p);
            for (int c = 0; c < cells.channels; ++c) work.level[c].push_back(level[c][k]);
        }
        for (const Point &own : settings.points) {
            Place p;
            p.own = true;
            p.u = 2.0 * own.x - 1.0;
            p.v = shownV(cells, 2.0 * own.y - 1.0);
            p.shown = own;
            double levels[3] = {};
            bool fine = true;
            for (int c = 0; c < cells.channels; ++c) fine = std::isfinite(levels[c] = levelNear(cells, level[c], p.u, p.v)) && fine;
            if (!fine) continue;
            work.places.push_back(p);
            for (int c = 0; c < cells.channels; ++c) work.level[c].push_back(levels[c]);
        }
        return work;
    };
    const auto cellsUsed = [&](const Fitted &one, const Work &work) {
        Mask used(total, 0);
        for (size_t k = 0; k < work.places.size(); ++k) {
            if (work.places[k].cell < 0) continue;
            bool all = true;
            for (int c = 0; c < cells.channels; ++c) all = all && !one.used[c].empty() && one.used[c][k];
            if (all) used[size_t(work.places[k].cell)] = 1;
        }
        return used;
    };

    Reason reason = Reason::None;
    double left = 0.0, patchy = 0.0, galaxies = 0.0, latitude = -1.0;
    const bool asked = settings.mode == Mode::Strong;
    bool strong = asked, risky = false;
    Work work;
    Fitted done;
    if (strong || automatic) {
        work = prepare(true);
        done = fitOnce(cells, settings, true, work, state);
        if (stopped(state)) return {};
        strong = done.found;
    }
    if (automatic || strong) {
        const size_t all = countOf(cells.good);
        Mask inGalaxy(total, 0), inCloud(total, 0);
        for (const Known &one : objects)
            for (size_t k = 0; k < total; ++k) {
                if (!one.inside[k] || !cells.good[k]) continue;
                if (one.kind == Body::Cloud) inCloud[k] = 1; else inGalaxy[k] = 1;
            }
        for (size_t k = 0; k < total; ++k) if (inCloud[k]) inGalaxy[k] = 0;
        galaxies = double(countOf(inGalaxy)) / double(all);
        if (cells.sky.ok) latitude = fromMilkyWay(cells.sky.ra, cells.sky.dec);
        Settings plain;
        plain.mode = Mode::Gentle;
        if (done.found) {
            const std::shared_ptr<const Glow> gentle = fit(cells, plain, state);
            if (!gentle) return {};
            Mask away = cells.good;
            for (size_t k = 0; k < total; ++k) if (known[k]) away[k] = 0;
            left = unevenness(*gentle, cells, cellsUsed(done, work), 0.95);
            patchy = roughness(*gentle, cells, away) / std::max(left, 1e-9);
        }
        reason = !cells.sky.ok ? Reason::NoPlace
               : !done.found ? Reason::LittleSky
               : galaxies > 0.5 ? Reason::BigGalaxy
               : latitude < 25.0 && patchy > 0.185 ? Reason::Nebula : Reason::EnoughSky;
        if (automatic) strong = reason == Reason::EnoughSky;
        risky = asked && (reason == Reason::BigGalaxy || reason == Reason::Nebula);
        if (asked && done.found) reason = Reason::None;
    }
    if (!strong) {
        work = prepare(false);
        done = fitOnce(cells, settings, false, work, state);
        if (stopped(state)) return {};
    }
    Glow &glow = done.glow;
    glow.reason = reason;
    glow.left = left;
    glow.patchy = patchy;
    glow.galaxies = galaxies;
    glow.latitude = latitude;

    std::vector<size_t> shown(work.places.size());
    std::iota(shown.begin(), shown.end(), size_t(0));
    if (!byHand) shown = evenly(shown, wanted);
    for (const size_t k : shown) {
        bool used = done.found;
        for (int c = 0; used && c < cells.channels; ++c) used = done.used[c][k];
        glow.points.push_back({ work.places[k].shown, used, work.places[k].own });
    }
    if (strong) for (const Known &one : objects) glow.areas.push_back({ one.area, false });
    for (const Area &area : settings.areas) glow.areas.push_back({ area, true });
    if (sky.empty()) for (const Known &one : knownObjects(cells, settings.removedAreas)) for (size_t k = 0; k < total; ++k) if (one.inside[k]) known[k] = 1;
    Mask away = open;
    for (size_t k = 0; k < total; ++k) if (known[k]) away[k] = 0;
    if (int(countOf(away)) < kEnough) away = open;
    if (!done.found) glow.warning = Warning::TooFewPoints;
    else if (unevenness(glow, cells, away, 0.98) > 7.0) glow.warning = Warning::SharpEdges;
    else if (risky) glow.warning = Warning::TakesObject;
    return std::make_shared<const Glow>(std::move(glow));
}

}
