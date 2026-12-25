#pragma once
#include "skyplacement.h"
#include "starfinder.h"
#include <functional>
#include <vector>

namespace SkyMosaic {

struct View {
    bool   ok = false;
    double m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

    void at(double x, double y, double &u, double &v) const
    {
        const double w = m[6] * x + m[7] * y + m[8];
        u = (m[0] * x + m[1] * y + m[2]) / w;
        v = (m[3] * x + m[4] * y + m[5]) / w;
    }
    bool inverse(View &out) const;
};

struct Shot {
    std::vector<StarPoint> stars;
    SkyPlacement::Pointing pointing;
};

struct Layout {
    std::vector<View> views;
    int    width = 0, height = 0;
    double middleX = 0.0, middleY = 0.0;
    int    byStars = 0, byPointing = 0, leftOut = 0;
    bool   guessedRotation = false;
    double typicalMiss = 0.0;
};

struct Sky {
    int across = 0, down = 0;
    double cell = 1.0;
    std::vector<std::vector<float>> levels;
};

struct Tilt { double level = 0.0, x = 0.0, y = 0.0; };

using Progress = std::function<void(int, int)>;
using Canceled = std::function<bool()>;

Layout place(const std::vector<Shot> &shots, int reference, int width, int height, bool usePointing,
             const Progress &progress, const Canceled &canceled);

std::vector<int> weakest(const std::vector<View> &views, const std::vector<double> &scores, int width, int height,
                         int canvasWidth, int canvasHeight, int keepPercent, int reference);

std::vector<std::vector<Tilt>> level(const std::vector<Sky> &skies, const Layout &layout, int channels, bool gradients,
                                     const Progress &progress, const Canceled &canceled);

}
