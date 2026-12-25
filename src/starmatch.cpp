#include "starmatch.h"

#include <QHash>
#include <algorithm>
#include <cmath>

Offset matchOffset(const std::vector<StarPoint> &ref, const std::vector<StarPoint> &frm)
{
    Offset result;
    const int K = 40;
    const int nr = std::min<int>((int)ref.size(), K);
    const int nf = std::min<int>((int)frm.size(), K);
    if (nr < 4 || nf < 4)
        return result;

    auto key = [](int dx, int dy) -> qint64 {
        return ((qint64)(dx + 100000) << 20) | (qint64)(dy + 100000);
    };

    QHash<qint64, int> votes;
    votes.reserve(nr * nf);
    for (int i = 0; i < nr; ++i) {
        for (int j = 0; j < nf; ++j) {
            const int dx = (int)std::lround(frm[j].x - ref[i].x);
            const int dy = (int)std::lround(frm[j].y - ref[i].y);
            votes[key(dx, dy)]++;
        }
    }

    qint64 bestKey = 0;
    int    bestVotes = 0;
    for (auto it = votes.constBegin(); it != votes.constEnd(); ++it) {
        if (it.value() > bestVotes) { bestVotes = it.value(); bestKey = it.key(); }
    }

    if (bestVotes < 4 || bestVotes < nr / 4)
        return result;

    const int bdx = (int)((bestKey >> 20) & 0x1FFFFF) - 100000;
    const int bdy = (int)(bestKey & 0x1FFFFF) - 100000;

    double sumX = 0.0, sumY = 0.0;
    int    n = 0;
    for (int i = 0; i < nr; ++i) {
        for (int j = 0; j < nf; ++j) {
            const double dx = frm[j].x - ref[i].x;
            const double dy = frm[j].y - ref[i].y;
            if (std::abs(dx - bdx) <= 2.0 && std::abs(dy - bdy) <= 2.0) {
                sumX += dx; sumY += dy; ++n;
            }
        }
    }
    if (n == 0)
        return result;

    result.ok = true;
    result.dx = sumX / n;
    result.dy = sumY / n;
    return result;
}

static bool solve3x3(const double S[3][3], const double rhs[3], double out[3])
{
    double m[3][4];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) m[i][j] = S[i][j];
        m[i][3] = rhs[i];
    }
    for (int col = 0; col < 3; ++col) {
        int piv = col;
        for (int r = col + 1; r < 3; ++r)
            if (std::abs(m[r][col]) > std::abs(m[piv][col])) piv = r;
        if (std::abs(m[piv][col]) < 1e-9) return false;
        for (int j = 0; j < 4; ++j) std::swap(m[col][j], m[piv][j]);
        for (int r = 0; r < 3; ++r) {
            if (r == col) continue;
            const double f = m[r][col] / m[col][col];
            for (int j = col; j < 4; ++j) m[r][j] -= f * m[col][j];
        }
    }
    for (int i = 0; i < 3; ++i) out[i] = m[i][3] / m[i][i];
    return true;
}

namespace {

class Nearby
{
public:
    Nearby(const std::vector<StarPoint> &stars, int count, double reach2)
        : m_stars(stars), m_reach2(reach2), m_cell(2.0 * std::sqrt(reach2))
    {
        const double reach = std::sqrt(reach2) + 1e-6;
        double x1 = stars[0].x, y1 = stars[0].y;
        m_x = x1; m_y = y1;
        for (int i = 1; i < count; ++i) {
            m_x = std::min(m_x, stars[i].x); x1 = std::max(x1, stars[i].x);
            m_y = std::min(m_y, stars[i].y); y1 = std::max(y1, stars[i].y);
        }
        m_x -= reach; m_y -= reach;
        m_across = (int)((x1 + reach - m_x) / m_cell) + 1;
        m_down = (int)((y1 + reach - m_y) / m_cell) + 1;
        m_first.assign((size_t)m_across * m_down, -1);
        for (int i = 0; i < count; ++i)
            for (int cy = part(stars[i].y - reach - m_y); cy <= part(stars[i].y + reach - m_y); ++cy)
                for (int cx = part(stars[i].x - reach - m_x); cx <= part(stars[i].x + reach - m_x); ++cx) {
                    int &first = m_first[(size_t)cy * m_across + cx];
                    m_links.push_back({ i, first });
                    first = (int)m_links.size() - 1;
                }
    }

    bool has(double x, double y) const
    {
        if (!(x >= m_x && y >= m_y)) return false;
        const double cx = (x - m_x) / m_cell, cy = (y - m_y) / m_cell;
        if (cx >= m_across || cy >= m_down) return false;
        for (int at = m_first[(size_t)cy * m_across + (size_t)cx]; at >= 0; at = m_links[(size_t)at].next) {
            const StarPoint &s = m_stars[(size_t)m_links[(size_t)at].star];
            const double dx = s.x - x, dy = s.y - y;
            if (dx * dx + dy * dy < m_reach2) return true;
        }
        return false;
    }

private:
    struct Link { int star; int next; };

    int part(double v) const { return std::max(0, (int)(v / m_cell)); }

    const std::vector<StarPoint> &m_stars;
    double m_reach2, m_cell, m_x = 0, m_y = 0;
    int m_across = 0, m_down = 0;
    std::vector<int> m_first;
    std::vector<Link> m_links;
};

}

Transform estimateTransform(const std::vector<StarPoint> &ref, const std::vector<StarPoint> &frm,
                            bool thorough, const std::function<bool()> &stop)
{
    Transform best;
    const int K = std::min<int>(thorough ? 60 : 25, std::min<int>((int)ref.size(), (int)frm.size()));
    if (K < 3)
        return best;

    struct Pair { int i, j; double dist; };
    auto buildPairs = [](const std::vector<StarPoint> &s, int k) {
        std::vector<Pair> p;
        p.reserve((size_t)k * (k - 1) / 2);
        for (int i = 0; i < k; ++i)
            for (int j = i + 1; j < k; ++j) {
                const double dx = s[j].x - s[i].x, dy = s[j].y - s[i].y;
                p.push_back({ i, j, std::sqrt(dx * dx + dy * dy) });
            }
        return p;
    };
    const std::vector<Pair> rp = buildPairs(ref, K);
    std::vector<Pair> fp = buildPairs(frm, K);
    std::sort(fp.begin(), fp.end(), [](const Pair &x, const Pair &y) { return x.dist < y.dist; });

    const double inlierTol2 = thorough ? 1.5 * 1.5 : 2.5 * 2.5;
    const int    minInliers = thorough ? 8 : std::max(5, K / 4);
    const int    acceptInliers = (int)(0.7 * K);
    const int    maxHypo = thorough ? 250000 : 40000;

    const Nearby near(frm, K, inlierTol2);

    int    bestInliers = 0;
    double bu = 1.0, bv = 0.0, btx = 0.0, bty = 0.0;
    int    hypo = 0;

    for (const Pair &r : rp) {
        if (r.dist < 5.0) continue;
        const double distTol = std::max(2.0, 0.02 * r.dist);
        int fi = (int)(std::lower_bound(fp.begin(), fp.end(), r.dist - distTol,
                       [](const Pair &p, double v) { return p.dist < v; }) - fp.begin());
        for (; fi < (int)fp.size() && fp[fi].dist <= r.dist + distTol; ++fi) {
            const Pair &f = fp[fi];
            for (int opt = 0; opt < 2; ++opt) {
                if (++hypo > maxHypo) { fi = (int)fp.size(); break; }
                if (stop && hypo % 1024 == 0 && stop()) return best;
                const StarPoint &P1 = ref[r.i], &P2 = ref[r.j];
                const StarPoint &Q1 = (opt == 0) ? frm[f.i] : frm[f.j];
                const StarPoint &Q2 = (opt == 0) ? frm[f.j] : frm[f.i];
                const double rx = P2.x - P1.x, ry = P2.y - P1.y;
                const double qx = Q2.x - Q1.x, qy = Q2.y - Q1.y;
                const double rr = rx * rx + ry * ry;
                if (rr < 1e-6) continue;
                const double u = (qx * rx + qy * ry) / rr;
                const double v = (qy * rx - qx * ry) / rr;
                const double scale2 = u * u + v * v;
                if (scale2 < (thorough ? 0.94 : 0.25) || scale2 > (thorough ? 1.06 : 4.0)) continue;
                const double tx = Q1.x - (u * P1.x - v * P1.y);
                const double ty = Q1.y - (v * P1.x + u * P1.y);

                int inl = 0;
                for (int s = 0; s < K && inl + K - s > bestInliers; ++s) {
                    const double X = u * ref[s].x - v * ref[s].y + tx;
                    const double Y = v * ref[s].x + u * ref[s].y + ty;
                    if (near.has(X, Y)) ++inl;
                }
                if (inl > bestInliers) {
                    bestInliers = inl; bu = u; bv = v; btx = tx; bty = ty;
                }
            }
            if (bestInliers >= acceptInliers) break;
        }
        if (bestInliers >= acceptInliers || hypo > maxHypo) break;
    }

    if (bestInliers < minInliers)
        return best;

    double Sxx = 0, Sxy = 0, Sx = 0, Syy = 0, Sy = 0, Sn = 0;
    double bXx = 0, bXy = 0, bX = 0, bYx = 0, bYy = 0, bY = 0;
    for (size_t s = 0; s < ref.size(); ++s) {
        const double X = bu * ref[s].x - bv * ref[s].y + btx;
        const double Y = bv * ref[s].x + bu * ref[s].y + bty;
        int bt = -1; double bd = inlierTol2;
        for (size_t t = 0; t < frm.size(); ++t) {
            const double ddx = frm[t].x - X, ddy = frm[t].y - Y;
            const double dd = ddx * ddx + ddy * ddy;
            if (dd < bd) { bd = dd; bt = (int)t; }
        }
        if (bt < 0) continue;
        const double x = ref[s].x, y = ref[s].y;
        const double fx = frm[bt].x, fy = frm[bt].y;
        Sxx += x * x; Sxy += x * y; Sx += x; Syy += y * y; Sy += y; Sn += 1;
        bXx += fx * x; bXy += fx * y; bX += fx;
        bYx += fy * x; bYy += fy * y; bY += fy;
    }

    const double S[3][3] = { { Sxx, Sxy, Sx }, { Sxy, Syy, Sy }, { Sx, Sy, Sn } };
    double sol1[3], sol2[3];
    const double rhsX[3] = { bXx, bXy, bX };
    const double rhsY[3] = { bYx, bYy, bY };
    if (Sn >= 3 && solve3x3(S, rhsX, sol1) && solve3x3(S, rhsY, sol2)) {
        best.a = sol1[0]; best.b = sol1[1]; best.tx = sol1[2];
        best.c = sol2[0]; best.d = sol2[1]; best.ty = sol2[2];
    } else {
        best.a = bu; best.b = -bv; best.c = bv; best.d = bu; best.tx = btx; best.ty = bty;
    }
    best.ok = true;
    return best;
}

Transform composeT(const Transform &A, const Transform &B)
{
    Transform r;
    r.ok = A.ok && B.ok;
    r.a = A.a * B.a + A.b * B.c;
    r.b = A.a * B.b + A.b * B.d;
    r.c = A.c * B.a + A.d * B.c;
    r.d = A.c * B.b + A.d * B.d;
    r.tx = A.a * B.tx + A.b * B.ty + A.tx;
    r.ty = A.c * B.tx + A.d * B.ty + A.ty;
    return r;
}

bool invertT(const Transform &T, Transform &out)
{
    const double det = T.a * T.d - T.b * T.c;
    if (std::abs(det) < 1e-9)
        return false;
    out.a =  T.d / det; out.b = -T.b / det;
    out.c = -T.c / det; out.d =  T.a / det;
    out.tx = -(out.a * T.tx + out.b * T.ty);
    out.ty = -(out.c * T.tx + out.d * T.ty);
    out.ok = true;
    return true;
}
