#include "skymosaic.h"
#include "starmatch.h"
#include "workers.h"

#include <QtConcurrentMap>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <unordered_map>

namespace SkyMosaic {

namespace {

constexpr double kRad = 3.14159265358979323846 / 180.0;

struct Vec { double x = 0, y = 0, z = 0; };
struct Mat { double v[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }; };

Vec operator+(const Vec &a, const Vec &b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
Vec operator*(const Vec &a, double k) { return { a.x * k, a.y * k, a.z * k }; }
double dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec unit(const Vec &a) { return a * (1.0 / std::sqrt(dot(a, a))); }
double apart(const Vec &a, const Vec &b)
{
    const double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

Vec operator*(const Mat &m, const Vec &a)
{
    return { m.v[0][0] * a.x + m.v[0][1] * a.y + m.v[0][2] * a.z,
             m.v[1][0] * a.x + m.v[1][1] * a.y + m.v[1][2] * a.z,
             m.v[2][0] * a.x + m.v[2][1] * a.y + m.v[2][2] * a.z };
}

Mat operator*(const Mat &a, const Mat &b)
{
    Mat r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r.v[i][j] = a.v[i][0] * b.v[0][j] + a.v[i][1] * b.v[1][j] + a.v[i][2] * b.v[2][j];
    return r;
}

Mat flipped(const Mat &m)
{
    Mat r;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.v[i][j] = m.v[j][i];
    return r;
}

Mat columns(const Vec &a, const Vec &b, const Vec &c)
{
    Mat r;
    r.v[0][0] = a.x; r.v[1][0] = a.y; r.v[2][0] = a.z;
    r.v[0][1] = b.x; r.v[1][1] = b.y; r.v[2][1] = b.z;
    r.v[0][2] = c.x; r.v[1][2] = c.y; r.v[2][2] = c.z;
    return r;
}

Vec axis(const Mat &m, int c) { return { m.v[0][c], m.v[1][c], m.v[2][c] }; }

struct Spread { double s[3][3] = {}; };

void add(Spread &sum, const Vec &from, const Vec &to, double weight = 1.0)
{
    const double f[3] = { from.x, from.y, from.z }, t[3] = { to.x, to.y, to.z };
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) sum.s[i][j] += weight * f[i] * t[j];
}

Mat bestTurn(const Spread &sum)
{
    const auto &s = sum.s;
    double a[4][4] = {
        { s[0][0] + s[1][1] + s[2][2], s[1][2] - s[2][1], s[2][0] - s[0][2], s[0][1] - s[1][0] },
        { 0, s[0][0] - s[1][1] - s[2][2], s[0][1] + s[1][0], s[2][0] + s[0][2] },
        { 0, 0, s[1][1] - s[0][0] - s[2][2], s[1][2] + s[2][1] },
        { 0, 0, 0, s[2][2] - s[0][0] - s[1][1] } };
    for (int i = 0; i < 4; ++i) for (int j = 0; j < i; ++j) a[i][j] = a[j][i];
    double e[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
    for (int sweep = 0; sweep < 40; ++sweep) {
        double off = 0, whole = 0;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) (i == j ? whole : off) += a[i][j] * a[i][j];
        if (off <= 1e-32 * whole) break;
        for (int p = 0; p < 3; ++p)
            for (int q = p + 1; q < 4; ++q) {
                if (a[p][q] == 0.0) continue;
                const double theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const double t = (theta >= 0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1));
                const double c = 1 / std::sqrt(t * t + 1), n = t * c;
                for (int k = 0; k < 4; ++k) {
                    const double x = a[k][p], y = a[k][q];
                    a[k][p] = c * x - n * y; a[k][q] = n * x + c * y;
                }
                for (int k = 0; k < 4; ++k) {
                    const double x = a[p][k], y = a[q][k];
                    a[p][k] = c * x - n * y; a[q][k] = n * x + c * y;
                }
                for (int k = 0; k < 4; ++k) {
                    const double x = e[k][p], y = e[k][q];
                    e[k][p] = c * x - n * y; e[k][q] = n * x + c * y;
                }
            }
    }
    int best = 0;
    for (int i = 1; i < 4; ++i) if (a[i][i] > a[best][best]) best = i;
    const double w = e[0][best], x = e[1][best], y = e[2][best], z = e[3][best];
    Mat r;
    r.v[0][0] = w * w + x * x - y * y - z * z; r.v[0][1] = 2 * (x * y - w * z); r.v[0][2] = 2 * (x * z + w * y);
    r.v[1][0] = 2 * (x * y + w * z); r.v[1][1] = w * w - x * x + y * y - z * z; r.v[1][2] = 2 * (y * z - w * x);
    r.v[2][0] = 2 * (x * z - w * y); r.v[2][1] = 2 * (y * z + w * x); r.v[2][2] = w * w - x * x - y * y + z * z;
    return r;
}

struct Camera {
    Mat turn;
    double focal = 1, cx = 0, cy = 0;

    Vec look(double x, double y) const { return turn * unit({ (x - cx) / focal, (y - cy) / focal, 1.0 }); }
    bool see(const Vec &w, double &x, double &y) const
    {
        const double z = turn.v[0][2] * w.x + turn.v[1][2] * w.y + turn.v[2][2] * w.z;
        if (z < 0.1) return false;
        x = cx + focal * (turn.v[0][0] * w.x + turn.v[1][0] * w.y + turn.v[2][0] * w.z) / z;
        y = cy + focal * (turn.v[0][1] * w.x + turn.v[1][1] * w.y + turn.v[2][1] * w.z) / z;
        return true;
    }
    Vec middle() const { return axis(turn, 2); }
};

struct MapStar {
    Vec    at;
    double flux = 0;
    int    seen = 0;
};

class StarMap
{
public:
    explicit StarMap(double cell) : m_cell(cell) {}

    std::vector<MapStar> stars;

    int nearest(const Vec &at, double reach) const
    {
        int best = -1;
        double gap = reach;
        const std::int64_t x = part(at.x), y = part(at.y), z = part(at.z);
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                for (int k = -1; k <= 1; ++k) {
                    const auto found = m_cells.find(key(x + i, y + j, z + k));
                    if (found == m_cells.end()) continue;
                    for (const int s : found->second) {
                        const double d = apart(stars[(size_t)s].at, at);
                        if (d < gap) { gap = d; best = s; }
                    }
                }
        return best;
    }

    int add(const Vec &at, double flux)
    {
        stars.push_back({ at, flux, 1 });
        m_cells[key(part(at.x), part(at.y), part(at.z))].push_back((int)stars.size() - 1);
        return (int)stars.size() - 1;
    }

private:
    std::int64_t part(double v) const { return (std::int64_t)std::floor(v / m_cell); }
    static std::uint64_t key(std::int64_t x, std::int64_t y, std::int64_t z)
    {
        return (std::uint64_t)x * 0x9E3779B97F4A7C15ULL ^ (std::uint64_t)y * 0xC2B2AE3D27D4EB4FULL ^ (std::uint64_t)z * 0x165667B19E3779F9ULL;
    }

    double m_cell;
    std::unordered_map<std::uint64_t, std::vector<int>> m_cells;
};

struct Pair { int star; int map; };

struct Found {
    bool   ok = false;
    Camera camera;
    std::vector<Pair> pairs;
};

Vec skyVector(const SkyPlacement::Pointing &p)
{
    const double ra = p.ra * kRad, dec = p.dec * kRad;
    return { std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec) };
}

Mat eastNorth(const Vec &s)
{
    const double flat = std::hypot(s.x, s.y);
    const Vec east = flat < 1e-12 ? Vec { 0, 1, 0 } : Vec { -s.y / flat, s.x / flat, 0 };
    const Vec north { -s.z * (flat < 1e-12 ? 1 : s.x / flat), -s.z * (flat < 1e-12 ? 0 : s.y / flat), flat };
    return columns(east, north, s);
}

Mat cameraOnSky(const SkyPlacement::Pointing &p)
{
    const Mat local = eastNorth(skyVector(p));
    const Vec east = axis(local, 0), north = axis(local, 1), out = axis(local, 2);
    const double det = p.cd[0][0] * p.cd[1][1] - p.cd[0][1] * p.cd[1][0];
    const Vec x = unit(east * p.cd[0][0] + north * p.cd[1][0]);
    const Vec side { out.y * x.z - out.z * x.y, out.z * x.x - out.x * x.z, out.x * x.y - out.y * x.x };
    return columns(x, side * (det < 0 ? -1.0 : 1.0), out);
}

double focalOf(const SkyPlacement::Pointing &p, int width, int height)
{
    const double det = std::abs(p.cd[0][0] * p.cd[1][1] - p.cd[0][1] * p.cd[1][0]);
    if (!p.ok || det < 1e-18) return 100.0 * std::max(width, height);
    return 1.0 / (std::sqrt(det) * kRad);
}

struct Compass {
    bool known = false;
    bool measured = false;
    Mat  skyToWorld;
};

Compass readCompass(const std::vector<Shot> &shots, const std::vector<Camera> &cameras, const std::vector<char> &placed, int reference, double field)
{
    Compass compass;
    const SkyPlacement::Pointing &first = shots[(size_t)reference].pointing;
    if (first.ok) compass.skyToWorld = cameras[(size_t)reference].turn * flipped(cameraOnSky(first));
    compass.known = first.ok && first.rotationKnown;
    if (compass.known) return compass;

    std::vector<std::pair<Vec, Vec>> ties;
    Vec sum;
    for (size_t i = 0; i < shots.size(); ++i)
        if (placed[i] == 1 && shots[i].pointing.ok) {
            ties.push_back({ skyVector(shots[i].pointing), cameras[i].middle() });
            sum = sum + ties.back().second;
        }
    if (ties.size() < 2) return compass;
    const Vec middle = unit(sum);
    double wide = 0;
    for (const auto &t : ties) wide = std::max(wide, apart(t.second, middle));
    if (wide < 0.1 * field) return compass;

    const bool mirroredHeader = first.ok && first.cd[0][0] * first.cd[1][1] - first.cd[0][1] * first.cd[1][0] < 0;
    double bestMiss = std::numeric_limits<double>::max();
    for (const bool mirror : { mirroredHeader, !mirroredHeader }) {
        std::vector<double> weight(ties.size(), 1.0);
        Mat turn;
        double miss = 0;
        for (int round = 0; round < 4; ++round) {
            Spread spread;
            for (size_t i = 0; i < ties.size(); ++i) {
                Vec s = ties[i].first;
                if (mirror) s.z = -s.z;
                add(spread, s, ties[i].second, weight[i]);
            }
            turn = bestTurn(spread);
            if (mirror) for (int r = 0; r < 3; ++r) turn.v[r][2] = -turn.v[r][2];
            std::vector<double> misses;
            for (const auto &t : ties) misses.push_back(apart(turn * t.first, t.second));
            std::vector<double> sorted = misses;
            std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
            miss = sorted[sorted.size() / 2];
            for (size_t i = 0; i < ties.size(); ++i) {
                const double r = misses[i] / (3 * miss + 1e-9);
                weight[i] = 1 / (1 + r * r);
            }
        }
        if (miss < bestMiss * 0.7 - 1e-9) { bestMiss = miss; compass.skyToWorld = turn; }
    }
    compass.known = compass.measured = true;
    return compass;
}

Mat predict(const Compass &compass, const SkyPlacement::Pointing &wanted, const Camera &neighbour)
{
    if (wanted.rotationKnown) return compass.skyToWorld * cameraOnSky(wanted);
    const Mat toSky = flipped(compass.skyToWorld);
    const Mat near = toSky * neighbour.turn;
    const Mat local = flipped(eastNorth(axis(near, 2))) * near;
    return compass.skyToWorld * eastNorth(skyVector(wanted)) * local;
}

Camera settle(const Camera &start, const std::vector<StarPoint> &stars, const std::vector<Pair> &pairs, const StarMap &map)
{
    Camera frame = start;
    frame.turn = Mat();
    Spread spread;
    for (const Pair &p : pairs) {
        const StarPoint &s = stars[(size_t)p.star];
        add(spread, frame.look(s.x, s.y), map.stars[(size_t)p.map].at);
    }
    frame.turn = bestTurn(spread);
    return frame;
}

Found tryView(const Shot &shot, const Camera &guess, const StarMap &map, const std::vector<int> &close, int width, int height, bool thorough, const Canceled &canceled)
{
    Found found;
    std::vector<StarPoint> view;
    std::vector<int> which;
    const double margin = 0.1 * std::min(width, height);
    for (const int s : close) {
        double x, y;
        if (!guess.see(map.stars[(size_t)s].at, x, y)) continue;
        if (x < -margin || y < -margin || x > width + margin || y > height + margin) continue;
        view.push_back({ x, y, map.stars[(size_t)s].flux });
        which.push_back(s);
    }
    if (view.size() < 6) return found;
    std::vector<int> order(view.size());
    std::iota(order.begin(), order.end(), 0);
    const size_t keep = std::min<size_t>(order.size(), std::max<size_t>(60, shot.stars.size()));
    std::partial_sort(order.begin(), order.begin() + keep, order.end(), [&](int a, int b) { return view[(size_t)a].flux > view[(size_t)b].flux; });
    std::vector<StarPoint> bright;
    std::vector<int> brightMap;
    for (size_t i = 0; i < keep; ++i) { bright.push_back(view[(size_t)order[i]]); brightMap.push_back(which[(size_t)order[i]]); }

    Transform t = estimateTransform(bright, shot.stars, thorough, canceled);
    if (canceled()) return found;
    if (!t.ok) {
        const Offset o = matchOffset(bright, shot.stars);
        if (!o.ok) return found;
        t.ok = true; t.tx = o.dx; t.ty = o.dy;
    }
    std::vector<Pair> pairs;
    for (size_t b = 0; b < bright.size(); ++b) {
        const double x = t.a * bright[b].x + t.b * bright[b].y + t.tx, y = t.c * bright[b].x + t.d * bright[b].y + t.ty;
        int best = -1;
        double gap = 9.0;
        for (size_t s = 0; s < shot.stars.size(); ++s) {
            const double dx = shot.stars[s].x - x, dy = shot.stars[s].y - y;
            if (dx * dx + dy * dy < gap) { gap = dx * dx + dy * dy; best = (int)s; }
        }
        if (best >= 0) pairs.push_back({ best, brightMap[b] });
    }
    if (pairs.size() < 4) return found;
    const double size = std::sqrt(std::abs(t.a * t.d - t.b * t.c));
    Camera camera = guess;
    if (std::abs(size - 1.0) > 0.01) camera.focal *= size;
    int expected = 0;
    for (int round = 0; round < 4; ++round) {
        camera = settle(camera, shot.stars, pairs, map);
        const double reach = round == 0 ? 6.0 : round == 1 ? 4.0 : 2.5;
        pairs.clear();
        for (size_t s = 0; s < shot.stars.size(); ++s) {
            const int hit = map.nearest(camera.look(shot.stars[s].x, shot.stars[s].y), reach / camera.focal);
            if (hit >= 0) pairs.push_back({ (int)s, hit });
        }
        if (pairs.size() < 5) return found;
    }
    for (const StarPoint &s : bright) {
        const double x = t.a * s.x + t.b * s.y + t.tx, y = t.c * s.x + t.d * s.y + t.ty;
        if (x > 3 && y > 3 && x < width - 3 && y < height - 3) ++expected;
    }
    expected = std::min(expected, (int)shot.stars.size());
    if ((int)pairs.size() < std::max(6, expected / 5)) return found;
    found.camera = settle(camera, shot.stars, pairs, map);
    found.pairs = std::move(pairs);
    found.ok = true;
    return found;
}

bool solve(double *m, double *rhs, int n)
{
    for (int col = 0; col < n; ++col) {
        int best = col;
        for (int r = col + 1; r < n; ++r) if (std::abs(m[r * n + col]) > std::abs(m[best * n + col])) best = r;
        if (std::abs(m[best * n + col]) < 1e-12) return false;
        if (best != col) {
            for (int c = 0; c < n; ++c) std::swap(m[col * n + c], m[best * n + c]);
            std::swap(rhs[col], rhs[best]);
        }
        for (int r = 0; r < n; ++r) {
            if (r == col) continue;
            const double f = m[r * n + col] / m[col * n + col];
            for (int c = col; c < n; ++c) m[r * n + c] -= f * m[col * n + c];
            rhs[r] -= f * rhs[col];
        }
    }
    for (int i = 0; i < n; ++i) rhs[i] /= m[i * n + i];
    return true;
}

View through(const Camera &frame, const Camera &canvas)
{
    const Mat turn = flipped(frame.turn) * canvas.turn;
    Mat in, out;
    in.v[0][0] = in.v[1][1] = 1 / canvas.focal; in.v[0][2] = -canvas.cx / canvas.focal; in.v[1][2] = -canvas.cy / canvas.focal;
    out.v[0][0] = out.v[1][1] = frame.focal; out.v[0][2] = frame.cx; out.v[1][2] = frame.cy;
    const Mat whole = out * turn * in;
    View v;
    v.ok = true;
    for (int i = 0; i < 9; ++i) v.m[i] = whole.v[i / 3][i % 3] / whole.v[2][2];
    return v;
}

void correct(View &view, const Shot &shot, const std::vector<Pair> &pairs, const StarMap &map, const Camera &canvas, int width, int height)
{
    double m[9] = {}, bx[3] = {}, by[3] = {};
    const double unitSize = 0.5 * std::max(width, height);
    int used = 0;
    double lowX = 1e9, highX = -1e9, lowY = 1e9, highY = -1e9;
    for (const Pair &p : pairs) {
        const MapStar &star = map.stars[(size_t)p.map];
        double cx, cy, x, y;
        if (star.seen < 2 || !canvas.see(star.at, cx, cy)) continue;
        view.at(cx, cy, x, y);
        const StarPoint &s = shot.stars[(size_t)p.star];
        const double row[3] = { (x - width / 2.0) / unitSize, (y - height / 2.0) / unitSize, 1.0 };
        if (std::hypot(s.x - x, s.y - y) > 2.5) continue;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) m[i * 3 + j] += row[i] * row[j];
            bx[i] += row[i] * (s.x - x);
            by[i] += row[i] * (s.y - y);
        }
        lowX = std::min(lowX, x); highX = std::max(highX, x); lowY = std::min(lowY, y); highY = std::max(highY, y);
        ++used;
    }
    if (used < 20 || highX - lowX < 0.5 * width || highY - lowY < 0.5 * height) return;
    m[0] += 5; m[4] += 5; m[8] += 1;
    double copy[9];
    std::copy(m, m + 9, copy);
    if (!solve(m, bx, 3) || !solve(copy, by, 3)) return;
    Mat fix;
    fix.v[0][0] = 1 + bx[0] / unitSize; fix.v[0][1] = bx[1] / unitSize; fix.v[0][2] = bx[2] - (bx[0] * width + bx[1] * height) / 2.0 / unitSize;
    fix.v[1][0] = by[0] / unitSize; fix.v[1][1] = 1 + by[1] / unitSize; fix.v[1][2] = by[2] - (by[0] * width + by[1] * height) / 2.0 / unitSize;
    Mat old;
    for (int i = 0; i < 9; ++i) old.v[i / 3][i % 3] = view.m[i];
    const Mat done = fix * old;
    for (int i = 0; i < 9; ++i) view.m[i] = done.v[i / 3][i % 3] / done.v[2][2];
}

}

bool View::inverse(View &out) const
{
    const double c0 = m[4] * m[8] - m[5] * m[7], c1 = m[5] * m[6] - m[3] * m[8], c2 = m[3] * m[7] - m[4] * m[6];
    const double det = m[0] * c0 + m[1] * c1 + m[2] * c2;
    if (std::abs(det) < 1e-12) return false;
    const double r[9] = { c0, m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                          c1, m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                          c2, m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3] };
    for (int i = 0; i < 9; ++i) out.m[i] = r[i] / det;
    out.ok = true;
    return true;
}

Layout place(const std::vector<Shot> &shots, int reference, int width, int height, bool usePointing,
             const Progress &progress, const Canceled &canceled)
{
    const int count = (int)shots.size();
    Layout layout;
    layout.views.resize((size_t)count);
    std::vector<Camera> cameras((size_t)count);
    std::vector<char> placed((size_t)count, 0);
    std::vector<std::vector<Pair>> pairs((size_t)count);
    for (int i = 0; i < count; ++i) {
        cameras[(size_t)i].focal = focalOf(shots[(size_t)i].pointing, width, height);
        cameras[(size_t)i].cx = (width - 1) / 2.0;
        cameras[(size_t)i].cy = (height - 1) / 2.0;
    }
    const double focal = cameras[(size_t)reference].focal;
    const double field = std::min(width, height) / focal, diagonal = std::hypot(width, height) / focal;
    StarMap map(6.0 / focal);

    struct Spot { Vec world; Vec sky; int shot; };
    std::vector<Spot> spots;
    const auto settleIn = [&](int i, Found &&found) {
        cameras[(size_t)i] = found.camera;
        placed[(size_t)i] = 1;
        const Shot &shot = shots[(size_t)i];
        std::vector<int> match(shot.stars.size(), -1);
        for (const Pair &p : found.pairs) match[(size_t)p.star] = p.map;
        for (size_t s = 0; s < shot.stars.size(); ++s) {
            const Vec at = found.camera.look(shot.stars[s].x, shot.stars[s].y);
            int hit = match[s] >= 0 ? match[s] : map.nearest(at, 2.5 / focal);
            if (hit >= 0) {
                MapStar &star = map.stars[(size_t)hit];
                ++star.seen;
                star.at = unit(star.at * (star.seen - 1.0) + at);
                star.flux += (shot.stars[s].flux - star.flux) / star.seen;
            } else {
                hit = map.add(at, shot.stars[s].flux);
            }
            pairs[(size_t)i].push_back({ (int)s, hit });
        }
        const Vec middle = found.camera.middle();
        if (std::none_of(spots.begin(), spots.end(), [&](const Spot &s) { return apart(s.world, middle) < 0.08 * field; }))
            spots.push_back({ middle, shot.pointing.ok ? skyVector(shot.pointing) : Vec(), i });
    };
    settleIn(reference, { true, cameras[(size_t)reference], {} });

    std::vector<int> tries((size_t)count, 0), compared((size_t)count, 0);
    int done = 1, stage = 0;
    const double reaches[4] = { 0.5, 1.0, 1.8, 1e9 };
    while (stage < 4) {
        if (canceled()) return layout;
        progress(done, count);
        const Compass compass = readCompass(shots, cameras, placed, reference, field);
        std::vector<int> wave;
        std::vector<std::vector<int>> neighbours((size_t)count);
        for (int i = 0; i < count; ++i) {
            if (placed[(size_t)i] || shots[(size_t)i].stars.size() < 6 || (shots[(size_t)i].pointing.ok && tries[(size_t)i] > stage + 2)) continue;
            const Shot &shot = shots[(size_t)i];
            std::vector<std::pair<double, int>> near;
            const bool aim = shot.pointing.ok;
            const Vec sky = aim ? skyVector(shot.pointing) : Vec();
            for (int s = 0; s < (int)spots.size(); ++s)
                near.push_back({ aim && shots[(size_t)spots[(size_t)s].shot].pointing.ok ? apart(spots[(size_t)s].sky, sky) : 0.0, s });
            if (!aim) {
                std::reverse(near.begin(), near.end());
                if (stage < 3) near.resize(near.size() - std::min<size_t>(near.size(), (size_t)compared[(size_t)i]));
                compared[(size_t)i] = (int)spots.size();
            }
            const size_t most = aim ? std::min<size_t>(near.size(), stage < 3 ? 2 : 6) : near.size();
            if (aim) std::partial_sort(near.begin(), near.begin() + most, near.end());
            if (near.empty() || near.front().first > reaches[stage] * field) continue;
            for (size_t k = 0; k < most; ++k) neighbours[(size_t)i].push_back(spots[(size_t)near[k].second].shot);
            wave.push_back(i);
        }
        std::vector<Found> found((size_t)count);
        QtConcurrent::blockingMap(&Workers::parts(), wave, [&](const int &i) {
            if (canceled()) return;
            const Shot &shot = shots[(size_t)i];
            std::vector<Camera> guesses;
            const auto guess = [&](const Mat &turn) { Camera c = cameras[(size_t)i]; c.turn = turn; guesses.push_back(c); };
            if (compass.known && shot.pointing.ok)
                guess(predict(compass, shot.pointing, cameras[(size_t)neighbours[(size_t)i].front()]));
            for (const int n : neighbours[(size_t)i]) guess(cameras[(size_t)n].turn);
            for (const bool thorough : { false, true }) {
                if (thorough && stage < (shot.pointing.ok ? 2 : 3)) break;
                for (const Camera &c : guesses) {
                    if (canceled()) return;
                    std::vector<int> close;
                    const Vec middle = c.middle();
                    for (int s = 0; s < (int)map.stars.size(); ++s)
                        if (apart(map.stars[(size_t)s].at, middle) < 0.65 * diagonal * focal / c.focal) close.push_back(s);
                    found[(size_t)i] = tryView(shot, c, map, close, width, height, thorough, canceled);
                    if (found[(size_t)i].ok) return;
                }
            }
        });
        if (canceled()) return layout;
        int gained = 0;
        for (const int i : wave) {
            if (found[(size_t)i].ok) { settleIn(i, std::move(found[(size_t)i])); ++gained; }
            else ++tries[(size_t)i];
        }
        done += gained;
        if (!gained) ++stage;
        else if (stage > 0 && stage < 3) stage = 0;
    }

    for (int round = 0; round < 40; ++round) {
        if (canceled()) return layout;
        std::vector<Vec> sums(map.stars.size());
        std::vector<int> seen(map.stars.size(), 0);
        for (int i = 0; i < count; ++i) {
            if (!placed[(size_t)i]) continue;
            for (const Pair &p : pairs[(size_t)i]) {
                const StarPoint &s = shots[(size_t)i].stars[(size_t)p.star];
                const Vec at = cameras[(size_t)i].look(s.x, s.y);
                if (round > 0 && apart(at, map.stars[(size_t)p.map].at) > 2.5 / focal) continue;
                sums[(size_t)p.map] = sums[(size_t)p.map] + at;
                ++seen[(size_t)p.map];
            }
        }
        for (size_t s = 0; s < map.stars.size(); ++s)
            if (seen[s] > 0) { map.stars[s].at = unit(sums[s]); map.stars[s].seen = seen[s]; }
        std::vector<int> order((size_t)count);
        std::iota(order.begin(), order.end(), 0);
        QtConcurrent::blockingMap(&Workers::parts(), order, [&](const int &i) {
            if (canceled() || !placed[(size_t)i] || i == reference) return;
            std::vector<Pair> firm;
            for (const Pair &p : pairs[(size_t)i]) {
                const StarPoint &s = shots[(size_t)i].stars[(size_t)p.star];
                const MapStar &star = map.stars[(size_t)p.map];
                if (star.seen > 1 && apart(cameras[(size_t)i].look(s.x, s.y), star.at) < 2.5 / focal) firm.push_back(p);
            }
            if (firm.size() >= 5) cameras[(size_t)i] = settle(cameras[(size_t)i], shots[(size_t)i].stars, firm, map);
        });
    }

    std::vector<float> misses;
    for (int i = 0; i < count; ++i)
        if (placed[(size_t)i])
            for (const Pair &p : pairs[(size_t)i])
                if (map.stars[(size_t)p.map].seen > 1)
                    misses.push_back((float)(apart(cameras[(size_t)i].look(shots[(size_t)i].stars[(size_t)p.star].x, shots[(size_t)i].stars[(size_t)p.star].y),
                                                   map.stars[(size_t)p.map].at) * focal));
    if (!misses.empty()) {
        std::nth_element(misses.begin(), misses.begin() + misses.size() / 2, misses.end());
        layout.typicalMiss = misses[misses.size() / 2];
    }

    layout.byStars = (int)std::count(placed.begin(), placed.end(), 1);
    if (usePointing && shots[(size_t)reference].pointing.ok) {
        const Compass compass = readCompass(shots, cameras, placed, reference, field);
        bool gained = true;
        for (size_t from = 0; gained;) {
            gained = false;
            const size_t until = spots.size();
            for (int i = 0; i < count; ++i) {
                if (canceled()) return layout;
                const Shot &shot = shots[(size_t)i];
                if (placed[(size_t)i] || !shot.pointing.ok) continue;
                const Vec sky = skyVector(shot.pointing);
                double gap = std::numeric_limits<double>::max(), fresh = gap;
                int nearest = -1;
                for (size_t s = 0; s < until; ++s) {
                    if (!shots[(size_t)spots[s].shot].pointing.ok) continue;
                    const double d = apart(spots[s].sky, sky);
                    if (placed[(size_t)spots[s].shot] == 1) fresh = std::min(fresh, d);
                    if (s >= from && d < gap) { gap = d; nearest = spots[s].shot; }
                }
                if (nearest < 0 || fresh < 0.75 * field || gap > 1.5 * diagonal) continue;
                cameras[(size_t)i].turn = predict(compass, shot.pointing, cameras[(size_t)nearest]);
                placed[(size_t)i] = 2;
                spots.push_back({ cameras[(size_t)i].middle(), sky, i });
                gained = true;
                ++layout.byPointing;
                layout.guessedRotation = layout.guessedRotation || !compass.known;
            }
            from = until;
        }
    }
    layout.leftOut = count - layout.byStars - layout.byPointing;

    Camera canvas = cameras[(size_t)reference];
    Vec low { 1e9, 1e9, 1e9 }, high { -1e9, -1e9, -1e9 };
    for (int i = 0; i < count; ++i) {
        if (!placed[(size_t)i]) continue;
        const Vec m = cameras[(size_t)i].middle();
        low = { std::min(low.x, m.x), std::min(low.y, m.y), std::min(low.z, m.z) };
        high = { std::max(high.x, m.x), std::max(high.y, m.y), std::max(high.z, m.z) };
    }
    const Vec middle = unit((low + high) * 0.5), was = canvas.middle();
    const Vec across { was.y * middle.z - was.z * middle.y, was.z * middle.x - was.x * middle.z, was.x * middle.y - was.y * middle.x };
    const double c = dot(was, middle);
    if (c > -0.9) {
        const double k = 1 / (1 + c);
        Mat swing;
        swing.v[0][0] = c + k * across.x * across.x; swing.v[0][1] = k * across.x * across.y - across.z; swing.v[0][2] = k * across.x * across.z + across.y;
        swing.v[1][0] = k * across.x * across.y + across.z; swing.v[1][1] = c + k * across.y * across.y; swing.v[1][2] = k * across.y * across.z - across.x;
        swing.v[2][0] = k * across.x * across.z - across.y; swing.v[2][1] = k * across.y * across.z + across.x; swing.v[2][2] = c + k * across.z * across.z;
        canvas.turn = swing * canvas.turn;
    }
    double homeX, homeY;
    if (!canvas.see(was, homeX, homeY)) return layout;
    canvas.cx += cameras[(size_t)reference].cx - homeX;
    canvas.cy += cameras[(size_t)reference].cy - homeY;

    double minX = 1e18, minY = 1e18, maxX = -1e18, maxY = -1e18;
    for (int i = 0; i < count; ++i) {
        if (!placed[(size_t)i]) continue;
        for (int k = 0; k < 4; ++k) {
            double x, y;
            if (!canvas.see(cameras[(size_t)i].look(k & 1 ? width - 1 : 0, k & 2 ? height - 1 : 0), x, y)) { placed[(size_t)i] = 0; ++layout.leftOut; break; }
            minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
        }
    }
    minX = std::floor(minX + 1e-3); minY = std::floor(minY + 1e-3);
    canvas.cx -= minX; canvas.cy -= minY;
    layout.middleX = canvas.cx; layout.middleY = canvas.cy;
    layout.width = (int)std::ceil(maxX - minX - 1e-3) + 1;
    layout.height = (int)std::ceil(maxY - minY - 1e-3) + 1;
    for (int i = 0; i < count; ++i) {
        if (!placed[(size_t)i]) continue;
        layout.views[(size_t)i] = through(cameras[(size_t)i], canvas);
        if (placed[(size_t)i] == 1) correct(layout.views[(size_t)i], shots[(size_t)i], pairs[(size_t)i], map, canvas, width, height);
    }
    progress(count, count);
    return layout;
}

std::vector<int> weakest(const std::vector<View> &views, const std::vector<double> &scores, int width, int height,
                         int canvasWidth, int canvasHeight, int keepPercent, int reference)
{
    const double cell = std::max(1.0, std::min(width, height) / 24.0);
    const int across = (int)std::ceil(canvasWidth / cell), down = (int)std::ceil(canvasHeight / cell);
    std::vector<int> photos((size_t)std::max(0, across * down), 0);
    std::vector<std::vector<int>> seen(views.size());
    std::vector<int> worstFirst;
    int placed = 0;
    for (size_t i = 0; i < views.size(); ++i) {
        View back;
        if (!views[i].ok || !views[i].inverse(back)) continue;
        ++placed;
        if (scores[i] >= 0.0 && (int)i != reference) worstFirst.push_back((int)i);
        double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
        for (int k = 0; k < 4; ++k) {
            double x, y;
            back.at(k & 1 ? width : 0, k & 2 ? height : 0, x, y);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        for (int gy = std::max(0, (int)(y0 / cell)); gy <= std::min(down - 1, (int)(y1 / cell)); ++gy)
            for (int gx = std::max(0, (int)(x0 / cell)); gx <= std::min(across - 1, (int)(x1 / cell)); ++gx) {
                double x, y;
                views[i].at((gx + 0.5) * cell, (gy + 0.5) * cell, x, y);
                if (x < 0 || y < 0 || x >= width || y >= height) continue;
                seen[i].push_back(gy * across + gx);
                ++photos[(size_t)(gy * across + gx)];
            }
    }
    std::vector<int> least(photos.size());
    for (size_t k = 0; k < photos.size(); ++k)
        least[k] = std::min(photos[k], std::max(3, (int)std::lround(photos[k] * keepPercent / 100.0)));
    std::stable_sort(worstFirst.begin(), worstFirst.end(), [&](int a, int b) { return scores[(size_t)a] < scores[(size_t)b]; });
    const size_t most = (size_t)std::min(placed * (100 - keepPercent) / 100, std::max(0, placed - 2));
    std::vector<int> out;
    for (const int i : worstFirst) {
        if (out.size() >= most) break;
        const std::vector<int> &places = seen[(size_t)i];
        if (std::any_of(places.begin(), places.end(), [&](int k) { return photos[(size_t)k] <= least[(size_t)k]; })) continue;
        for (const int k : places) --photos[(size_t)k];
        out.push_back(i);
    }
    return out;
}

std::vector<std::vector<Tilt>> level(const std::vector<Sky> &skies, const Layout &layout, int channels, bool gradients,
                                     const Progress &progress, const Canceled &canceled)
{
    const size_t count = skies.size();
    std::vector<std::vector<Tilt>> result(count, std::vector<Tilt>((size_t)channels));
    double cell = 0;
    for (const Sky &s : skies) cell = std::max(cell, s.cell);
    if (cell <= 0) return result;
    const int across = (int)std::ceil(layout.width / cell), down = (int)std::ceil(layout.height / cell);
    const double half = 0.5 * std::max(layout.width, layout.height);

    struct Sample { int cell; float u, v; float level[3]; float weight; };
    std::vector<std::vector<Sample>> samples(count);
    std::vector<int> order(count);
    std::iota(order.begin(), order.end(), 0);
    QtConcurrent::blockingMap(&Workers::parts(), order, [&](const int &i) {
        if (canceled()) return;
        const Sky &sky = skies[(size_t)i];
        const View &view = layout.views[(size_t)i];
        View back;
        if (!view.ok || sky.levels.empty() || !view.inverse(back)) return;
        double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18;
        for (int k = 0; k < 4; ++k) {
            double x, y;
            back.at(k & 1 ? sky.across * sky.cell : 0, k & 2 ? sky.down * sky.cell : 0, x, y);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        for (int gy = std::max(0, (int)(y0 / cell)); gy <= std::min(down - 1, (int)(y1 / cell)); ++gy)
            for (int gx = std::max(0, (int)(x0 / cell)); gx <= std::min(across - 1, (int)(x1 / cell)); ++gx) {
                const double ox = (gx + 0.5) * cell - 0.5, oy = (gy + 0.5) * cell - 0.5;
                double x, y;
                view.at(ox, oy, x, y);
                const double cx = (x + 0.5) / sky.cell - 0.5, cy = (y + 0.5) / sky.cell - 0.5;
                if (cx < 0 || cy < 0 || cx > sky.across - 1 || cy > sky.down - 1) continue;
                const int ix = std::min((int)cx, sky.across - 2), iy = std::min((int)cy, sky.down - 2);
                if (ix < 0 || iy < 0) continue;
                const double fx = cx - ix, fy = cy - iy;
                Sample s { gy * across + gx, (float)(ox / half - 1), (float)(oy / half - 1), { 0, 0, 0 }, 1.0f };
                for (int c = 0; c < channels; ++c) {
                    const std::vector<float> &l = sky.levels[(size_t)c];
                    const size_t at = (size_t)iy * sky.across + ix;
                    s.level[c] = (float)((l[at] * (1 - fx) + l[at + 1] * fx) * (1 - fy) + (l[at + sky.across] * (1 - fx) + l[at + sky.across + 1] * fx) * fy);
                }
                samples[(size_t)i].push_back(s);
            }
    });

    std::vector<std::vector<Tilt>> plain;
    if (gradients) plain = level(skies, layout, channels, false, progress, canceled);
    if (canceled()) return result;
    const int terms = gradients ? 3 : 1;
    const size_t unknowns = count * terms;
    std::vector<double> sums((size_t)across * down), weights((size_t)across * down);
    for (int c = 0; c < channels; ++c) {
        for (auto &list : samples) for (Sample &s : list) s.weight = 1.0f;
        std::vector<double> answer(unknowns, 0.0);
        const auto valueOf = [&](const std::vector<double> &x, size_t i, const Sample &s) {
            const double *t = x.data() + i * terms;
            return gradients ? t[0] + t[1] * s.u + t[2] * s.v : t[0];
        };
        const auto spreadOut = [&](const auto &value, std::vector<double> &out) {
            std::fill(sums.begin(), sums.end(), 0.0);
            std::fill(weights.begin(), weights.end(), 0.0);
            for (size_t i = 0; i < count; ++i)
                for (const Sample &s : samples[i]) { sums[(size_t)s.cell] += s.weight * value(i, s); weights[(size_t)s.cell] += s.weight; }
            for (size_t k = 0; k < sums.size(); ++k) if (weights[k] > 0) sums[k] /= weights[k];
            QtConcurrent::blockingMap(&Workers::parts(), order, [&](const int &i) {
                double total[3] = {};
                for (const Sample &s : samples[(size_t)i]) {
                    const double r = s.weight * (value((size_t)i, s) - sums[(size_t)s.cell]);
                    total[0] += r; total[1] += r * s.u; total[2] += r * s.v;
                }
                for (int k = 0; k < terms; ++k) out[(size_t)i * terms + k] = total[k];
            });
        };
        for (int round = 0; round < 5; ++round) {
            if (canceled()) return result;
            progress(c * 5 + round, channels * 5);
            std::vector<double> diagonal(unknowns, 0.0), left(unknowns), step(unknowns), pushed(unknowns), eased(unknowns);
            for (size_t i = 0; i < count; ++i)
                for (const Sample &s : samples[i]) {
                    diagonal[i * terms] += s.weight;
                    if (gradients) { diagonal[i * terms + 1] += s.weight * s.u * s.u; diagonal[i * terms + 2] += s.weight * s.v * s.v; }
                }
            const auto ridge = [&](size_t k) { return (k % terms == 0 ? 1e-7 : 1e-4) * diagonal[k - k % terms] + 1e-9; };
            const auto apply = [&](const std::vector<double> &x, std::vector<double> &out) {
                spreadOut([&](size_t i, const Sample &s) { return valueOf(x, i, s); }, out);
                for (size_t k = 0; k < unknowns; ++k) out[k] += ridge(k) * x[k];
            };
            spreadOut([&](size_t i, const Sample &s) { return -(double)s.level[c] - valueOf(answer, i, s); }, left);
            for (size_t k = 0; k < unknowns; ++k) left[k] -= ridge(k) * answer[k];
            double size = 0;
            for (size_t k = 0; k < unknowns; ++k) { eased[k] = left[k] / (diagonal[k] + ridge(k)); size += left[k] * eased[k]; }
            step = eased;
            const double enough = size * 1e-12;
            for (int turn = 0; turn < 300 && size > enough && size > 1e-20; ++turn) {
                if (canceled()) return result;
                apply(step, pushed);
                const double along = std::inner_product(step.begin(), step.end(), pushed.begin(), 0.0);
                if (along <= 0) break;
                const double k = size / along;
                double next = 0;
                for (size_t j = 0; j < unknowns; ++j) {
                    answer[j] += k * step[j];
                    left[j] -= k * pushed[j];
                    eased[j] = left[j] / (diagonal[j] + ridge(j));
                    next += left[j] * eased[j];
                }
                for (size_t j = 0; j < unknowns; ++j) step[j] = eased[j] + next / size * step[j];
                size = next;
            }
            std::fill(sums.begin(), sums.end(), 0.0);
            std::fill(weights.begin(), weights.end(), 0.0);
            for (size_t i = 0; i < count; ++i)
                for (const Sample &s : samples[i]) { sums[(size_t)s.cell] += s.weight * (s.level[c] + valueOf(answer, i, s)); weights[(size_t)s.cell] += s.weight; }
            std::vector<float> misses;
            const auto miss = [&](size_t i, const Sample &s) { return s.level[c] + valueOf(answer, i, s) - sums[(size_t)s.cell] / std::max(1e-12, weights[(size_t)s.cell]); };
            for (size_t i = 0; i < count; ++i) for (const Sample &s : samples[i]) misses.push_back((float)std::abs(miss(i, s)));
            if (misses.empty()) break;
            std::nth_element(misses.begin(), misses.begin() + misses.size() / 2, misses.end());
            const double usual = std::max(1e-6, 1.4826 * misses[misses.size() / 2]);
            for (size_t i = 0; i < count; ++i)
                for (Sample &s : samples[i]) { const double r = miss(i, s) / (3 * usual); s.weight = (float)(1 / (1 + r * r)); }
        }
        double lean[3] = {};
        if (gradients) {
            std::fill(sums.begin(), sums.end(), 0.0);
            std::fill(weights.begin(), weights.end(), 0.0);
            for (size_t i = 0; i < count; ++i)
                for (const Sample &s : samples[i]) { sums[(size_t)s.cell] += s.weight * (s.level[c] + valueOf(answer, i, s)); weights[(size_t)s.cell] += s.weight; }
            std::vector<double> trust(sums.size(), 1.0);
            for (int round = 0; round < 12; ++round) {
                double m[9] = {}, right[3] = {};
                std::vector<float> misses(sums.size());
                for (size_t k = 0; k < sums.size(); ++k) {
                    if (weights[k] <= 0) continue;
                    const double row[3] = { 1.0, ((k % across + 0.5) * cell - 0.5) / half - 1, ((k / across + 0.5) * cell - 0.5) / half - 1 };
                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) m[i * 3 + j] += trust[k] * row[i] * row[j];
                        right[i] += trust[k] * row[i] * sums[k] / weights[k];
                    }
                }
                if (!solve(m, right, 3)) break;
                std::copy(right, right + 3, lean);
                std::vector<float> sizes;
                for (size_t k = 0; k < sums.size(); ++k) {
                    if (weights[k] <= 0) continue;
                    misses[k] = (float)(sums[k] / weights[k] - lean[0] - lean[1] * (((k % across + 0.5) * cell - 0.5) / half - 1) - lean[2] * (((k / across + 0.5) * cell - 0.5) / half - 1));
                    sizes.push_back(std::abs(misses[k]));
                }
                std::nth_element(sizes.begin(), sizes.begin() + sizes.size() / 2, sizes.end());
                const double usual = std::max(1e-6, 1.4826 * sizes[sizes.size() / 2]);
                for (size_t k = 0; k < sums.size(); ++k) {
                    const double r = misses[k] / (misses[k] > 0 ? usual : 3 * usual);
                    trust[k] = 1 / (1 + r * r);
                }
            }
        }
        double keep = 0.0;
        if (gradients) {
            const auto usual = [&](const auto &value) {
                std::fill(sums.begin(), sums.end(), 0.0);
                std::fill(weights.begin(), weights.end(), 0.0);
                for (size_t i = 0; i < count; ++i)
                    for (const Sample &s : samples[i]) { sums[(size_t)s.cell] += s.level[c] + value(i, s); weights[(size_t)s.cell] += 1.0; }
                std::vector<float> levels;
                for (size_t k = 0; k < sums.size(); ++k) if (weights[k] > 0) levels.push_back((float)(sums[k] / weights[k]));
                if (levels.empty()) return 0.0;
                std::nth_element(levels.begin(), levels.begin() + levels.size() / 2, levels.end());
                return (double)levels[levels.size() / 2];
            };
            keep = usual([&](size_t i, const Sample &) { return plain[i][(size_t)c].level; })
                 - usual([&](size_t i, const Sample &s) { return valueOf(answer, i, s) - lean[1] * s.u - lean[2] * s.v; });
        }
        for (size_t i = 0; i < count; ++i) {
            double t[3] = { answer[i * terms], 0, 0 };
            if (gradients) { t[0] += keep; t[1] = answer[i * terms + 1] - lean[1]; t[2] = answer[i * terms + 2] - lean[2]; }
            Tilt &tilt = result[i][(size_t)c];
            tilt.level = gradients ? t[0] - t[1] - t[2] : t[0];
            if (gradients) { tilt.x = t[1] / half; tilt.y = t[2] / half; }
        }
    }
    return result;
}

}
