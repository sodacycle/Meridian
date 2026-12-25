#pragma once
#include "starfinder.h"
#include <functional>
#include <vector>

struct Offset {
    bool   ok = false;
    double dx = 0.0;
    double dy = 0.0;
};

struct Transform {
    bool   ok = false;
    double a = 1.0, b = 0.0, c = 0.0, d = 1.0, tx = 0.0, ty = 0.0;
};

Offset    matchOffset(const std::vector<StarPoint> &ref, const std::vector<StarPoint> &frm);
Transform estimateTransform(const std::vector<StarPoint> &ref, const std::vector<StarPoint> &frm, bool thorough = false,
                            const std::function<bool()> &stop = {});
Transform composeT(const Transform &A, const Transform &B);
bool      invertT(const Transform &T, Transform &out);
