#pragma once
#include <QHash>
#include <QString>
#include <QVariant>
#include <vector>

namespace SkyPlacement {

struct Pointing {
    bool   ok = false;
    bool   rotationKnown = false;
    double ra = 0.0, dec = 0.0;
    double x = 0.0, y = 0.0;
    double cd[2][2] = { { 0.0, 0.0 }, { 0.0, 0.0 } };
};

struct Map {
    bool   ok = false;
    double a = 1.0, b = 0.0, c = 0.0, d = 1.0, tx = 0.0, ty = 0.0;
};

struct Tie { Pointing from; Pointing to; Map map; };

bool     topRowFirst(const QHash<QString, QVariant> &header);
Pointing read(const QHash<QString, QVariant> &header, int width, int height);
double   separation(const Pointing &a, const Pointing &b);
void     turn(Pointing &p, double degrees);
bool     findRotation(const std::vector<Tie> &ties, double &degrees, bool &mirrored);
void     mirror(Pointing &p);
bool     find(const Pointing &p, double ra, double dec, double &x, double &y);
void     toJ2000(double &ra, double &dec, double year);
Map      between(const Pointing &from, const Pointing &to, int width, int height);

}
