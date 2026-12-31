#pragma once
#include "emptyborder.h"
#include "skyplacement.h"

#include <QAtomicInt>
#include <QByteArray>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <array>
#include <memory>
#include <vector>

namespace SkyGlow {

using Surface = std::array<double, 6>;

enum class Mode { Off, Automatic, Gentle, Strong };
enum class Reason { None, NoPlace, BigGalaxy, Nebula, LittleSky, EnoughSky };
enum class Warning { None, SharpEdges, TakesObject, TooFewPoints };

struct Cells {
    int width = 0, height = 0, channels = 0;
    int size = 0, across = 0, down = 0;
    std::vector<char> good;
    std::vector<float> middle[3], average[3], grain[3];
    double noise[3] = { 0.0, 0.0, 0.0 };
    bool topFirst = false;
    SkyPlacement::Pointing sky;
    QString object;

    bool usable() const { return size > 0; }
    double grainAt(int c, int x, int y) const;
};

struct Point { int id = 0; double x = 0.0, y = 0.0; };

struct Area {
    int id = 0;
    double x = 0.0, y = 0.0, r = 0.0;
    std::vector<QPointF> outline;
    QString name;
};

struct Settings {
    Mode mode = Mode::Off;
    double count = 0.5, tolerance = 0.5, smoothness = 0.5, amount = 1.0;
    bool straight = false, divide = false, sameShape = false;
    std::vector<Point> points;
    std::vector<int> removedPoints;
    std::vector<Area> areas;
    QStringList removedAreas;

    bool pointsByHand() const { return !points.empty() || !removedPoints.empty(); }
    QByteArray signature() const;
};

struct Spot { Point place; bool used = false, own = false; };
struct Zone { Area place; bool own = false; };

struct Glow {
    Mode chosen = Mode::Gentle;
    Reason reason = Reason::None;
    Warning warning = Warning::None;
    int width = 0, height = 0;
    bool divide = false;
    Surface surface[3] = {};
    double middle[3] = { 0.0, 0.0, 0.0 };
    double step = 0.0;
    int nodesAcross = 0;
    std::vector<float> nodes[3];
    std::vector<Spot> points;
    std::vector<Zone> areas;
    double left = 0.0, patchy = 0.0, galaxies = 0.0, latitude = -1.0;

    double at(int c, int x, int y) const;
    double without(double value, int c, int x, int y, double amount) const
    {
        const double glow = at(c, x, y);
        if (!divide || middle[c] <= 0.0) return value - amount * (glow - middle[c]);
        return value / std::max(0.05, 1.0 + amount * (glow / middle[c] - 1.0));
    }
};

struct View { int width = 0, height = 0, channels = 0; const std::vector<float> *plane[3] = { nullptr, nullptr, nullptr };

    float operator()(int c, qint64 at) const { return (*plane[c])[size_t(at)]; }
    bool empty(const EmptyBorder &border, int x, int y) const
    {
        const qint64 at = qint64(y) * width + x;
        bool zero = true;
        for (int c = 0; c < channels; ++c) zero = zero && (*this)(c, at) == 0.0f;
        return zero || border.covers(*this, x, y);
    }
};

Cells measure(const View &picture, const QAtomicInt *state = nullptr, const EmptyBorder *known = nullptr);
std::shared_ptr<const Glow> fit(const Cells &cells, const Settings &settings, const QAtomicInt *state = nullptr);

}
