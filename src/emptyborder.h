#pragma once

#include "workers.h"

#include <QList>
#include <QtConcurrentMap>
#include <algorithm>
#include <array>
#include <map>
#include <numeric>
#include <vector>

class EmptyBorder
{
public:
    using Value = std::array<float, 3>;

    template <typename Get>
    static EmptyBorder find(int width, int height, int channels, const Get &get)
    {
        EmptyBorder border;
        border.m_width = width;
        border.m_height = height;
        border.m_channels = std::clamp(channels, 1, 3);
        if (width < 8 || height < 8) return border;

        std::map<Value, int> seen;
        const auto look = [&](int x, int y) {
            const Value v = border.valueAt(get, x, y);
            if (!isZero(v) && border.solid(get, v, x, y)) ++seen[v];
        };
        for (int x = 0; x < width; ++x) { look(x, 0); look(x, height - 1); }
        for (int y = 1; y < height - 1; ++y) { look(0, y); look(width - 1, y); }

        std::vector<std::pair<int, Value>> likely;
        for (const auto &[value, count] : seen) if (count >= std::max(4, (width + height) / 200)) likely.push_back({ count, value });
        std::sort(likely.begin(), likely.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        if (likely.size() > 4) likely.resize(4);
        for (const auto &one : likely) if (border.isBorder(get, one.second)) border.m_values.push_back(one.second);
        return border;
    }

    bool isEmpty() const { return m_values.empty(); }

    template <typename Get>
    bool covers(const Get &get, int x, int y) const
    {
        for (const Value &v : m_values) if (same(get, v, x, y) && belongs(get, v, x, y)) return true;
        return false;
    }

    template <typename Work>
    static void eachRow(int height, const Work &work)
    {
        QList<int> parts(std::min(height, 64));
        const int count = int(parts.size());
        std::iota(parts.begin(), parts.end(), 0);
        QtConcurrent::blockingMap(&Workers::parts(), parts, [&](const int &k) {
            for (int y = int(qint64(height) * k / count); y < int(qint64(height) * (k + 1) / count); ++y) work(y);
        });
    }

private:
    static bool isZero(const Value &v) { return v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f; }

    template <typename Get>
    Value valueAt(const Get &get, int x, int y) const
    {
        Value v {};
        for (int c = 0; c < m_channels; ++c) v[size_t(c)] = get(c, qint64(y) * m_width + x);
        return v;
    }

    template <typename Get>
    bool same(const Get &get, const Value &v, int x, int y) const
    {
        const qint64 at = qint64(y) * m_width + x;
        for (int c = 0; c < m_channels; ++c) if (get(c, at) != v[size_t(c)]) return false;
        return true;
    }

    template <typename Get>
    bool sameOrOutside(const Get &get, const Value &v, int x, int y) const
    {
        return x < 0 || y < 0 || x >= m_width || y >= m_height || same(get, v, x, y);
    }

    template <typename Get>
    bool solid(const Get &get, const Value &v, int x, int y) const
    {
        return sameOrOutside(get, v, x - 1, y) && sameOrOutside(get, v, x + 1, y)
            && sameOrOutside(get, v, x, y - 1) && sameOrOutside(get, v, x, y + 1);
    }

    template <typename Get>
    bool inLine(const Get &get, const Value &v, int x, int y, int dx, int dy) const
    {
        const auto at = [&](int k) { const int nx = x + k * dx, ny = y + k * dy; return nx >= 0 && ny >= 0 && nx < m_width && ny < m_height && same(get, v, nx, ny); };
        return (at(-1) && (at(-2) || at(1))) || (at(1) && at(2));
    }

    template <typename Get>
    bool belongs(const Get &get, const Value &v, int x, int y) const
    {
        if (solid(get, v, x, y)) return true;
        for (int ny = y - 1; ny <= y + 1; ++ny)
            for (int nx = x - 1; nx <= x + 1; ++nx)
                if (nx >= 0 && ny >= 0 && nx < m_width && ny < m_height && same(get, v, nx, ny) && solid(get, v, nx, ny)) return true;
        return ((x == 0 || x == m_width - 1) && inLine(get, v, x, y, 0, 1)) || ((y == 0 || y == m_height - 1) && inLine(get, v, x, y, 1, 0));
    }

    template <typename Get>
    bool isBorder(const Get &get, const Value &v) const
    {
        struct Count { qint64 covered = 0, loose = 0, specks = 0; bool brighter = false; };
        std::vector<Count> rows(static_cast<size_t>(m_height));
        eachRow(m_height, [&](int y) {
            Count &row = rows[size_t(y)];
            for (int x = 0; x < m_width; ++x) {
                if (same(get, v, x, y)) {
                    if (belongs(get, v, x, y)) ++row.covered; else ++row.loose;
                    continue;
                }
                if (!row.brighter) for (int c = 0; c < m_channels; ++c) row.brighter = row.brighter || get(c, qint64(y) * m_width + x) > v[size_t(c)];
                if (solid(get, v, x, y)) ++row.specks;
            }
        });
        Count all;
        for (const Count &row : rows) {
            all.covered += row.covered;
            all.loose += row.loose;
            all.specks += row.specks;
            all.brighter = all.brighter || row.brighter;
        }
        return all.brighter && all.covered * 20 <= qint64(m_width) * m_height * 17 && all.loose * 20 <= all.covered && all.specks * 2000 <= all.covered;
    }

    int m_width = 0, m_height = 0, m_channels = 1;
    std::vector<Value> m_values;
};
